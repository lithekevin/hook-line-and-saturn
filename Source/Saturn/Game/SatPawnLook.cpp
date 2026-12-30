// What an angler looks like. Built from parts and moved by hand, there are no animation assets.
#include "Components/StaticMeshComponent.h"
#include "Core/SatSwing.h"
#include "Engine/StaticMesh.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/SatSky.h"
#include "GameFramework/PlayerController.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"

namespace
{
	FQuat Bend(const FVector& Axis, double Radians) { return FQuat(Axis, Radians); }
	/** Turns a limb that hangs straight down so that it points along D */
	FQuat Limb(const FVector& D) { return FQuat::FindBetweenNormals(FVector(0, 0, -1), D.GetSafeNormal()); }
	const FVector XAx(1, 0, 0), YAx(0, 1, 0), ZAx(0, 0, 1);
}

bool ASatPawn::TurnPose(float Dt)
{
	const ASatPlayerState* P = Player();
	if (!Torso)
	{
		auto Part = [this](const TCHAR* Mesh, USceneComponent* Parent, const FVector& At)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(Parent);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetStaticMesh(USatAssets::Mesh(Mesh));
			C->SetRelativeLocation(At);
			C->RegisterComponent();
			return C;
		};
		Torso = Part(TEXT("char_body"), Squash, FVector(0, 0, 40));
		Head = Part(TEXT("char_head"), Torso, FVector(0, 0, 48));
		Eyes = Part(TEXT("char_eyes"), Head, FVector(32.6, 0, 28.2));
		Hat = Part(TEXT("hat_bucket"), Head, FVector(0, 0, 60));
		for (int32 i = 0; i < 2; ++i)
		{
			const double Side = i == 0 ? 1.0 : -1.0;    // 0 is the right hand
			Arms[i] = Part(TEXT("char_arm"), Torso, FVector(0, 28.8 * Side, 32.5));
			Legs[i] = Part(TEXT("char_leg"), Torso, FVector(0, 12.6 * Side, -2));
		}
		Rod = Part(TEXT("rod"), Squash, FVector::ZeroVector);
		RodReel = Part(TEXT("rod_reel"), Rod, FVector(20.5, 0, 10.4));
		Hook = Part(TEXT("hook"), Root, FVector::ZeroVector);
		Hook->SetUsingAbsoluteLocation(true);
		Hook->SetUsingAbsoluteRotation(true);
		Hook->SetUsingAbsoluteScale(true);
	}
	if (P && P->Hat != WornHat) { WornHat = P->Hat; Hat->SetStaticMesh(USatAssets::Mesh(FString(TEXT("hat_")) + FSatData::Hat(WornHat).Id)); }
	if (P && P->Slot != WornColour)
	{
		WornColour = P->Slot;
		const FLinearColor C = FLinearColor::FromSRGBColor(P->Colour());
		for (UStaticMeshComponent* M : { Torso.Get(), Head.Get(), Hat.Get(), Arms[0].Get(), Arms[1].Get(), Legs[0].Get(), Legs[1].Get(), Rod.Get(), RodReel.Get(), Hook.Get() })
			M->SetCustomPrimitiveDataVector4(0, FVector4(C.R, C.G, C.B, 1.f));
	}
	return true;
}

bool ASatPawn::Adrift(FVector& Foot, FQuat& Q) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!G || !G->Gone() || !PC || !PC->PlayerCameraManager) return false;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FQuat Look = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
	const int32 S = FMath::Clamp(Slot(), 0, SatMaxPlayers - 1);
	const double T = G->Now(), A = T - G->Nova.Start - 5.0;
	static const FVector Places[SatMaxPlayers] = { FVector(980, -455, -95), FVector(980, 455, -70), FVector(1500, -690, 95), FVector(1500, 700, 120) };
	// blown out of the light, then slower and slower
	const double Near = 1.0 - FMath::Exp(-A * 1.1);
	const FVector P = FVector(FMath::Lerp(5200.0, Places[S].X, Near), Places[S].Y * (0.3 + 0.7 * Near), Places[S].Z + 26.0 * FMath::Sin(T * 0.45 + S * 1.7));
	Foot = Eye + Look.RotateVector(P);
	const double Spin = 5.0 * FMath::Exp(-A * 0.7);
	Q = Look * FQuat(FVector(0, 0, 1), UE_DOUBLE_PI + 0.75 * FMath::Sin(T * 0.23 + S * 2.1)) * FQuat(FVector(1, 0, 0), 0.42 * FMath::Sin(T * 0.31 + S) + Spin) * FQuat(FVector(0, 1, 0), 0.24 * FMath::Sin(T * 0.27 + S * 1.3));
	return true;
}

FVector ASatPawn::RodTip() const { return RodHand + RodQ.GetForwardVector() * 113.0; }

void ASatPawn::Pose(float Dt)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = Player();
	const ASatSky* Sky = ASatSky::Get(this);
	if (!G || !P || !TurnPose(Dt)) return;
	const double Now = G->Now();
	FVector Foot = FeetCm();
	FQuat Q = SatMath::Frame(Fwd, Dir);
	const bool bAdrift = Adrift(Foot, Q);
	const FVector Ahead = Q.GetForwardVector(), Above = Q.GetUpVector();
	SetActorLocationAndRotation(Foot, Q);

	const bool bGround = (Flags & SatFlag::Ground) != 0 && !bAdrift;
	const bool bFlat = (Flags & SatFlag::Flat) != 0 && !bAdrift;
	const bool bZip = (Flags & SatFlag::Zip) != 0;
	const FVector Vl = Q.UnrotateVector(Vel);        // forward, right, up in m/s
	const FVector Flat2(Vl.X, Vl.Y, 0.0);
	const double Speed = Flat2.Size();

	// ---- squash and stretch
	const float SquashTo = bFlat ? 0.09f : 1.f;
	SquashSpeed += (SquashTo - SquashSpring) * (bFlat ? 900.f : 260.f) * Dt;
	SquashSpeed *= FMath::Exp(-(bFlat ? 26.f : 11.f) * Dt);
	SquashSpring = FMath::Clamp(SquashSpring + SquashSpeed * Dt, 0.07f, 1.7f);
	LandDip = FMath::Max(0.f, LandDip - Dt * 4.5f);
	const float High = SquashSpring * (1.f - 0.28f * FMath::Sin(LandDip * UE_PI)) * (bGround ? 1.f : 1.f + FMath::Clamp((float)Vl.Z * 0.012f, -0.06f, 0.10f));
	const float Wide = FMath::Clamp(FMath::Pow(FMath::Max(High, 0.07f), -0.42f), 0.8f, 2.4f);
	Squash->SetRelativeScale3D(FVector(Wide, Wide, High));

	// ---- legs
	StepPhase += (float)(Speed * Dt * 1.75);
	const float Stride = bGround ? FMath::Clamp((float)Speed / 6.5f, 0.f, 1.15f) : 0.f;
	const FVector Along = Speed > 0.2 ? Flat2 / Speed : FVector(1, 0, 0);
	const FVector SwingAxis = (ZAx ^ Along) * -1.0;
	for (int32 i = 0; i < 2; ++i)
	{
		const float Ph = StepPhase + (i ? UE_PI : 0.f);
		double A = FMath::Sin(Ph) * 0.85 * Stride;
		double Lift = FMath::Max(0.f, FMath::Cos(Ph)) * 5.5 * Stride;
		if (!bGround) { A = (i ? 0.55 : -0.45) + (bAdrift ? 0.30 * FMath::Sin(Now * 0.9 + i * 2.0) : 0.12 * FMath::Sin(Now * 7.0 + i)); Lift = i ? 7.0 : 2.0; }
		if (bZip) { A = -0.9 + 0.2 * FMath::Sin(Now * 22.0 + i * 2.0); Lift = 0; }
		Legs[i]->SetRelativeLocation(FVector(0, i ? -12.6 : 12.6, -2 + Lift));
		Legs[i]->SetRelativeRotation(Bend(bGround ? SwingAxis : -YAx, A));
	}
	const int32 Step = FMath::FloorToInt32(StepPhase / UE_PI);
	if (Step != StepNo)
	{
		StepNo = Step;
		if (bGround && Stride > 0.25f && !bFlat)
			if (USatAudio* Au = USatAudio::Get(this))
			{
				static const TCHAR* const Steps[] = { TEXT("step_1"), TEXT("step_2"), TEXT("step_3") };
				if (Flags & SatFlag::Wade) { if (Step & 1) Au->Play(TEXT("splash"), Foot, 0.16f, 1.35f); }
				else Au->Play(Steps[(uint32)Step % 3u], Foot, IsMine() ? 0.32f : 0.22f, FMath::FRandRange(0.92f, 1.08f));
			}
	}

	// ---- body
	const double Bob = bGround ? FMath::Abs(FMath::Sin(StepPhase)) * 4.6 * Stride + FMath::Sin(Now * 2.1 + P->Slot) * 0.7 * (1.0 - FMath::Min(1.f, Stride)) : 0.0;
	double LeanF = FMath::Clamp(Vl.X * 0.016, -0.2, 0.24), LeanR = FMath::Clamp(Vl.Y * 0.014, -0.18, 0.18), Twist = 0.0, Drop = 0.0;
	if (bZip) LeanF = 0.95;
	const bool bPulling = HasLine() && !bAdrift && !bFlat;
	const double Load = bPulling ? FMath::Clamp(Things / 12.0, 0.0, 1.0) : 0.0;
	if (bPulling)
	{
		// the whole body goes into the swing
		const double Side = FMath::Clamp(Q.UnrotateVector(BallVel).Y / (34.0 * G->Room()), -1.3, 1.3);
		LeanF -= 0.07 + 0.17 * Load + 0.10 * Strain;
		LeanR += Side * 0.20;
		Twist = Side * 0.42;
		Drop = 2.0 + 4.0 * Load;
	}

	FVector ArmDir[2] = { FVector(0.74, 0.10, -0.52), FVector(0.05, -0.16, -1.0) };
	ArmDir[1] = Bend(-YAx, -FMath::Sin(StepPhase) * 0.75 * Stride).RotateVector(ArmDir[1]);
	if (!bGround && !bZip) ArmDir[1] = FVector(0.1, -0.9, 0.25 + 0.15 * FMath::Sin(Now * (bAdrift ? 1.1 : 9.0)));

	// ---- where the rod wants to point
	const FVector UpW = Above;
	FVector RodWant = (Ahead * 0.72 + UpW * 0.70).GetSafeNormal();
	FVector Target = FVector::ZeroVector;
	bool bBusy = false;
	const bool bMine = IsMine();
	const ESatHook State = bMine ? (Fish == EFish::Flying ? ESatHook::Flying : Fish == EFish::Swing ? ESatHook::Swing : Fish == EFish::Zipping && Arc <= 0.0 ? ESatHook::Zip : ESatHook::None) : HasLine() ? ESatHook::Swing : Line.State == ESatHook::Swing ? ESatHook::None : Line.State;
	if (State == ESatHook::Swing) { Target = Ball * SatM; bBusy = true; }
	else if (State == ESatHook::Flying) { Target = bMine ? HookPos : FVector(Line.At); bBusy = true; }
	else if (State == ESatHook::Zip)
	{
		const uint8 M = bMine ? ZipMoon : (uint8)Line.Body;
		Target = (M ? Centre(M) * SatM : FVector::ZeroVector) + (bMine ? ZipAt : FVector(Line.At));
		bBusy = true;
	}
	CastSwing = FMath::Max(0.f, CastSwing - Dt * 5.5f);
	if (bBusy)
	{
		const FVector To = (Target - HeadCm()).GetSafeNormal();
		const double T = State == ESatHook::Swing ? 0.45 + 0.6 * Load : 0.9;
		RodWant = (To * (0.55 + 0.5 * T) + UpW * (0.62 - 0.42 * T) + Ahead * 0.15).GetSafeNormal();
		if (State == ESatHook::Swing && Strain > 0.1f) RodWant = (RodWant + FMath::VRand() * 0.06 * Strain).GetSafeNormal();
	}
	if (CastSwing > 0.f)
	{
		// back over the shoulder, then a whip forward
		const double K = CastSwing > 0.62f ? (1.0 - CastSwing) / 0.38 : CastSwing / 0.62;
		RodWant = (RodWant * (1.0 - K) + (UpW * 0.9 - Ahead * 0.65) * K).GetSafeNormal();
		Twist = -0.35 * K;
	}

	// ---- emotes
	const float Et = (float)(Now - EmoteStart);
	bool bHappy = false, bRodAway = false;
	if (Emote && !bBusy)
	{
		bHappy = true;
		switch (Emote)
		{
		case 1: ArmDir[1] = FVector(0.15, -0.55 + 0.35 * FMath::Sin(Et * 13.f), 1.0); break;
		case 2:
			Twist = FMath::Sin(Et * 7.f) * 0.55; Drop = FMath::Abs(FMath::Sin(Et * 7.f)) * 6.0; LeanR = FMath::Sin(Et * 7.f) * 0.2;
			ArmDir[0] = FVector(0.3, 0.6, 0.6 * FMath::Sin(Et * 7.f)); ArmDir[1] = FVector(0.3, -0.6, -0.6 * FMath::Sin(Et * 7.f)); bRodAway = true; break;
		case 3:
			Drop = -FMath::Abs(FMath::Sin(Et * 8.f)) * 16.0; ArmDir[0] = FVector(0.1, 0.45, 1.0); ArmDir[1] = FVector(0.1, -0.45, 1.0); bRodAway = true; break;
		default: ArmDir[1] = FVector(0.75, 0.35, 0.72); LeanF = 0.08 + 0.03 * FMath::Sin(Et * 9.f); break;
		}
	}
	if (Flags & SatFlag::Carry) { ArmDir[0] = FVector(0.25, 0.25, 1.0); ArmDir[1] = FVector(0.25, -0.25, 1.0); bRodAway = true; Drop = 4.0; }

	const FQuat TorsoQ = Bend(ZAx, Twist) * Bend(YAx, LeanF) * Bend(XAx, LeanR);
	Torso->SetRelativeLocationAndRotation(FVector(0, 0, 40 + Bob - Drop), TorsoQ);
	const double Look = FMath::DegreesToRadians(FMath::Clamp((double)Pitch, -45.0, 60.0)) * 0.62;
	Head->SetRelativeRotation(Bend(YAx, -Look - LeanF * 0.7) * Bend(XAx, FMath::Sin(Now * 0.7 + P->Slot * 2.0) * 0.03));

	if (bBusy) ArmDir[0] = Q.UnrotateVector(RodWant) * 0.75 + FVector(0.45, 0.05, -0.15);
	// both hands on the rod while there is something to swing
	if (State == ESatHook::Swing && !bZip) ArmDir[1] = Q.UnrotateVector(RodWant) * 0.55 + FVector(0.55, 0.62, -0.22);
	if (State == ESatHook::Flying) ReelSpin -= Dt * 40.f;

	for (int32 i = 0; i < 2; ++i)
	{
		const FQuat WantQ = Limb(ArmDir[i]);
		Arms[i]->SetRelativeRotation(FQuat::Slerp(Arms[i]->GetRelativeRotation().Quaternion(), WantQ, FMath::Min(1.f, Dt * (CastSwing > 0.f || bZip ? 30.f : 16.f))));
	}
	RodReel->SetRelativeRotation(Bend(YAx, ReelSpin));

	// ---- rod
	const FVector HandW = Arms[0]->GetComponentTransform().TransformPosition(FVector(0, 0, -36.2));
	const FQuat WantRod = FRotationMatrix::MakeFromXZ(RodWant, UpW + Ahead * -0.3).ToQuat();
	RodQ = RodQ.IsIdentity() ? WantRod : FQuat::Slerp(RodQ, WantRod, FMath::Min(1.f, Dt * (CastSwing > 0.f ? 34.f : 15.f))).GetNormalized();
	RodHand = HandW;
	Rod->SetVisibility(!bRodAway && !bFlat, true);
	Rod->SetWorldLocationAndRotation(HandW, RodQ);
	Rod->SetWorldScale3D(FVector(1.0));

	// ---- face
	Blink -= Dt;
	if (Blink < -0.12f) Blink = FMath::FRandRange(1.6f, 5.f);
	const int32 Want = bFlat || SquashSpring < 0.6f ? 2 : bHappy || (G->Frenzy() && !bAdrift) ? 1 : 0;
	if (Want != EyesShown) { EyesShown = Want; Eyes->SetStaticMesh(USatAssets::Mesh(Want == 2 ? TEXT("char_eyes_x") : Want == 1 ? TEXT("char_eyes_happy") : TEXT("char_eyes"))); }
	Eyes->SetRelativeScale3D(FVector(1.0, Strain > 0.3f ? 1.25 : 1.0, Blink < 0.f && Want == 0 ? 0.12 : Strain > 0.3f ? 1.35 : 1.0));

	// ---- the deckhand waddles after its angler
	if (P->Stats().Has(ESatFlag::Deckhand) && On == 0)
	{
		if (!Deckhand)
		{
			Deckhand = NewObject<UStaticMeshComponent>(this);
			Deckhand->SetupAttachment(Root);
			Deckhand->SetUsingAbsoluteLocation(true);
			Deckhand->SetUsingAbsoluteRotation(true);
			Deckhand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Deckhand->SetStaticMesh(USatAssets::Mesh(TEXT("deckhand")));
			Deckhand->RegisterComponent();
			DeckDir = Dir;
		}
		const FVector Spot = SatMath::Walk(Dir, ((Dir ^ Fwd) * -0.9 - Fwd * 0.45).GetSafeNormal(), 1.35 / G->Radius());
		const double Gap = SatMath::Angle(DeckDir, Spot) * G->Radius();
		if (Gap > 12.0) DeckDir = Spot;
		const double StepR = FMath::Min(Gap, FMath::Max(0.0, Gap - 0.25) * 4.0 * Dt);
		if (StepR > 1e-4) DeckDir = SatMath::Turn(DeckDir, Spot, StepR / G->Radius());
		const FVector Face = SatMath::Tangent(bBusy ? Target - DeckDir * G->Radius() * SatM : Gap > 0.5 ? Spot - DeckDir : Fwd, DeckDir);
		const FQuat DQ = SatMath::Frame(Face, DeckDir) * FQuat(FVector(1, 0, 0), FMath::Sin(Now * 12.0) * FMath::Clamp(Gap - 0.3, 0.0, 1.0) * 0.22) * FQuat(FVector(0, 1, 0), bPulling ? -0.18 + 0.05 * FMath::Sin(Now * 14.0) : 0.0);
		const FVector At = DeckDir * GroundAt(0, DeckDir) * SatM;
		Deckhand->SetWorldLocationAndRotation(At, DQ);
		DeckTip = At + DQ.RotateVector(FVector(69, -15, 65.5));
	}
	if (Deckhand) Deckhand->SetVisibility(P->Stats().Has(ESatFlag::Deckhand) && On == 0 && !bAdrift);
	if (bAdrift) return;

	// ---- jets
	if (Flags & SatFlag::Jet)
	{
		if (ASatFx* Fx = ASatFx::Get(this))
			for (int32 i = 0; i < 2; ++i)
			{
				const FVector N = Torso->GetComponentTransform().TransformPosition(FVector(-34.5, i ? 10.0 : -10.0, -6.2));
				Fx->Glow(N, 95.f, FLinearColor(1.f, 0.62f, 0.2f), 0.9f);
				Fx->Burst(ESatBit::Puff, N, -Dir, FLinearColor(1.f, 0.78f, 0.5f), 1, 520.f, 7.f, 0.30f, 0.25f, 0.8f);
			}
		if (USatAudio* Au = USatAudio::Get(this)) Au->Loop(FName(TEXT("jet"), P->Slot + 1), TEXT("jet_loop"), Foot, 0.5f, 1.f, IsMine());
	}
	if (ASatFx* Fx = ASatFx::Get(this); Fx && Height < 14.0 && On == 0)
		Fx->Shadow(Dir * GroundAt(0, Dir) * SatM, Dir, 46.f * FMath::Clamp(1.f - (float)Height / 16.f, 0.35f, 1.f) * (bFlat ? 1.8f : 1.f), 0.5f * (1.f - (float)Height / 16.f));
}

void ASatPawn::DrawLine(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatSky* Sky = ASatSky::Get(this);
	const ASatPlayerState* P = Player();
	ASatFx* Fx = ASatFx::Get(this);
	if (!G || !Sky || !P || !Fx || !Hook) return;
	if (G->Gone()) { Hook->SetVisibility(false); return; }
	const bool bMine = IsMine();
	const FVector Tip = RodTip();
	const FLinearColor Mine = FLinearColor::FromSRGBColor(P->Colour());
	const FLinearColor Pale = FMath::Lerp(FLinearColor(0.92f, 0.93f, 1.f), Mine, 0.25f);
	const ESatHook State = bMine ? (Fish == EFish::Flying ? ESatHook::Flying : Fish == EFish::Swing ? ESatHook::Swing : Fish == EFish::Zipping && Arc <= 0.0 ? ESatHook::Zip : ESatHook::None) : HasLine() ? ESatHook::Swing : Line.State == ESatHook::Swing ? ESatHook::None : Line.State;
	FVector End = Tip - Dir * 34.0 + FVector(FMath::Sin(G->Now() * 2.3), FMath::Cos(G->Now() * 1.9), 0) * 3.0;
	FVector Along = -Dir, SagTo = Dir;
	float Sag = 0.f, Glow = 0.75f, Width = 1.1f;
	FLinearColor C = Pale;
	bool bHook = !(Flags & (SatFlag::Flat | SatFlag::Carry)) && Rod->IsVisible();

	if (State == ESatHook::Flying)
	{
		if (bMine) { End = HookPos; Along = HookVel; }
		else
		{
			const FVector To = FVector(Line.At) - Tip;
			const double D = (G->Now() - LineSeen) * P->Stats()[ESatStat::CastSpeed] * G->Room() * SatM;
			Along = To.GetSafeNormal();
			End = Tip + Along * FMath::Min(D, To.Size());
		}
		Sag = (float)FVector::Dist(Tip, End) * 0.045f;
		Width = 2.0f; Glow = 1.f;
		Fx->Glow(End, 70.f, Pale, 0.55f);
	}
	else if (State == ESatHook::Swing)
	{
		const FVector Mid = Ball * SatM;
		const float Fast = (float)FMath::Clamp(BallVel.Size() / (60.0 * G->Room()), 0.0, 1.4);
		const bool bMad = G->Frenzy();
		Along = (Mid - Tip).GetSafeNormal();
		End = Things > 0 ? Mid - Along * BallRadius * SatM * 0.5 : Mid;
		const float Red = FMath::Clamp(Strain * 1.3f, 0.f, 1.f);
		C = FMath::Lerp(bMad ? FLinearColor(1.f, 0.80f, 0.28f) : Pale, FLinearColor(1.f, 0.14f, 0.07f), Red);
		Glow = 0.95f + Red * 1.8f + (bMad ? 0.9f : 0.f);
		Width = (2.4f + 0.09f * FMath::Min(Things, 24)) * (1.f - 0.45f * Strain) * (float)FMath::Sqrt(G->Room());
		// the line lags behind a fast swing
		SagTo = BallVel.GetSafeNormal(UE_SMALL_NUMBER, Dir);
		Sag = (float)FVector::Dist(Tip, End) * 0.11f * FMath::Min(Fast, 1.f);
		if (Red > 0.f) End += FMath::VRand() * 7.0 * Red;
		const FLinearColor Trail = bMad ? FLinearColor(1.f, 0.72f, 0.22f) : FMath::Lerp(Mine, FLinearColor::White, 0.35f);
		if (Fast > 0.22f) Fx->Tail(Mid, -SagTo, (float)(BallRadius * 130.0 + 900.0 * G->Room() * Fast), BallRadius * 105.f + 30.f, Trail, 0.42f * FMath::Min(1.f, Fast));
		Fx->Glow(Mid, BallRadius * 420.f + 110.f, Trail, bMad ? 0.5f : 0.16f + 0.2f * FMath::Min(1.f, Fast));
		if (Things > 0) bHook = false;
		if (bMine && Things > 0)
		{
			// where it comes down when it is let go
			const FVector D = DropDir();
			const float R = BallRadius * 1.05f + 0.6f;
			Fx->Marker(D, R, FMath::Lerp(FLinearColor(0.9f, 0.93f, 1.f), Mine, 0.35f), (float)G->Now() * 0.5f, FMath::Clamp(FMath::RoundToInt32(R * 5.f), 16, 44), 0.7f);
			Fx->Shadow(D * G->Ground(D) * SatM, D, R * 80.f, 0.35f);
		}
	}
	else if (State == ESatHook::Zip)
	{
		const uint8 M = bMine ? ZipMoon : (uint8)Line.Body;
		End = (M ? Centre(M) * SatM : FVector::ZeroVector) + (bMine ? ZipAt : FVector(Line.At));
		Along = (End - Tip).GetSafeNormal();
		Width = 2.2f;
		if (!bMine && !(Flags & SatFlag::Zip) && G->Now() - LineSeen > 0.5) { bHook = false; End = Tip; }
	}
	if (bHook || State != ESatHook::None) Fx->Rope(Tip, End, Sag, SagTo, Width, C, Glow, Sag > 1.f ? 14 : 1);
	Hook->SetVisibility(bHook);
	Hook->SetWorldLocationAndRotation(End, FRotationMatrix::MakeFromXZ(Along, FMath::Abs(Along | Dir) > 0.98 ? Fwd : Dir).ToQuat());
	Hook->SetWorldScale3D(FVector(State == ESatHook::None ? 0.42 : State == ESatHook::Zip ? 1.0 : 2.2 * FMath::Sqrt(G->Room() * P->Stats()[ESatStat::HookSize])));

	// ---- the other hook, and the boomerang
	auto Extra = [this](TObjectPtr<UStaticMeshComponent>& C2, const TCHAR* Mesh)
	{
		if (C2) return;
		C2 = NewObject<UStaticMeshComponent>(this);
		C2->SetupAttachment(Root);
		C2->SetUsingAbsoluteLocation(true);
		C2->SetUsingAbsoluteRotation(true);
		C2->SetUsingAbsoluteScale(true);
		C2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C2->SetStaticMesh(USatAssets::Mesh(Mesh));
		C2->RegisterComponent();
	};
	const bool bTwo = State == ESatHook::Swing && P->Stats().Has(ESatFlag::Bolas);
	if (bTwo)
	{
		Extra(Second, TEXT("hook"));
		const FVector Mid = Ball * SatM, At = BolasAt() * SatM, Out = (At - Mid).GetSafeNormal();
		Second->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Out, Dir).ToQuat(), At, FVector(3.0 * G->Room())));
		Fx->Rope(Mid + Out * BallRadius * 60.0, At, 0.f, Dir, 2.2f, FLinearColor(1.f, 0.85f, 0.5f), 1.2f, 1);
		Fx->Glow(At, 230.f * (float)G->Room(), FLinearColor(1.f, 0.8f, 0.4f), 0.4f);
	}
	if (Second) Second->SetVisibility(bTwo);
	if (bBoomOut)
	{
		Extra(Boomer, TEXT("boomerang"));
		const FVector Up = BoomAt.GetSafeNormal();
		Boomer->SetWorldTransform(FTransform(FQuat(Up, G->Now() * 26.0) * SatMath::Frame(SatMath::AnyTangent(Up), Up), BoomAt, FVector(2.6 * G->Room())));
	}
	if (Boomer) Boomer->SetVisibility(bBoomOut);
}
