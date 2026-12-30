#include "Game/SatPawn.h"

#include "Camera/CameraTypes.h"
#include "Core/SatSwing.h"
#include "Core/SatRules.h"
#include "Game/SatGameState.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "Net/UnrealNetwork.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"
#include "View/SatShot.h"
#include "Test/SatScript.h"

float ASatPawn::FieldOfView = 88.f;

ASatPawn::ASatPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(30.f);
	SetMinNetUpdateFrequency(20.f);
	NetPriority = 3.f;
	bUseControllerRotationYaw = false;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Squash = CreateDefaultSubobject<USceneComponent>(TEXT("Squash"));
	Squash->SetupAttachment(Root);
}

void ASatPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ASatPawn, Move, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ASatPawn, Line, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ASatPawn, BankThings, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ASatPawn, BankExtra, COND_OwnerOnly);
}

int32 ASatPawn::Slot() const { const ASatPlayerState* P = Player(); return P ? P->Slot : -1; }
ASatPlayerState* ASatPawn::Player() const { return GetPlayerState<ASatPlayerState>(); }

FVector ASatPawn::AimDir() const
{
	const double P = FMath::DegreesToRadians((double)Pitch);
	return (Fwd * FMath::Cos(P) + Dir * FMath::Sin(P)).GetSafeNormal();
}

FVector ASatPawn::Centre(uint8 Which) const
{
	if (Which == 0) return FVector::ZeroVector;
	const ASatSky* Sky = ASatSky::Get(this);
	const ASatGameState* G = ASatGameState::Get(this);
	return Sky && G ? Sky->MoonAt(Which - 1, G->Now()) : FVector::ZeroVector;
}

double ASatPawn::GroundAt(uint8 Which, const FVector& D) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return 14.0;
	if (Which > 0) { const ASatSky* Sky = ASatSky::Get(this); return Sky ? Sky->MoonRadius(Which - 1) * 0.93 : 1.0; }
	const double Sea = G->Sea();
	return FMath::Max(G->Ground(D), Sea > 0.0 ? Sea - 0.32 : 0.0);
}

FVector ASatPawn::Seat(uint8 Which) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const FVector Top = Centre(Which).GetSafeNormal();
	bool bAlone = true;
	for (int32 s = 0; G && s < SatMaxPlayers; ++s) if (const ASatPawn* O = G->PawnInSlot(s); O && O != this && O->On == Which) bAlone = false;
	return bAlone ? Top : SatMath::Walk(Top, SatMath::AnyTangent(Top).RotateAngleAxis(Slot() * 90.0, Top), 0.42);
}

FVector ASatPawn::Feet() const { return Centre(On) + Dir * (GroundAt(On, Dir) + Height); }

void ASatPawn::PlaceAt(const FVector& InDir, float Yaw)
{
	On = 0;
	Dir = InDir.GetSafeNormal();
	Fwd = SatMath::Tangent(-Dir + FVector(0, 0, 0.01), Dir).RotateAngleAxis(Yaw, Dir);
	Height = 0.0;
	Vel = FVector::ZeroVector;
	CamUp = Dir;
	CamHigh = 0.f;
}

void ASatPawn::Transfer(uint8 NewOn)
{
	if (NewOn == On) return;
	const FVector P = Feet();
	On = NewOn;
	const FVector Rel = P - Centre(On);
	const FVector NewDir = Rel.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Fwd = SatMath::Tangent(FQuat::FindBetweenNormals(Dir, NewDir) * Fwd, NewDir);
	Dir = NewDir;
	Height = FMath::Max(0.0, Rel.Size() - GroundAt(On, Dir));
	Flags &= ~SatFlag::Ground;
	if (On)
	{
		const ASatGameState* G = ASatGameState::Get(this);
		MoonWas = Centre(On).GetSafeNormal();
		RodeAt = G ? G->Now() : 0.0;
	}
}

void ASatPawn::Launch(const FVector& Push)
{
	if (IsFlat() || Gathering()) return;
	Vel = Push;
	Flags &= ~SatFlag::Ground;
	Height = FMath::Max(Height, 0.05);
	Coyote = 1.f;
	if (Fish == EFish::Zipping) HookBack(true);
}

void ASatPawn::Flatten()
{
	if (IsFlat()) return;
	FlatLeft = 2.0f;
	SquashSpeed = -9.f;
	Vel = FVector::ZeroVector;
	Height = 0.0;
	if (Fish == EFish::Swing) LetGo(ESatDrop::Lost);
	else if (Fish != EFish::Idle) HookBack(true);
	if (Tool != ESatTool::Rod) StopTool();
	if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("squash"), FeetCm(), 1.f);
	if (ASatFx* Fx = ASatFx::Get(this))
	{
		Fx->Burst(ESatBit::Star, HeadCm() - Dir * 80.0, Dir, FLinearColor(1.f, 0.85f, 0.3f), 9, 420.f, 11.f, 0.8f, 1.4f, 1.5f);
		if (IsMine()) Fx->Shake(0.55f);
	}
	ServerSquashed();
}

// ---------------------------------------------------------------- walking

void ASatPawn::Obstacles(double& R)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (On != 0) return;
	const ASatPlayerState* P = Player();
	const bool bClimber = P && P->TradeKind() == ESatTrade::Engineer;
	const double Ground = GroundAt(0, Dir);
	for (const FSatPlaced& M : G->Run.Placed)
	{
		if (M.HeldBy) continue;
		const FSatMachineDef& D = FSatData::Machine(M.Machine());
		const FVector MDir = FVector(M.Dir).GetSafeNormal();
		const double Rad = D.Radius * (M.Machine() == ESatMachine::Crusher ? 1.0 : 0.86) + 0.30;
		const double Dist = SatMath::Angle(Dir, MDir) * G->Radius();
		if (Dist >= Rad) continue;
		const double Top = GroundAt(0, MDir) + (M.Machine() == ESatMachine::Crusher ? 1.0 : D.Height);
		if (R > Top - 0.35 && (bClimber || M.Machine() == ESatMachine::Crusher))
		{
			// engineers may stand on their work, and anybody may hop through the bowl
			if (R <= Top + 0.05 && (Vel | Dir) <= 0.0) { R = Top; Vel = SatMath::Flat(Vel, Dir); Flags |= SatFlag::Ground; }
			continue;
		}
		if (R > Top) { if (R > Top + 0.5) continue; }
		const FVector Away = Dist > 0.05 ? -SatMath::Tangent(MDir, Dir) : Fwd;
		const double Push = Rad - Dist;
		const FVector NewDir = SatMath::Walk(Dir, Away, Push / G->Radius());
		const FQuat Q = FQuat::FindBetweenNormals(Dir, NewDir);
		Fwd = SatMath::Tangent(Q * Fwd, NewDir);
		Vel = Q * Vel;
		Dir = NewDir;
		const double In = Vel | -Away;
		if (In > 0.0) Vel += Away * In;
	}
	(void)Ground;
}

void ASatPawn::Walk(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = Player();
	if (!G || !P) return;
	const FSatStats& S = P->Stats();

	// looking
	Fwd = SatMath::Tangent(Fwd.RotateAngleAxis(Input.Look.X, Dir), Dir);
	Pitch = FMath::Clamp(Pitch + (float)Input.Look.Y, -72.f, 88.f);

	if (On > 0)
	{
		const ASatSky* Sky = ASatSky::Get(this);
		if (!Sky || !Sky->MoonIn(On - 1)) Transfer(0);
		else
		{
			// a moon always shows the planet the same side: whoever stands on top of it stays on top
			const FVector Is = Centre(On).GetSafeNormal();
			const FQuat Q = FQuat::FindBetweenNormals(MoonWas, Is);
			MoonWas = Is;
			Dir = (Q * Dir).GetSafeNormal();
			Vel = Q * Vel;
			// just landed, and not quite in the middle: the last step up
			if (G->Now() - RodeAt < 1.0 && Input.Move.IsNearlyZero())
			{
				const FVector Mine = Seat(On);
				Dir = SatMath::Walk(Dir, SatMath::Tangent(Mine, Dir), SatMath::Angle(Dir, Mine) * (1.0 - FMath::Exp(-7.0 * Dt)));
			}
			Fwd = SatMath::Tangent(Q * Fwd, Dir);
		}
	}

	const bool bWasGround = (Flags & SatFlag::Ground) != 0;
	uint8 F = 0;
	if (FlatLeft > 0.f)
	{
		// stamping on the ground helps
		FlatLeft -= Dt * (Input.bJumpHit ? 1.f + 0.22f / Dt : 1.f);
		F |= SatFlag::Flat | SatFlag::Ground;
		Vel = FVector::ZeroVector;
		if (FlatLeft <= 0.f)
		{
			FlatLeft = 0.f;
			SquashSpeed = 15.f;
			Vel = Dir * 4.5;
			Height = 0.05;
			F = 0;
			if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("unsquash"), FeetCm(), 0.9f);
		}
		Flags = F;
		return;
	}

	if (Gathering())
	{
		const ASatSky* Sky = ASatSky::Get(this);
		const FVector Was = Feet(), To = ZipAt.GetSafeNormal();
		const double Long = Arc * G->Radius();
		ZipLeft -= Dt / (float)FMath::Clamp(1.2 + Long / (95.0 * G->Room()), 1.6, 3.4);
		const float U = SatMath::Smooth(0.f, 1.f, 1.f - ZipLeft);
		const FVector NewDir = SatMath::Walk(Dir, SatMath::Tangent(To, Dir), FMath::Max(0.0, SatMath::Angle(Dir, To) - Arc * (1.0 - U)));
		Fwd = SatMath::Tangent(FQuat::FindBetweenNormals(Dir, NewDir) * Fwd, NewDir);
		Dir = NewDir;
		const double Tall = FMath::Lerp(ArcFrom, GroundAt(0, To) + 0.6, (double)U) + FMath::Sin(UE_DOUBLE_PI * U) * (8.0 + 0.13 * Long);
		Height = FMath::Max(0.0, Tall - GroundAt(0, Dir));
		Vel = (Feet() - Was) / FMath::Max(Dt, 1e-4f);
		// the view comes round to what is waiting there
		const FVector See = SatMath::Tangent(Sky ? FVector(Sky->Whopper.Dir).GetSafeNormal() : To, Dir);
		Fwd = Fwd.RotateAngleAxis(FMath::RadiansToDegrees(FMath::Atan2((Fwd ^ See) | Dir, Fwd | See)) * (1.0 - FMath::Exp(-4.0 * Dt)), Dir);
		Pitch = SatMath::Ease(Pitch, 28.f, 2.5f, Dt);
		Flags = SatFlag::Zip | SatFlag::Jet;
		if (ZipLeft <= 0.f)
		{
			Vel = Dir * 4.0;
			Arc = 0.0;
			HookBack(true);
		}
		return;
	}

	if (Fish == EFish::Zipping)
	{
		const FVector Here = Feet() + Dir * 0.8;
		FVector Target = ZipAt / SatM;
		bool bOver = true;
		if (ZipMoon)
		{
			// up onto the top of it, around the side when coming from below
			const FVector M = Centre(ZipMoon), Top = M.GetSafeNormal(), Rel = Here - M;
			const double Big = GroundAt(ZipMoon, Top);
			bOver = (Rel | Top) > Big * 0.5;
			Target = bOver ? M + Top * (Big + 0.8) : M + SatMath::Tangent(Rel, Top) * (Big * 1.25 + 1.0) + Top * Big * 0.6;
		}
		const FVector To = Target - Here;
		const double Dist = To.Size();
		const double Speed = FMath::Clamp(18.0 + (1.0 - ZipLeft) * 26.0, 18.0, 40.0) * G->Room();
		ZipLeft -= Dt;
		FVector Way = To / FMath::Max(Dist, 0.01);
		// in a curve, tighter the longer it takes
		if (!ZipWay.IsZero()) Way = ZipWay = (ZipWay + (Way - ZipWay) * (1.0 - FMath::Exp(-(10.0 + 30.0 * (1.0 - ZipLeft)) * Dt))).GetSafeNormal(UE_SMALL_NUMBER, Way);
		const FVector Step = Way * FMath::Min(Speed * Dt, Dist);
		const FVector NewP = Feet() + Step;
		const FVector C = Centre(On);
		const FVector NewDir = (NewP - C).GetSafeNormal();
		Fwd = SatMath::Tangent(FQuat::FindBetweenNormals(Dir, NewDir) * Fwd, NewDir);
		Dir = NewDir;
		Height = FMath::Max(0.0, (NewP - C).Size() - GroundAt(On, Dir));
		Vel = Way * Speed;
		Flags = SatFlag::Zip;
		if ((bOver && Dist < (ZipMoon ? 1.6 * FMath::Max(1.0, G->Room()) : 1.6)) || ZipLeft < -2.6f)
		{
			if (ZipMoon)
			{
				Transfer(ZipMoon);
				Height = 0.0;
				Vel = FVector::ZeroVector;
			}
			else Vel = SatMath::Flat(Vel, Dir) * 0.42 + Dir * 6.2;
			HookBack(true);
		}
		return;
	}

	const bool bWade = On == 0 && G->Sea() > 0.0 && G->Ground(Dir) < G->Sea() - 0.2 && Height < 0.1;
	const FVector Right = Dir ^ Fwd;
	FVector Wish = Fwd * Input.Move.Y + Right * Input.Move.X;
	if (Wish.SizeSquared() > 1.0) Wish.Normalize();
	double Speed = S[ESatStat::Run] * (bWade ? 0.78 : 1.0) * (Tool == ESatTool::Carry ? 0.82 : 1.0);

	FVector Vt = SatMath::Flat(Vel, Dir);
	double Vr = Vel | Dir;
	const FVector Want = Wish * Speed;
	const double Grip = bWasGround ? (Wish.IsNearlyZero() ? 55.0 : 70.0) : 20.0;
	const FVector Diff = Want - Vt;
	const double Change = Grip * Dt;
	// in the air a launch keeps its speed unless you steer against it
	if (bWasGround || !Wish.IsNearlyZero()) Vt += Diff.SizeSquared() > Change * Change ? Diff.GetUnsafeNormal() * Change : Diff;

	const bool bJets = S.Has(ESatFlag::JetBoots);
	Coyote = bWasGround ? 0.f : Coyote + Dt;
	bool bJumped = false;
	if (Input.bJumpHit && Coyote < 0.12f && On == 0)
	{
		Vr = S[ESatStat::Jump];
		bJumped = true;
		Coyote = 1.f;
		if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("jump"), FeetCm(), 0.45f, FMath::FRandRange(0.95f, 1.06f));
	}
	else if (bJets && Input.bJump && On == 0 && !bWasGround && Coyote > 0.18f && JetFuel > 0.f)
	{
		Vr = FMath::Min(Vr + 34.0 * Dt, 7.5);
		Vt += Wish * 14.0 * Dt;
		JetFuel -= Dt / 1.9f;
		F |= SatFlag::Jet;
	}
	if (bWasGround) JetFuel = FMath::Min(1.f, JetFuel + Dt * 1.6f);
	Vr -= (On ? 7.0 : 14.0) * Dt;

	const FVector C = Centre(On);
	double R = GroundAt(On, Dir) + Height;
	const double Moved = Vt.Size() * Dt;
	if (Moved > 1e-6)
	{
		const FVector NewDir = SatMath::Walk(Dir, Vt.GetUnsafeNormal(), Moved / FMath::Max(R, 0.5));
		const FQuat Q = FQuat::FindBetweenNormals(Dir, NewDir);
		Fwd = Q * Fwd;
		Vt = Q * Vt;
		Dir = NewDir;
		Fwd = SatMath::Tangent(Fwd, Dir);
	}
	R += Vr * Dt;
	Vel = SatMath::Flat(Vt, Dir) + Dir * Vr;
	Flags = F;
	Obstacles(R);
	const double Floor = GroundAt(On, Dir);
	const bool bOnTop = (Flags & SatFlag::Ground) != 0;
	Height = R - Floor;
	if (!bOnTop && (Height <= 0.0 || (bWasGround && !bJumped && Vr <= 0.0 && Height < 0.55)))
	{
		const double Fall = -Vr;
		Height = 0.0;
		Vel = SatMath::Flat(Vel, Dir);
		Flags |= SatFlag::Ground;
		if (!bWasGround && Fall > 3.0)
		{
			LandDip = FMath::Clamp((float)Fall / 14.f, 0.15f, 1.f);
			if (USatAudio* A = USatAudio::Get(this)) A->Play(bWade ? TEXT("splash") : TEXT("land"), FeetCm(), 0.25f + 0.5f * LandDip);
			if (ASatFx* Fx = ASatFx::Get(this); Fx && Fall > 5.0) Fx->Burst(ESatBit::Puff, FeetCm(), Dir, FLinearColor(0.75f, 0.66f, 0.55f), 5, 170.f, 13.f, 0.5f, 1.3f);
		}
	}
	if (bWade && (Flags & SatFlag::Ground)) Flags |= SatFlag::Wade;
	if (Tool == ESatTool::Carry) Flags |= SatFlag::Carry;
	if (Fish == EFish::Swing) Flags |= SatFlag::Swing;

	// far enough from a moon the planet wins
	if (On > 0 && Height > FMath::Max(3.5, GroundAt(On, Dir) * 1.1)) Transfer(0);
	(void)C;

	if (Input.Emote > 0) { Emote = (uint8)Input.Emote; EmoteStart = G->Now(); if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("emote"), HeadCm(), 0.7f, 0.92f + 0.06f * Input.Emote); }
	if (Emote && (G->Now() - EmoteStart > 2.6 || (!Wish.IsNearlyZero() && G->Now() - EmoteStart > 0.3))) Emote = 0;
}

// ---------------------------------------------------------------- network

void ASatPawn::SendMove(float Dt)
{
	SendLeft -= Dt;
	if (SendLeft > 0.f) return;
	SendLeft = FMath::Max(SendLeft + 1.f / 30.f, 0.f);
	const ASatGameState* G = ASatGameState::Get(this);
	FSatMove M;
	M.Time = G ? G->Now() : 0.0;
	M.Dir = Dir;
	M.Aim = AimDir();
	M.Vel = Vel * SatM;
	M.Height = (float)Height;
	M.On = On;
	M.Flags = Flags;
	M.Emote = Emote;
	M.Strain = (uint8)FMath::Clamp(Strain * 200.f, 0.f, 255.f);
	M.Ball = Fish == EFish::Swing ? Ball * SatM : FVector::ZeroVector;
	if (HasAuthority()) Move = M;
	else ServerMove(M);
}

void ASatPawn::ServerMove_Implementation(const FSatMove& M)
{
	FSatMove C = M;
	// keep nonsense out, whatever sent it
	if (!FMath::IsFinite(C.Height) || !FMath::IsFinite(C.Time) || FVector(C.Dir).ContainsNaN() || FVector(C.Dir).SizeSquared() < 0.5 || FVector(C.Aim).ContainsNaN() || FVector(C.Vel).ContainsNaN() || FVector(C.Ball).ContainsNaN()) return;
	C.Height = FMath::Clamp(C.Height, -2.f, 400.f);
	const ASatGameState* G = ASatGameState::Get(this);
	if (G) C.Time = FMath::Clamp(C.Time, G->Now() - 1.0, G->Now() + 0.25);
	Move = C;
	OnRep_Move();
}

void ASatPawn::OnRep_Move()
{
	if (Past.Num() && Move.Time <= Past.Last().Time) return;
	Past.Add(Move);
	if (Past.Num() > 24) Past.RemoveAt(0, Past.Num() - 24);
}

void ASatPawn::Interpolate()
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || Past.Num() == 0) return;
	const double T = G->Now() - 0.11;
	int32 i = Past.Num() - 1;
	while (i > 0 && Past[i - 1].Time > T) --i;
	const FSatMove& B = Past[i];
	const FSatMove& A = Past[FMath::Max(0, i - 1)];
	const bool bBetween = i > 0 && A.On == B.On && T < B.Time;
	const double K = bBetween ? FMath::Clamp((T - A.Time) / FMath::Max(B.Time - A.Time, 1e-3), 0.0, 1.0) : 1.0;
	Dir = FMath::Lerp(FVector(A.Dir), FVector(B.Dir), bBetween ? K : 1.0).GetSafeNormal();
	Height = FMath::Lerp((double)A.Height, (double)B.Height, bBetween ? K : 1.0);
	Vel = FMath::Lerp(FVector(A.Vel), FVector(B.Vel), bBetween ? K : 1.0) / SatM;
	const FVector Aim = FMath::Lerp(FVector(A.Aim), FVector(B.Aim), bBetween ? K : 1.0).GetSafeNormal();
	On = B.On;
	// nothing newer has arrived: carry on for a moment
	if (T > B.Time)
	{
		const double Extra = FMath::Min(T - B.Time, 0.18);
		const FVector Vt = SatMath::Flat(Vel, Dir);
		if (Vt.SizeSquared() > 0.01) Dir = SatMath::Walk(Dir, Vt.GetSafeNormal(), Vt.Size() * Extra / FMath::Max(GroundAt(On, Dir), 0.5));
		if (!(B.Flags & SatFlag::Ground)) Height = FMath::Max(0.0, Height + (Vel | Dir) * Extra);
	}
	Fwd = SatMath::Tangent(Aim, Dir);
	Pitch = (float)FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Aim | Dir, -1.0, 1.0)));
	const uint8 Was = Flags;
	Flags = B.Flags;
	if (B.Emote != Emote) { Emote = B.Emote; EmoteStart = G->Now(); if (Emote) if (USatAudio* Au = USatAudio::Get(this)) Au->Play(TEXT("emote"), HeadCm(), 0.7f, 0.92f + 0.06f * Emote); }
	Strain = B.Strain / 200.f;
	if (Flags & SatFlag::Swing)
	{
		const FVector B0 = FVector(A.Ball).IsNearlyZero() ? FVector(B.Ball) : FVector(A.Ball), B1 = FVector(B.Ball);
		BallVel = bBetween ? (B1 - B0) / SatM / FMath::Max(B.Time - A.Time, 1e-2) : BallVel * 0.9;
		const FVector At = FMath::Lerp(B0, B1, bBetween ? K : 1.0) / SatM;
		Ball = (Was & SatFlag::Swing) ? At : B1 / SatM;
	}
	else BallVel = FVector::ZeroVector;
	if ((Flags & SatFlag::Flat) && !(Was & SatFlag::Flat)) { SquashSpeed = -9.f; if (USatAudio* Au = USatAudio::Get(this)) Au->Play(TEXT("squash"), FeetCm(), 0.8f); }
	if (!(Flags & SatFlag::Flat) && (Was & SatFlag::Flat)) { SquashSpeed = 15.f; if (USatAudio* Au = USatAudio::Get(this)) Au->Play(TEXT("unsquash"), FeetCm(), 0.7f); }
	FlatLeft = (Flags & SatFlag::Flat) ? 1.f : 0.f;
}

void ASatPawn::OnRep_Line()
{
	const ASatGameState* G = ASatGameState::Get(this);
	LineSeen = G ? G->Now() : 0.0;
	if (Line.State == ESatHook::Flying) { CastSwing = 1.f; if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("cast"), HeadCm(), 0.5f); }
}

void ASatPawn::ServerCast_Implementation(FVector_NetQuantize10 At)
{
	const ASatGameState* G = ASatGameState::Get(this);
	Line.State = ESatHook::Flying; Line.At = At; Line.Body = 0; Line.Time = G ? G->Now() : 0.0;
	if (!IsMine()) OnRep_Line();
}

void ASatPawn::ServerCastDone_Implementation() { bLine = false; Line.State = ESatHook::None; Line.Body = 0; }

void ASatPawn::ServerSwing_Implementation() { bLine = true; Line.State = ESatHook::Swing; Line.Body = 0; }

void ASatPawn::ServerHits_Implementation(const TArray<FSatHit>& Hits)
{
	ASatSky* Sky = ASatSky::Get(this);
	if (!Sky) return;
	for (int32 i = 0; i < FMath::Min(Hits.Num(), 24); ++i) Sky->Hit(this, Hits[i]);
}

void ASatPawn::ServerDrop_Implementation(FVector_NetQuantizeNormal At, uint8 Whip, uint8 Why)
{
	if (ASatSky* Sky = ASatSky::Get(this)) Sky->Drop(this, FVector(At), Whip / 255.f, (ESatDrop)FMath::Min<uint8>(Why, (uint8)ESatDrop::Lost));
	bLine = false;
	Line.State = ESatHook::None;
	Line.Body = 0;
}

void ASatPawn::ServerBoomerang_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way) { MulticastBoomerang(From, Way); }

void ASatPawn::MulticastBoomerang_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (IsMine() || !G) return;
	BoomFrom = FVector(From) / SatM;
	BoomWay = FVector(Way);
	BoomT0 = G->Now();
	bBoomOut = true;
	if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("boomerang"), HeadCm(), 0.5f);
}

void ASatPawn::ServerZip_Implementation(FVector_NetQuantize10 At, uint8 OnMoon)
{
	const ASatGameState* G = ASatGameState::Get(this);
	Line.State = ESatHook::Zip; Line.At = At; Line.Body = OnMoon; Line.Time = G ? G->Now() : 0.0;
	if (!IsMine()) if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("zip"), HeadCm(), 0.6f);
}

void ASatPawn::ServerMoor_Implementation() { if (ASatSky* Sky = ASatSky::Get(this)) Sky->Moor(this); }

void ASatPawn::ServerYank_Implementation(ASatPawn* Friend, FVector_NetQuantize Push)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!Friend || Friend == this || !G || G->Now() - LastYank < 0.6) return;
	LastYank = G->Now();
	Friend->ClientLaunch(FVector(Push).GetClampedToMaxSize(1900.0));
}

void ASatPawn::ClientLaunch_Implementation(FVector_NetQuantize Push) { Launch(FVector(Push) / SatM); }

void ASatPawn::ServerSquashed_Implementation() { if (ASatPlayerController* C = Cast<ASatPlayerController>(GetController())) C->NoteSquashed(); }

void ASatPawn::ServerPing_Implementation(int32 BodyId, FVector_NetQuantizeNormal PingDir)
{
	if (BodyId) if (ASatSky* Sky = ASatSky::Get(this)) if (const ASatPlayerState* P = Player(); P && P->TradeKind() == ESatTrade::Stargazer) Sky->Mark(BodyId);
	MulticastPing(BodyId, PingDir);
}

void ASatPawn::MulticastPing_Implementation(int32 BodyId, FVector_NetQuantizeNormal PingDir)
{
	if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("ping"), 0.6f);
	if (ASatGameState* G = ASatGameState::Get(this)) G->AddPing(Slot(), BodyId, FVector(PingDir));
}

// ---------------------------------------------------------------- frame

void ASatPawn::BeginPlay()
{
	Super::BeginPlay();
	if (Dir == FVector(0, 0, 1)) PlaceAt(FVector(0.35, 0.1, 0.93));
}

void ASatPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && bLine) if (ASatSky* Sky = ASatSky::Get(this)) Sky->Drop(this, Dir, 0.f, ESatDrop::Lost);
	Super::EndPlay(Reason);
}

void ASatPawn::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.1f);
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	if (IsMine())
	{
		if (ASatPlayerController* PC = Cast<ASatPlayerController>(GetController()); PC && !PC->Berth.IsZero()) { PlaceAt(PC->Berth); PC->Berth = FVector::ZeroVector; }
		if (!G->bPlaying && (Idle -= Dt) < 0.f)
		{
			// company for whoever looks at the title screen
			Idle = FMath::FRandRange(6.f, 11.f);
			Input.Emote = FMath::RandRange(1, 3);
		}
		if (G->NovaAge() >= 0.0 || G->FallAge() > SatNova::FallCut) { Input = FSatInput(); if (!bShot) { bShot = true; ShotDir = Place(); ShotFwd = SatMath::Tangent(Fwd, ShotDir); } }
		else bShot = false;
		Walk(Dt);
		TickLock();
		TickFishing(Dt);
		TickTools(Dt);
		SendMove(Dt);
		Input.bJumpHit = Input.bReelHit = Input.bCut = Input.bMoor = Input.bUse = Input.bPing = false;
		Input.Emote = 0;
		Input.Look = FVector2D::ZeroVector;
		Input.Turn = 0.f;
	}
	else Interpolate();
	TickBoomerang(Dt);
	TurnBall(Dt);
	Pose(Dt);
	DrawLine(Dt);
}

// ---------------------------------------------------------------- camera

void ASatPawn::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	const FVector Up = Dir;
	const FVector Aim = AimDir();
	const FVector Right = Up ^ Fwd;
	// steps and bumps are smoothed out, jumps are not
	const double Floor = GroundAt(On, Dir) + Height;
	CamHigh = (float)FMath::Clamp(SatMath::Ease((double)CamHigh, 0.0, 9.f, Dt), -0.6, 0.6);
	const FVector Head0 = (Centre(On) + Up * (Floor + 1.28 + CamHigh)) * SatM;
	const double P = FMath::DegreesToRadians((double)Pitch);
	const double Boom = 430.0 * Zoom;
	// looking up, the camera stays low behind the angler instead of digging into the ground
	const double Back = FMath::Max(Boom * FMath::Cos(P), FMath::Lerp(0.0, 235.0 * FMath::Min(Zoom, 1.15f), (double)SatMath::Smooth(15.f, 60.f, Pitch)));
	double High = 42.0 - Boom * FMath::Sin(P);
	FVector Cam = Head0 + Right * (58.0 * FMath::Min(1.f, Zoom)) - Fwd * Back + Up * High;
	const FVector C = Centre(On) * SatM;
	FVector CamDir = (Cam - C).GetSafeNormal();
	const double Low = (GroundAt(On, CamDir) + 0.38) * SatM;
	if ((Cam - C).Size() < Low) Cam = C + CamDir * Low;
	CameraLocation = Cam;
	Out.Location = Cam;
	FQuat Q = SatMath::Frame(Aim, (Up + Fwd * -0.0001).GetSafeNormal());
	Q = FRotationMatrix::MakeFromXZ(Aim, FMath::Abs(Pitch) > 87.f ? (Up - Fwd * FMath::Sign(Pitch)).GetSafeNormal() : Up).ToQuat();
	if (const ASatFx* Fx = ASatFx::Get(this)) Q = Q * Fx->ShakeRotation().Quaternion();
	Out.Rotation = Q.Rotator();
	Rush = SatMath::Ease(Rush, (Fish == EFish::Zipping ? 7.f : 0.f) + (G->Frenzy() ? 5.f : 0.f) + (Fish == EFish::Swing ? 2.5f * FMath::Clamp(ForceNow() - 1.f, 0.f, 1.f) : 0.f), 7.f, Dt);
	Out.FOV = FieldOfView + Rush;
	Out.PostProcessBlendWeight = 0.f;
	if (!bShot) bWasFar = false;
	if (!G->bPlaying || bShot)
	{
		const FSatShot S = FSatShot::Now(*G, ShotDir, ShotFwd);
		const bool bFar = S.Share >= 1.f;
		if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->PlayerCameraManager && bFar && !bWasFar && G->bPlaying) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
		bWasFar = bFar;
		if (S.Share > 0.f)
		{
			Out.Location = FMath::Lerp(Out.Location, S.At, (double)S.Share);
			FQuat To = S.Rot;
			if (const ASatFx* Fx = ASatFx::Get(this)) To = To * Fx->ShakeRotation().Quaternion();
			Out.Rotation = FQuat::Slerp(Q, To, S.Share).Rotator();
			Out.FOV = FMath::Lerp(Out.FOV, S.Fov, S.Share);
		}
	}
	if (USatScript::bCamera)
	{
		Out.Location = USatScript::CameraAt;
		Out.Rotation = FRotationMatrix::MakeFromXZ((USatScript::CameraTo - USatScript::CameraAt).GetSafeNormal(), FVector(0, 0, 1)).Rotator();
		Out.FOV = USatScript::CameraFov;
	}
}
