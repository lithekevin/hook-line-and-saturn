// The owner's side of fishing: finding something, throwing the harpoon, swinging the haul. Also zipping and building.
#include "Core/SatRules.h"
#include "Core/SatSwing.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"

namespace
{
	/** Metres from the eye to the haul when there is nothing to go by */
	constexpr double UsualDepth = 26.0;
	/** Seconds a boomerang is out */
	constexpr double BoomFlight = 1.6;

	/** Does the straight line from A to B touch a ball? Everything in cm. */
	bool Hits(const FVector& A, const FVector& B, const FVector& C, double R)
	{
		return FMath::PointDistToSegmentSquared(C, A, B) < R * R;
	}

	/** Is the planet in the way? Way is a unit vector, everything in the same unit. */
	bool Hidden(const FVector& Eye, const FVector& Way, double Far, double R)
	{
		const double Along = FMath::Clamp(-(Eye | Way), 0.0, Far);
		return Along > 0.0 && Along < Far && (Eye + Way * Along).SizeSquared() < R * R * 0.95;
	}

	/** Every hit in a row sounds higher than the one before */
	float Tune(int32 InARow)
	{
		static const int32 Steps[] = { 0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24 };
		return FMath::Pow(2.f, Steps[FMath::Clamp(InARow, 0, 10)] / 12.f);
	}

	const TCHAR* KnockSound(ESatClass C)
	{
		switch (C)
		{
		case ESatClass::Ice: return TEXT("knock_ice");
		case ESatClass::Metal: return TEXT("knock_metal");
		case ESatClass::Crystal: return TEXT("knock_crystal");
		case ESatClass::Life: return TEXT("knock_life");
		case ESatClass::Weird: return TEXT("knock_odd");
		default: return TEXT("knock_rock");
		}
	}
}

// ---------------------------------------------------------------- the haul

float ASatPawn::ForceNow() const
{
	const ASatGameState* G = ASatGameState::Get(this);
	return SatSwing::Force(BallVel.Size(), G ? G->Room() : 1.0);
}

FVector ASatPawn::DropDir() const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double R = G ? G->Radius() : 14.0, Room = G ? G->Room() : 1.0;
	const FVector Here = Place();
	const FVector Over = Ball.IsNearlyZero() ? Here : Ball.GetSafeNormal();
	const FVector Way = SatMath::Tangent((Over - Here).SizeSquared() > 1e-5 ? Over - Here : Fwd, Here);
	const double Far = FMath::Clamp(SatMath::Angle(Over, Here) * R, 5.5 + BallRadius * 1.25, 15.0 * Room + BallRadius);
	const FVector D = SatMath::Walk(Here, Way, Far / R);
	if (G)
		for (const FSatPlaced& M : G->Run.Placed)
			if (M.Machine() == ESatMachine::Crusher && !M.HeldBy && SatMath::Angle(D, FVector(M.Dir).GetSafeNormal()) * R < 6.5 + BallRadius * 0.4) return FVector(M.Dir).GetSafeNormal();
	return D;
}

FVector ASatPawn::BolasAt() const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const FVector Out = (Ball - (IsMine() ? CameraLocation : HeadCm()) / SatM).GetSafeNormal(UE_SMALL_NUMBER, Dir);
	const FVector A = SatMath::Tangent(Dir, Out), B = Out ^ A;
	const double T = (G ? G->Now() : 0.0) * 1.6 * UE_DOUBLE_TWO_PI;
	return Ball + (A * FMath::Cos(T) + B * FMath::Sin(T)) * (BallRadius + 3.2 * (G ? G->Room() : 1.0));
}

void ASatPawn::ForgetHaul()
{
	bLine = false;
	Things = 0;
	Strain = 0.f;
	Combo = 0;
	Pending.Reset();
	Line.State = ESatHook::None;
	if (Fish == EFish::Swing) { Fish = EFish::Back; BackLeft = 0.3f; bWaitUp = true; }
}

void ASatPawn::TurnBall(float Dt)
{
	if (!HasLine() && Things == 0) return;
	const FVector Up = Ball.GetSafeNormal(UE_SMALL_NUMBER, Dir);
	const FVector Axis = (Up ^ BallVel).GetSafeNormal(UE_SMALL_NUMBER, Up);
	const double Rate = FMath::Min(BallVel.Size() / FMath::Max(1.2, (double)BallRadius) * 0.22, 9.0);
	BallTurn = FQuat(Axis, Rate * Dt) * FQuat(Up, 0.35 * Dt) * BallTurn;
	BallTurn.Normalize();
	BallKick = FMath::Max(0.f, BallKick - Dt * 5.f);
}

void ASatPawn::HookBack(bool bTell)
{
	if (Fish == EFish::Idle) return;
	Fish = EFish::Back;
	BackLeft = 0.14f;
	HookTarget = 0;
	bLine = false;
	Strain = 0.f;
	if (bTell) ServerCastDone();
}

void ASatPawn::SendHits()
{
	while (Pending.Num())
	{
		TArray<FSatHit> Some;
		const int32 N = FMath::Min(Pending.Num(), 24);
		Some.Append(Pending.GetData(), N);
		Pending.RemoveAt(0, N);
		ServerHits(Some);
	}
}

// ---------------------------------------------------------------- finding and throwing

double ASatPawn::LineReach() const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = Player();
	return G && P ? P->Stats()[ESatStat::Reach] * (On ? 1.4 : 1.0) * G->Room() : 0.0;
}

void ASatPawn::TickLock()
{
	LockId = 0;
	bLockFar = false;
	MoonAhead = 0;
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatSky* Sky = ASatSky::Get(this);
	const ASatPlayerState* P = Player();
	if (!G || !Sky || !P || Fish == EFish::Zipping || Tool != ESatTool::Rod || IsFlat()) return;
	const FSatStats& S = P->Stats();
	const FVector Eye = CameraLocation, Aim = AimDir(), From = HeadCm();
	const double Now = G->Now();
	const double Reach = LineReach() * SatM;
	const double Cone = FMath::DegreesToRadians(8.0) * FMath::Sqrt(S[ESatStat::HookSize]);
	const double R = G->Radius() * SatM;
	double Best = 1e9;
	for (const FSatBody& B : Sky->Bodies.Items)
	{
		if (B.Shown < 0.5f || B.Hp <= 0.f || B.State == ESatBodyState::Held || !Sky->Target(B, Now)) continue;
		const FVector To = B.View - Eye;
		const double D = To.Size();
		const double Rad = B.Radius * SatM;
		const double Disc = FMath::Asin(FMath::Clamp(Rad / FMath::Max(D, Rad + 1.0), 0.0, 1.0));
		const double Angle = SatMath::Angle(Aim, To / D);
		const double Miss = FMath::Max(0.0, Angle - Disc * 0.95);
		if (Miss > Cone || Hidden(Eye, To / D, D, R)) continue;
		const bool bFar = FVector::Dist(From, B.View) - Rad > Reach;
		// what comes loose at once makes a better start than something heavy
		const bool bLight = Sky->DamageOf(B, Slot(), 1.f, 0) >= B.Hp;
		const double Score = Miss + Angle * 0.25 + (bFar ? 0.30 : 0.0) + (bLight ? 0.0 : 0.05) + (B.Is(SatBody::Anchor) ? -0.05 : 0.0);
		if (Score >= Best) continue;
		Best = Score;
		LockId = B.Id;
		bLockFar = bFar;
	}
	// nothing there but a moon?
	if ((LockId && !bLockFar) || Fish != EFish::Idle || !S.Has(ESatFlag::MoonWalk) || Sky->Whopper.Phase != ESatWhop::None) return;
	for (const FSatMoon& M : G->Run.Moons)
	{
		const FVector To = Sky->MoonAt(M.Slot, Now) * SatM - Eye;
		const double D = To.Size(), Rad = Sky->MoonRadius(M.Slot) * SatM;
		if (On == M.Slot + 1 || D - Rad > Reach || SatMath::Angle(Aim, To / D) > FMath::Asin(FMath::Clamp(Rad / FMath::Max(D, Rad + 1.0), 0.0, 1.0)) || Hidden(Eye, To / D, D, R)) continue;
		MoonAhead = M.Slot + 1;
		LockId = 0;
		bLockFar = false;
	}
}

void ASatPawn::Throw()
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = Player();
	const ASatSky* Sky = ASatSky::Get(this);
	if (!G || !P || !Sky || IsFlat()) return;
	const double Reach = LineReach();
	HookTarget = LockId && !bLockFar ? LockId : 0;
	FVector Ground;
	double Far = 0.0;
	// zipping up to a moon takes a fresh press, and so does zipping along the ground
	MoonCast = !HookTarget && Input.bReelHit ? MoonAhead : 0;
	bGroundCast = !HookTarget && !MoonCast && AimGround(Ground, Reach, &Far) && Far < Reach;
	if (bGroundCast && !Input.bReelHit) return;
	Depth = (float)(UsualDepth * G->Room());
	HookPos = RodTip();
	HookFlown = 0.f;
	FlyLeft = 0.6f;
	bAimed = HookTarget != 0;
	FVector Goal = CameraLocation + AimDir() * (bGroundCast ? Reach + 4.0 : (double)Depth) * SatM;
	if (HookTarget) if (const FSatBody* B = Sky->Find(HookTarget)) Goal = B->View;
	HookVel = (Goal - HookPos).GetSafeNormal();
	Fish = EFish::Flying;
	CastSwing = 1.f;
	Emote = 0;
	ServerCast(Goal);
	if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("cast"), HeadCm(), 0.7f, FMath::FRandRange(0.95f, 1.07f));
}

void ASatPawn::StartZip(const FVector& AtCm, uint8 OnMoon)
{
	Fish = EFish::Zipping;
	ZipMoon = OnMoon;
	ZipAt = AtCm;
	ZipLeft = 1.f;
	Arc = 0.0;
	// up to a moon in a curve, and down from one over its edge; along the ground it goes straight
	ZipWay = OnMoon ? (Centre(OnMoon) - Feet()).GetSafeNormal() : On ? (Fwd + Dir * 0.35).GetSafeNormal() : FVector::ZeroVector;
	if (On) Transfer(0);
	bWaitUp = true;
	ServerZip(AtCm, OnMoon);
	if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("zip"), HeadCm(), 0.8f);
}

void ASatPawn::ZipToMoon(int32 Slot)
{
	if (const ASatSky* Sky = ASatSky::Get(this); Sky && Sky->MoonIn(Slot)) StartZip(FVector(Dir) * -Sky->MoonRadius(Slot) * SatM * 0.4, (uint8)(Slot + 1));
}

void ASatPawn::DiveHome()
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	if (Fish == EFish::Swing) LetGo(ESatDrop::LetGo);
	const FVector Here = Place(), Down = SatMath::Walk(Here, SatMath::Tangent(Fwd, Here), 9.0 / G->Radius());
	StartZip(Down * (FMath::Max(G->Ground(Down), G->Sea()) * SatM + 60.0), 0);
}

void ASatPawn::Gather()
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatSky* Sky = ASatSky::Get(this);
	if (!G || !Sky) return;
	if (Fish == EFish::Swing) LetGo(ESatDrop::LetGo);
	else if (Fish != EFish::Idle) HookBack(true);
	if (On) Transfer(0);
	// to the edge of its shadow, everybody on their own side and nobody on top of anybody else
	const FVector Boss = FVector(Sky->Whopper.Dir).GetSafeNormal();
	const FVector To = SatMath::Walk(Boss, SatMath::Tangent(Dir, Boss).RotateAngleAxis((Slot() - 1.5) * 9.0, Boss), 0.42);
	Fish = EFish::Zipping;
	ZipMoon = 0;
	ZipAt = To * SatM;
	ZipLeft = 1.f;
	Arc = FMath::Max(SatMath::Angle(Dir, To), 1e-3);
	ArcFrom = Feet().Size();
	bWaitUp = true;
	if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("zip"), HeadCm(), 0.9f, 0.85f);
}

void ASatPawn::Fly(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatSky* Sky = ASatSky::Get(this);
	const ASatPlayerState* P = Player();
	const FSatStats& S = P->Stats();
	USatAudio* Audio = USatAudio::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	const double Room = G->Room();
	const double Reach = LineReach() * SatM;
	const double Step = S[ESatStat::CastSpeed] * Room * SatM * Dt;
	const double Grab = 45.0 * S[ESatStat::HookSize];
	FlyLeft -= Dt;

	FSatBody* B = HookTarget ? Sky->Find(HookTarget) : nullptr;
	if (B && (B->Hp <= 0.f || B->State == ESatBodyState::Held || !Sky->Target(*B, G->Now()))) B = nullptr;
	if (HookTarget && !B) HookTarget = 0;
	if (B)
	{
		const FVector To = B->View - HookPos;
		const double D = To.Size() - B->Radius * SatM * 0.6;
		HookVel = To.GetSafeNormal();
		if (D > Step && FlyLeft > 0.f) { HookPos += HookVel * Step; return; }
		HookPos += HookVel * FMath::Max(D, 0.0);
		BeginSwing();
		const FVector Way = HookVel, At = B->View;
		const int32 First = B->Id;
		Knock(*B, 1.f, FSatHit::Harpoon, Way);
		// a harpoon with some length to it goes through a few more
		const int32 More = FMath::RoundToInt32(S[ESatStat::Skewer]) - 1;
		if (More > 0)
		{
			TArray<TPair<double, int32>, TInlineAllocator<32>> Close;
			for (const FSatBody& O : Sky->Bodies.Items)
				if (O.Id != First && O.Hp > 0.f && O.State != ESatBodyState::Held && !O.Is(SatBody::Anchor | SatBody::Bomb) && Sky->Target(O, G->Now()))
					if (const double Gap = FVector::Dist(O.View, At); Gap < 8.0 * Room * SatM) Close.Add({ Gap, O.Id });
			Close.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });
			for (int32 i = 0; i < FMath::Min(More, Close.Num()); ++i) if (FSatBody* O = Sky->Find(Close[i].Value)) Knock(*O, 1.f, FSatHit::Harpoon, Way);
		}
		SendHits();
		return;
	}

	if (MoonCast)
	{
		const int32 M = MoonCast - 1;
		const FVector To = Sky->MoonAt(M, G->Now()) * SatM - HookPos;
		const double D = To.Size() - Sky->MoonRadius(M) * SatM * 0.85;
		if (Sky->MoonIn(M))
		{
			HookVel = To.GetSafeNormal();
			if (D > Step && FlyLeft > -1.5f) { HookPos += HookVel * Step; return; }
			if (Audio) Audio->Play(TEXT("hook_hit"), HookPos);
			ZipToMoon(M);
			return;
		}
		MoonCast = 0;
	}

	const FVector From = HookPos;
	HookPos += HookVel * Step;
	HookFlown += (float)Step;
	// friends, but not when it was meant for something that has gone since
	for (int32 s = 0; s < SatMaxPlayers && !bAimed; ++s)
	{
		ASatPawn* O = G->PawnInSlot(s);
		if (!O || O == this || !Hits(From, HookPos, O->FeetCm() + O->Dir * 80.0, 95.0)) continue;
		const FVector Pull = (HeadCm() - O->HeadCm()).GetSafeNormal() * 950.0 + O->Dir * 650.0;
		ServerYank(O, Pull);
		if (Audio) Audio->Play(TEXT("hook_hit"), O->HeadCm());
		if (Fx) { Fx->Burst(ESatBit::Star, O->HeadCm(), O->Dir, FLinearColor(1.f, 0.8f, 0.3f), 8, 350.f, 10.f, 0.6f, 1.2f, 1.4f); Fx->Pop(O->HeadCm(), O->Dir, TEXT("Yoink!"), FLinearColor(1.f, 0.85f, 0.4f), 1.1f); }
		bWaitUp = true;
		HookBack(true);
		return;
	}
	if (bGroundCast)
	{
		// machines and the ground carry you over there
		for (const FSatPlaced& M : G->Run.Placed)
		{
			const FSatMachineDef& D = FSatData::Machine(M.Machine());
			const FVector MDir = FVector(M.Dir).GetSafeNormal();
			const FVector Foot = MDir * G->Ground(MDir) * SatM;
			if (FMath::PointDistToSegment(HookPos, Foot, Foot + MDir * D.Height * SatM) < D.Radius * 62.0 + Grab * 0.5 && M.Machine() != ESatMachine::Crusher)
			{
				if (Audio) Audio->Play(TEXT("hook_hit"), HookPos);
				StartZip(MDir * (G->Ground(MDir) + D.Height + 0.6) * SatM, 0);
				return;
			}
		}
		const FVector D = HookPos.GetSafeNormal();
		const double Floor = FMath::Max(G->Ground(D), G->Sea()) * SatM;
		if (HookPos.Size() < Floor)
		{
			if (Fx) Fx->Burst(ESatBit::Shard, D * Floor, D, FLinearColor(0.7f, 0.6f, 0.5f), 7, 420.f, 11.f, 0.6f);
			if ((On || SatMath::Angle(D, Dir) * G->Radius() > 4.0) && Height < 60.0) { if (Audio) Audio->Play(TEXT("hook_hit"), HookPos, 0.7f); StartZip(D * (Floor + 60.0), 0); }
			else { if (Audio) Audio->Play(TEXT("hook_miss"), HookPos, 0.7f); bWaitUp = true; HookBack(true); }
			return;
		}
		if (HookFlown > Reach) { if (Audio) Audio->Play(TEXT("hook_miss"), HeadCm(), 0.5f); HookBack(true); }
	}
	else if (HookFlown > Depth * SatM * 0.9 || FlyLeft <= 0.f) BeginSwing();
}

// ---------------------------------------------------------------- swinging

void ASatPawn::BeginSwing()
{
	const ASatGameState* G = ASatGameState::Get(this);
	Fish = EFish::Swing;
	bLine = true;
	Ball = HookPos / SatM;
	BallVel = HookVel * 12.0;
	Depth = (float)FVector::Dist(CameraLocation / SatM, Ball);
	Strain = 0.f;
	bSafeUsed = false;
	SwingStart = G ? G->Now() : 0.0;
	UpTime = GroundTime = HitStop = 0.f;
	MagnetWait = 0.12f;
	Told = 0;
	Combo = 0;
	ServerSwing();
}

void ASatPawn::Knock(FSatBody& B, float Force, uint8 How, const FVector& Way)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatSky* Sky = ASatSky::Get(this);
	const double Now = G->Now();
	FSatHit H;
	H.Id = B.Id;
	H.How = How;
	H.Force = (uint8)FMath::Clamp(FMath::RoundToInt32(Force * 100.f), 10, 200);
	H.Way = Way.GetSafeNormal(UE_SMALL_NUMBER, Dir);
	Pending.Add(H);

	const double Hurt = Sky->DamageOf(B, Slot(), Force, Things);
	const bool bLoose = B.Hp - Hurt <= 0.001;
	const bool bCrit = G->Stats.Has(ESatFlag::Crits) && Force >= SatSwing::CritForce && How != FSatHit::Magnet;
	const bool bStick = bLoose && bLine && Sky->Sticks(B) && Things < SatSwing::Most;
	B.HitAt = Now;
	B.Glint = 1.f;
	B.SeenHp = (float)FMath::Max(0.0, B.Hp - Hurt);
	B.Nudge += FVector(H.Way) * (bLoose ? 25.0 : 45.0 + 55.0 * Force) * G->Room();
	Combo = Now - LastHit > 1.6 ? 0 : Combo + 1;
	LastHit = Now;
	if (!HasAuthority())
	{
		// the host will say the same in a moment
		B.Hp = B.SeenHp;
		if (bStick && B.State == ESatBodyState::Free)
		{
			B.PredAt = Now;
			B.Holder = (uint8)(Slot() + 1);
			B.Order = (uint8)FMath::Min(Things, 250);
			B.StuckAt = Now;
			B.StuckFrom = B.View;
			++Things;
		}
	}
	if (bStick) BallKick = FMath::Min(1.f, BallKick + 0.55f);
	else if (!bLoose && How == FSatHit::Ball)
	{
		// it bounces off what it cannot move
		BallVel *= 0.55;
		HitStop = FMath::Max(HitStop, 0.05f);
	}
	else if (How == FSatHit::Ball) HitStop = FMath::Max(HitStop, bCrit ? 0.05f : 0.014f);

	const ESatClass C = FSatData::Species(B.Species).Class;
	const FVector To = (CameraLocation - B.View).GetSafeNormal();
	const FVector At = B.View + To * B.Radius * 75.0;
	const float Big = FMath::Clamp(B.Radius, 0.6f, 5.f);
	if (USatAudio* A = USatAudio::Get(this))
	{
		A->Ui(B.Is(SatBody::Anchor) ? TEXT("knock_metal") : KnockSound(C), FMath::Clamp(0.35f + 0.35f * Force, 0.f, 0.95f), FMath::FRandRange(0.92f, 1.08f) * FMath::Clamp(1.25f - Big * 0.11f, 0.65f, 1.2f));
		if (bLoose) A->Ui(TEXT("pluck"), 0.42f, Tune(Combo));
		if (bCrit) A->Ui(TEXT("hook_crit"), 0.5f, FMath::FRandRange(0.95f, 1.05f));
	}
	if (ASatFx* Fx = ASatFx::Get(this))
	{
		const FLinearColor Col = Sky->ColourOf(B);
		Fx->Flash(At, (bCrit ? 520.f : 260.f) + Big * 90.f, 0.13f, bCrit ? FLinearColor(1.f, 0.88f, 0.4f) : FMath::Lerp(Col, FLinearColor::White, 0.6f), bLoose ? 0.75f : 0.5f);
		Fx->Burst(ESatBit::Shard, At, (To + FVector(H.Way)).GetSafeNormal(UE_SMALL_NUMBER, Dir), Col, bLoose ? 6 : 4, 620.f + 380.f * Force, 8.f + Big * 5.f, 0.55f, 1.2f, 0.25f);
		Fx->Burst(ESatBit::Star, At, To, bCrit ? FLinearColor(1.f, 0.82f, 0.25f) : FLinearColor(0.92f, 0.96f, 1.f), bCrit ? 14 : 3, 700.f, 9.f + Big * 3.f, 0.45f, 1.3f, 1.7f);
		// one word is enough, however many things a fast swing goes through
		if (const double T = GetWorld()->GetTimeSeconds(); bCrit && T - LastCrack > 0.45) { LastCrack = T; Fx->Pop(At, Dir, TEXT("Crack!"), FLinearColor(1.f, 0.85f, 0.3f), 1.15f, -1, 0.7f); }
		Fx->Shake(bCrit ? 0.13f : bLoose ? 0.035f : 0.075f);
	}
}

void ASatPawn::Sweep(const FVector& From, const FVector& To, double Radius, float Force, uint8 How)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatSky* Sky = ASatSky::Get(this);
	const double Now = G->Now(), R = G->Radius();
	const double Reach = LineReach();
	const FVector Eye = CameraLocation / SatM, Me = Feet();
	const double Far = FMath::Max((To - Eye).Size(), Radius + 0.5);
	const FVector A = (From - Eye).GetSafeNormal(UE_SMALL_NUMBER, Dir), C = (To - Eye).GetSafeNormal(UE_SMALL_NUMBER, Dir);
	const double Own = FMath::Asin(FMath::Clamp(Radius / Far, 0.0, 1.0));
	const FVector Way = (To - From).GetSafeNormal(UE_SMALL_NUMBER, C);
	for (FSatBody& B : Sky->Bodies.Items)
	{
		if (B.Shown < 0.35f || B.Hp <= 0.f || B.State == ESatBodyState::Held || Now - B.HitAt < SatSwing::Again || (B.PredAt > 0.0 && Now - B.PredAt < 0.7) || !Sky->Target(B, Now)) continue;
		const FVector P = B.View / SatM, V = P - Eye;
		const double D = V.Size();
		if (D < 0.5 || FVector::Dist(P, Me) - B.Radius > Reach) continue;
		// judged as it looks from here: whether something is a little nearer or further away does not matter
		const FVector U = V / D;
		const FVector Near = FMath::ClosestPointOnSegment(U, A, C).GetSafeNormal(UE_SMALL_NUMBER, C);
		const double Disc = FMath::Asin(FMath::Clamp(B.Radius / FMath::Max(D, B.Radius + 0.1), 0.0, 1.0));
		if (SatMath::Angle(U, Near) > Own + Disc * 0.92 + 0.013 || Hidden(Eye, U, D, R)) continue;
		Knock(B, Force, How, Way);
	}
}

void ASatPawn::Swing(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatSky* Sky = ASatSky::Get(this);
	const ASatPlayerState* P = Player();
	const FSatStats& S = P->Stats();
	USatAudio* Audio = USatAudio::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	const double Now = G->Now(), Room = G->Room();
	const int32 N = Things, Most = Sky->LineOf(Slot());

	if (!Input.bReel) { LetGo(ESatDrop::LetGo); return; }
	if (Input.bMoor)
	{
		if (!S.Has(ESatFlag::Moor)) { if (ASatPlayerController* PC = Cast<ASatPlayerController>(GetController())) PC->Note(TEXT("Light Mooring Rope on the star chart to tie a haul up as a moon")); }
		else if (N > 0) ServerMoor();
	}

	// ---- how far out it hangs: as far as whatever is near the crosshair
	const FVector Eye = CameraLocation / SatM, Aim = AimDir();
	double Sum = 0.5, Mean = 0.5 * UsualDepth * Room;
	for (const FSatBody& B : Sky->Bodies.Items)
	{
		if (B.Hp <= 0.f || B.State == ESatBodyState::Held || !Sky->Target(B, Now)) continue;
		const FVector V = B.View / SatM - Eye;
		const double D = V.Size(), Off = SatMath::Angle(Aim, V / FMath::Max(D, 0.1));
		if (Off > 0.32 || D > 60.0 * Room) continue;
		const double W = FMath::Square(1.0 - Off / 0.32);
		Sum += W;
		Mean += W * D;
	}
	Depth = SatMath::Ease(Depth, (float)FMath::Clamp(Mean / Sum, 13.0 * Room, 46.0 * Room), 6.f, Dt);
	double Far = Depth;
	FVector Spot;
	double Floor = 0.0;
	if (AimGround(Spot, 1000.0, &Floor) && Floor < Far) Far = Floor + 1.2 * Room;     // pointing at the ground drives it in
	const FVector Goal = Eye + Aim * Far;

	// ---- a weight on a spring
	float Left = Dt;
	if (HitStop > 0.f) { Left = Dt - FMath::Min(HitStop, Dt) * 0.85f; HitStop -= Dt; }
	const double W = SatSwing::Stiff(N, Most) * (G->Frenzy() ? 1.12 : 1.0);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Left * 125.f), 1, 14);
	const double H = Left / Steps;
	const FVector Was = Ball;
	for (int32 i = 0; i < Steps; ++i)
	{
		BallVel += ((Goal - Ball) * W * W - BallVel * 2.0 * 0.60 * W) * H;
		Ball += BallVel * H;
	}

	// ---- the ground
	const FVector Up = Ball.GetSafeNormal(UE_SMALL_NUMBER, Dir);
	const double Low = FMath::Max(G->Ground(Up), G->Sea()) + FMath::Min((double)BallRadius, 3.0 * Room) * 0.55;
	if (Ball.Size() < Low)
	{
		const double Down = -(BallVel | Up);
		Ball = Up * Low;
		GroundTime += Dt;
		if (N > 0 && UpTime > 0.2f && (Down > 13.0 * Room || GroundTime > 0.35f)) { LetGo(ESatDrop::Whip, (float)FMath::Clamp((Down / Room - 15.0) / 45.0, 0.0, 1.0)); return; }
		if (Down > 0.0) BallVel += Up * Down * 1.15;
	}
	else { GroundTime = 0.f; UpTime += Dt; }

	// ---- what it runs into
	const float Force = ForceNow();
	Sweep(Was, Ball, BallRadius, Force, FSatHit::Ball);
	if (S.Has(ESatFlag::Bolas)) { const FVector At = BolasAt(); Sweep(At, At, 0.8 * Room, FMath::Max(1.f, Force * 0.9f), FSatHit::Bolas); }
	MagnetWait -= Dt;
	if (MagnetWait <= 0.f && N > 0 && N < Most && (bMagnetic || P->TradeKind() == ESatTrade::Magpie))
	{
		// only what comes loose at once, and never more than the line holds: greed is up to you
		const double Pull = S[ESatStat::Magnet] * Room + BallRadius;
		FSatBody* Best = nullptr;
		double BestGap = Pull;
		for (FSatBody& B : Sky->Bodies.Items)
		{
			if (B.Shown < 0.35f || B.Hp <= 0.f || B.State != ESatBodyState::Free || Now - B.HitAt < SatSwing::Again || (B.PredAt > 0.0 && Now - B.PredAt < 0.7) || !Sky->Sticks(B) || !Sky->Target(B, Now)) continue;
			const double Gap = FVector::Dist(B.View / SatM, Ball) - B.Radius;
			if (Gap < BestGap && Sky->DamageOf(B, Slot(), 1.f, N) >= B.Hp) { BestGap = Gap; Best = &B; }
		}
		MagnetWait = Best ? 0.085f : 0.03f;
		if (Best)
		{
			if (Fx) Fx->Segment(Best->View, Ball * SatM, 5.f, FLinearColor(0.6f, 0.85f, 1.f), 1.6f);
			Knock(*Best, 1.f, FSatHit::Magnet, Ball - Best->View / SatM);
		}
	}
	SendHits();

	// ---- greed
	const uint8 Grade = N >= Most ? (uint8)SatSwing::Grade(N, Most) : 0;
	if (Grade > Told)
	{
		Told = Grade;
		if (Audio) Audio->Ui(TEXT("full_line"), 0.6f, 1.f + 0.12f * (Grade - (uint8)ESatGrade::Full));
		if (Fx)
		{
			const FLinearColor Tone = Grade == (uint8)ESatGrade::Mad ? FLinearColor(1.f, 0.35f, 0.45f) : Grade == (uint8)ESatGrade::Over ? FLinearColor(1.f, 0.6f, 0.2f) : FLinearColor(1.f, 0.88f, 0.4f);
			Fx->Halo(Ball * SatM, (CameraLocation - Ball * SatM).GetSafeNormal(), BallRadius * 90.f, BallRadius * 260.f + 250.f, 0.45f, Tone, 0.9f);
			Fx->Burst(ESatBit::Star, Ball * SatM, Dir, Tone, 10 + 4 * Grade, 900.f, 13.f + 3.f * Grade, 0.6f, 1.6f, 1.8f);
		}
	}
	const bool bSafe = G->Frenzy() || (P->TradeKind() == ESatTrade::Angler && P->AbilityOn(Now));
	const float Tears = SatSwing::Tear(N, Most);
	if (Tears > 0.f && !bSafe) Strain += Dt * Tears / FMath::Max(0.2f, (float)S[ESatStat::Strain]);
	else Strain = FMath::Max(0.f, Strain - Dt * 0.7f);
	if (Strain >= 1.f)
	{
		if (S.Has(ESatFlag::SafeLine) && !bSafeUsed)
		{
			bSafeUsed = true;
			Strain = 0.f;
			if (Audio) Audio->Ui(TEXT("strain_save"), 0.8f);
			if (Fx) { Fx->Pop(HeadCm() + Dir * 60.0, Dir, TEXT("The knot holds!"), FLinearColor(0.6f, 1.f, 0.7f), 1.2f); Fx->Shake(0.2f); }
		}
		else { LetGo(ESatDrop::Torn); return; }
	}
	if (Audio)
	{
		const float Fast = (float)FMath::Clamp(BallVel.Size() / (70.0 * Room), 0.0, 1.0);
		Audio->Loop(TEXT("swing"), TEXT("swing_loop"), HeadCm(), Fast * Fast * 0.55f, 0.7f + 0.55f * Fast - 0.18f * FMath::Min(1.f, (float)N / FMath::Max(1, Most)), true);
		if (Strain > 0.02f) Audio->Loop(TEXT("strain"), TEXT("strain_loop"), HeadCm(), FMath::Clamp(0.25f + Strain * 0.75f, 0.f, 0.95f), 0.8f + 0.7f * Strain, true);
	}
	if (Fx && Strain > 0.35f) Fx->Shake(Dt * 2.2f * (Strain - 0.3f));
}

void ASatPawn::LetGo(ESatDrop Why, float Whip)
{
	const ASatGameState* G = ASatGameState::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	const FVector Up = Ball.GetSafeNormal(UE_SMALL_NUMBER, Dir);
	// letting go in the middle of a downward yank throws it down
	if (Why == ESatDrop::LetGo && G) Whip = (float)FMath::Clamp((-(BallVel | Up) / G->Room() - 14.0) / 50.0, 0.0, 1.0);
	SendHits();
	ServerDrop(Why == ESatDrop::Whip ? Up : DropDir(), (uint8)FMath::RoundToInt32(Whip * 255.f), (uint8)Why);
	bLine = false;
	Fish = EFish::Back;
	BackLeft = Why == ESatDrop::Torn ? 0.55f : 0.12f;
	Strain = 0.f;
	Combo = 0;
	if (Why == ESatDrop::Torn)
	{
		LastSnap = G ? G->Now() : 0.0;
		if (Audio) Audio->Ui(TEXT("snap"), 1.f);
		if (Fx)
		{
			Fx->Shake(0.45f);
			Fx->Pop(HeadCm() + Dir * 60.0, Dir, TEXT("The line tore!"), FLinearColor(0.95f, 0.35f, 0.25f), 1.4f);
			Fx->Burst(ESatBit::Star, Ball * SatM, Dir, FLinearColor(1.f, 0.4f, 0.25f), 18, 1100.f, 16.f, 0.7f, 1.6f, 1.6f);
		}
		Vel += Dir * 2.0 - SatMath::Tangent(Ball * SatM - FeetCm(), Dir) * 3.0;
	}
	else if (Things > 0 && Audio) Audio->Ui(TEXT("release"), 0.5f, 1.15f - 0.3f * FMath::Min(1.f, BallRadius / 5.f));
}

void ASatPawn::TickBoomerang(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = Player();
	ASatFx* Fx = ASatFx::Get(this);
	if (!G || !P) return;
	const double Now = G->Now(), Room = G->Room();
	BoomWait = FMath::Max(0.f, BoomWait - Dt);
	if (IsMine() && bBoomAsked && BoomWait <= 0.f && G->bPlaying && !G->Nova.bActive && !IsFlat() && P->Stats().Has(ESatFlag::Boomerang))
	{
		BoomFrom = HeadCm() / SatM;
		BoomWay = AimDir();
		BoomT0 = Now;
		bBoomOut = true;
		BoomAt = HeadCm();
		BoomWait = BoomRest;
		ServerBoomerang(BoomFrom * SatM, BoomWay);
		CastSwing = FMath::Max(CastSwing, 0.6f);
		if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("boomerang"), 0.75f);
	}
	bBoomAsked = false;
	if (!bBoomOut) return;
	const double U = (Now - BoomT0) / BoomFlight;
	if (U >= 1.0 || U < -0.2) { bBoomOut = false; return; }
	// out and back in a wide loop, home to wherever its owner is by now
	const FVector Side = (BoomFrom.GetSafeNormal() ^ BoomWay).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
	const double T = FMath::Clamp(U, 0.0, 1.0);
	const FVector Was = BoomAt;
	const FVector Home = FMath::Lerp(BoomFrom, HeadCm() / SatM, T * T);
	BoomAt = (Home + BoomWay * 33.0 * Room * FMath::Sin(T * UE_DOUBLE_PI) + Side * 10.0 * Room * FMath::Sin(T * UE_DOUBLE_TWO_PI)) * SatM;
	const double Floor = (G->Ground(BoomAt.GetSafeNormal()) + 0.8) * SatM;
	if (BoomAt.Size() < Floor) BoomAt = BoomAt.GetSafeNormal() * Floor;
	if (IsMine() && ASatSky::Get(this))
	{
		Sweep(Was / SatM, BoomAt / SatM, 1.5 * Room * FMath::Sqrt(P->Stats()[ESatStat::HookSize]), 1.35f, FSatHit::Boomerang);
		SendHits();
	}
	if (Fx)
	{
		Fx->Glow(BoomAt, 260.f * (float)Room, FLinearColor(1.f, 0.85f, 0.45f), 0.55f);
		if (FMath::FRand() < Dt * 60.f) Fx->Burst(ESatBit::Star, BoomAt, Dir, FLinearColor(1.f, 0.8f, 0.35f), 1, 80.f, 13.f, 0.5f, 1.5f, 1.5f);
	}
}

void ASatPawn::TickFishing(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatSky* Sky = ASatSky::Get(this);
	const ASatPlayerState* P = Player();
	if (!G || !Sky || !P) return;

	if (Input.bPing)
	{
		FVector D;
		if (LockId) ServerPing(LockId, Dir);
		else if (AimGround(D, 1000.0)) ServerPing(0, D);
	}
	bBoomAsked = Input.bCut && Tool == ESatTool::Rod && Fish != EFish::Zipping;
	if (!Input.bReel) bWaitUp = false;
	if (Sky->Whopper.Phase == ESatWhop::None) bMet = false;
	else if (!bMet && Fish != EFish::Zipping && !IsFlat() && (On || Sky->Whopper.Phase != ESatWhop::Coming || G->Now() - Sky->Whopper.T0 > 0.7))
	{
		// alone it always comes to where you are, a crew may be all over the planet
		bMet = true;
		if ((Sky->Whopper.Phase == ESatWhop::Coming || Sky->Whopper.Phase == ESatWhop::Fight) && SatMath::Angle(Place(), FVector(Sky->Whopper.Dir).GetSafeNormal()) > 0.6) Gather();
	}
	// a jump takes you off a moon. The moons also make room for what is coming, far out: everybody gets off first.
	if (On && Fish != EFish::Zipping && (Input.bJumpHit || Sky->Whopper.Phase != ESatWhop::None)) DiveHome();

	switch (Fish)
	{
	case EFish::Idle:
		if (Input.bReel && !bWaitUp && Tool == ESatTool::Rod && G->bPlaying && !G->Nova.bActive && Sky->Whopper.Phase != ESatWhop::Heave && Sky->Whopper.Phase != ESatWhop::Falling) Throw();
		break;
	case EFish::Back:
		BackLeft -= Dt;
		if (BackLeft <= 0.f) Fish = EFish::Idle;
		break;
	case EFish::Flying: Fly(Dt); break;
	case EFish::Swing: Swing(Dt); break;
	default: break;
	}

	// until the host has heard about it, what was let go falls all the same
	if (Fish != EFish::Swing && Things > 0 && !HasAuthority())
	{
		const FVector Land = DropDir();
		BallVel += (Land * G->Ground(Land) - Ball).GetSafeNormal() * 110.0 * G->Room() * Dt;
		Ball += BallVel * Dt;
		const double Floor = G->Ground(Ball.GetSafeNormal()) + BallRadius * 0.4;
		if (Ball.Size() < Floor) { Ball = Ball.GetSafeNormal() * Floor; BallVel = FVector::ZeroVector; }
	}
}

// ---------------------------------------------------------------- building

bool ASatPawn::AimGround(FVector& OutDir, double MaxDist, double* OutFar) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return false;
	const FVector Eye = CameraLocation / SatM, Aim = AimDir();
	double T = 0.5;
	for (int32 i = 0; i < 160; ++i)
	{
		const FVector P = Eye + Aim * T;
		const double R = P.Size();
		const FVector D = P / FMath::Max(R, 0.01);
		const double Over = R - FMath::Max(G->Ground(D), G->Sea());
		if (Over < 0.04) { OutDir = D; if (OutFar) *OutFar = T; return SatMath::Angle(D, Place()) * G->Radius() <= MaxDist; }
		T += FMath::Clamp(Over * 0.55, 0.05, 6.0);
		if (T > 320.0) break;
	}
	return false;
}

void ASatPawn::StartPlacing(ESatMachine M)
{
	Tool = ESatTool::Place;
	PlaceKind = M;
	if (Fish == EFish::Swing) LetGo(ESatDrop::LetGo);
	else if (Fish != EFish::Idle) HookBack(true);
}

void ASatPawn::StartCarry(int32 Id)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	for (const FSatPlaced& M : G->Run.Placed) if (M.Id == Id) { Tool = ESatTool::Carry; CarryId = Id; PlaceKind = M.Machine(); PlaceYaw = M.Yaw; }
}

void ASatPawn::StopTool()
{
	if (Tool == ESatTool::Carry && CarryId) if (ASatPlayerController* PC = Cast<ASatPlayerController>(GetController())) PC->ServerSetDown(CarryId, FVector::ZeroVector, 0.f);
	Tool = ESatTool::Rod;
	CarryId = 0;
	bWaitUp = true;
}

void ASatPawn::TickTools(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatPlayerController* PC = Cast<ASatPlayerController>(GetController());
	ASatMachines* Yard = ASatMachines::Get(this);
	if (!G || !PC || !Yard) return;

	if (Tool == ESatTool::Rod)
	{
		if (Input.bUse && Fish != EFish::Swing && !IsFlat() && On == 0)
		{
			const int32 Sheep = Yard->NearSheep(Dir, 2.6);
			const int32 Id = Yard->Near(Dir, 2.0);
			if (Sheep >= 0) PC->PatSheep(Sheep);
			else if (Id)
			{
				const FSatPlaced* M = G->Run.Placed.FindByPredicate([Id](const FSatPlaced& X) { return X.Id == Id; });
				if (M && M->Machine() == ESatMachine::Lighthouse) PC->OpenPanel(0);
				else if (M && !M->HeldBy) PC->ServerGrab(Id);
			}
		}
		return;
	}

	PlaceYaw = FMath::Fmod(PlaceYaw + Input.Turn + 360.f, 360.f);
	FVector D;
	if (!AimGround(D, 22.0)) D = SatMath::Walk(Place(), SatMath::Tangent(Fwd, Place()), FMath::GetMappedRangeValueClamped(FVector2D(-50, 20), FVector2D(4.0, 14.0), (double)Pitch) / G->Radius());
	PlaceDir = D;
	const int32 Ignore = Tool == ESatTool::Carry ? CarryId : 0;
	PlaceWhy.Reset();
	bPlaceOk = Tool == ESatTool::Carry || FSatRules::CanPlace(G->Run, G->Meta, G->Stats, PlaceKind, &PlaceWhy);
	if (bPlaceOk && !FSatRules::SpotFree(G->Run, PlaceKind, PlaceDir, Ignore, G->Radius())) { bPlaceOk = false; PlaceWhy = TEXT("Something is in the way"); }
	PlaceBonus = FSatRules::NeighbourBonus(G->Run, G->Stats, PlaceKind, PlaceDir, Ignore, G->Radius());
	Yard->Ghost(PlaceKind, PlaceDir, PlaceYaw, bPlaceOk);
	if (Input.bReelHit || Input.bUse)
	{
		if (bPlaceOk)
		{
			if (Tool == ESatTool::Carry) PC->ServerSetDown(CarryId, PlaceDir, PlaceYaw);
			else PC->ServerPlace((uint8)PlaceKind, PlaceDir, PlaceYaw);
			Tool = ESatTool::Rod;
			CarryId = 0;
			bWaitUp = true;
		}
		else { if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("ui_error"), 0.5f); PC->Note(PlaceWhy); }
	}
	else if (Input.bCut) StopTool();
}
