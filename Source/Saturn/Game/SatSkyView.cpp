// How the sky looks and sounds on this machine.
#include "Components/StaticMeshComponent.h"
#include "Core/SatSwing.h"
#include "Engine/StaticMesh.h"
#include "Game/SatGameState.h"
#include "Game/SatLoot.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "GameFramework/PlayerController.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"
#include "View/SatShot.h"

namespace
{
	/** Comes down together with a haul, not by itself */
	bool InHaul(const FSatBody& B) { return B.State == ESatBodyState::Falling && !B.Is(SatBody::Knocked | SatBody::Meteor | SatBody::Debris | SatBody::Moon); }

	FLinearColor ClassColour(int32 C) { return FLinearColor::FromSRGBColor(FSatData::Class((ESatClass)FMath::Clamp(C, 0, SatNumClasses - 1)).Colour); }
}

void FSatBodies::PreReplicatedRemove(const TArrayView<int32>& Gone, int32)
{
	if (!Owner) return;
	for (int32 i : Gone)
	{
		FSatBody& B = Items[i];
		// the server's clock ran ahead of ours: the bang still has to happen
		if (B.State == ESatBodyState::Falling && !B.bBoomed) Owner->BoomHere(B);
		if (B.Mesh) { Owner->GiveMesh(B.Mesh); B.Mesh = nullptr; }
	}
}

UStaticMeshComponent* ASatSky::TakeMesh(const FString& Name)
{
	UStaticMesh* M = USatAssets::Mesh(Name);
	UStaticMeshComponent* C = nullptr;
	if (Spare.Num()) C = Spare.Pop();
	else
	{
		C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->RegisterComponent();
	}
	C->SetStaticMesh(M);
	C->SetVisibility(true);
	C->SetCastShadow(true);
	return C;
}

void ASatSky::GiveMesh(UStaticMeshComponent* M)
{
	if (!M) return;
	M->SetVisibility(false);
	Spare.Add(M);
}

// ---------------------------------------------------------------- hauls

void ASatSky::HangHauls(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	const double Now = G->Now();
	TArray<FSatBody*, TInlineAllocator<64>> Mine;
	for (int32 s = 0; s < SatMaxPlayers; ++s)
	{
		ASatPawn* P = G->PawnInSlot(s);
		if (!P) continue;
		Held(s, Mine);
		double Cubes = 0.0;
		bool bMetal = false;
		const FQuat Turn = P->BallTurn;
		const double Puff = 1.0 + 0.10 * P->BallKick;
		for (int32 i = 0; i < Mine.Num(); ++i)
		{
			FSatBody& B = *Mine[i];
			const FVector At = (P->Ball + Turn.RotateVector(Seat(i, Cubes, B.Radius)) * Puff) * SatM;
			Cubes += FMath::Cube((double)B.Radius);
			bMetal |= KindOf(B) == ESatKind::Magnetic;
			if (B.StuckAt < 0.0)
			{
				B.StuckAt = Now;
				B.StuckFrom = B.View.IsZero() ? At : B.View;
				P->BallKick = FMath::Min(1.f, P->BallKick + 0.5f);
				if (!P->IsMine() && Audio) Audio->Play(TEXT("pluck"), At, 0.35f, 0.9f + 0.06f * FMath::Min(i, 16));
			}
			// it jumps the last bit
			const float K = FMath::Clamp((float)(Now - B.StuckAt) / 0.13f, 0.f, 1.f);
			B.View = K < 1.f ? FMath::Lerp(B.StuckFrom, At, (double)(K * K * (3.f - 2.f * K))) : At;
			B.Nudge = FVector::ZeroVector;
		}
		const ASatPlayerState* St = P->Player();
		const double Bare = 0.62 * G->Room() * FMath::Sqrt(St ? St->Stats()[ESatStat::HookSize] : 1.0);
		P->Things = Mine.Num();
		P->bMagnetic = bMetal;
		P->BallRadius = SatMath::Ease(P->BallRadius, (float)FMath::Max(Bare, SatSwing::Radius(Cubes)), 16.f, Dt);
		TurnStep[s] = Turn * TurnWas[s].Inverse();
		TurnWas[s] = Turn;
	}
}

void ASatSky::DrawFalling(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	if (!Fx) return;
	const double Now = G->Now();
	for (int32 s = 0; s < SatMaxPlayers; ++s)
	{
		FVector Sum = FVector::ZeroVector, Mid = FVector::ZeroVector;
		double Cubes = 0.0;
		float U = 0.f;
		int32 N = 0;
		for (const FSatBody& B : Bodies.Items)
		{
			if (B.Holder != s + 1 || !InHaul(B)) continue;
			Sum += FVector(B.Land);
			Mid += B.View;
			Cubes += FMath::Cube((double)B.Radius);
			U = FMath::Clamp((float)((Now - B.T0) / FMath::Max(B.Dur, 0.05f)), 0.f, 1.f);
			++N;
		}
		if (!N) continue;
		Mid /= N;
		const FVector D = Sum.GetSafeNormal();
		const float R = (float)SatSwing::Radius(Cubes) * 1.05f + 0.6f;
		const FLinearColor Mark = FMath::Lerp(FLinearColor(1.f, 0.78f, 0.25f), FLinearColor(1.f, 0.2f, 0.1f), U);
		Fx->Marker(D, R, Mark, (float)Now * 1.2f, FMath::Clamp(FMath::RoundToInt32(R * 6.f), 16, 48), 1.7f);
		Fx->Shadow(D * G->Ground(D) * SatM, D, R * 100.f * (0.6f + 0.5f * U), 0.3f + 0.4f * U);
		const FVector Up = Mid.GetSafeNormal();
		Fx->Tail(Mid, Up, R * 420.f * (0.3f + 0.7f * U), R * 100.f, FLinearColor(1.f, 0.62f, 0.25f), 0.15f + 0.35f * U);
	}
}

// ---------------------------------------------------------------- one thing

void ASatSky::DrawBody(FSatBody& B, float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	Refresh(B);
	const double Now = G->Now();
	const bool bAnchor = B.Is(SatBody::Anchor), bFree = B.State == ESatBodyState::Free;
	// the host never confirmed that it is on our line
	if (bFree && B.PredAt > 0.0 && Now - B.PredAt >= 0.7) { B.PredAt = B.StuckAt = -10.0; B.Holder = 0; B.Hp = B.SeenHp = 1.f; }
	const bool bHangs = B.State == ESatBodyState::Held || (bFree && B.PredAt > 0.0);
	const bool bFresh = B.Mesh == nullptr;
	if (bFresh)
	{
		B.Mesh = TakeMesh(bAnchor ? FString(TEXT("prop_bollard")) : FString(TEXT("sky_")) + FSatData::Species(B.Species).Id);
		B.Mesh->SetCustomPrimitiveDataFloat(4, B.Variant == (uint8)ESatVariant::Golden ? 1.f : B.Variant == (uint8)ESatVariant::Cosmic ? 2.f : 0.f);
		B.Mesh->SetCustomPrimitiveDataFloat(5, 0.f);
		B.Shown = !bFree || bAnchor || ViewAge < 1.f || B.Is(SatBody::FromP0) ? 1.f : 0.f;
		B.SeenHp = B.Hp;
	}
	const bool bLeaving = bFree && !bAnchor && Now > B.Until - 2.0;
	B.Shown = FMath::Clamp(B.Shown + Dt * (bLeaving ? -0.6f : 1.25f), 0.f, 1.f);
	const float Grown = SatMath::Smooth(0.f, 1.f, B.Shown);

	const FVector Was = B.View;
	if (!bHangs)
	{
		B.Nudge *= FMath::Exp(-7.f * Dt);
		FVector P = Where(B, Now) * SatM;
		// newcomers swoop in from further out
		if (Grown < 1.f && !bLeaving) P += P.GetSafeNormal() * (1.0 - Grown) * 2200.0 * G->Room();
		if (B.State == ESatBodyState::Falling && !HasAuthority() && !Was.IsZero() && Now - B.T0 < 0.3) P = FMath::Lerp(Was, P, 1.0 - FMath::Exp(-20.0 * Dt));
		B.View = P + B.Nudge;
	}
	const FVector P = B.View;

	// somebody else hit it
	if (B.Hp < B.SeenHp - 0.004f)
	{
		const float Hurt = B.SeenHp - B.Hp;
		B.SeenHp = B.Hp;
		B.Glint = 1.f;
		if (Fx) Fx->Burst(ESatBit::Shard, P, P.GetSafeNormal(), ColourOf(B), Hurt > 0.5f ? 5 : 3, 700.f, 8.f + B.Radius * 5.f, 0.5f, 1.3f, 0.25f);
		if (Audio) Audio->Play(bAnchor ? TEXT("knock_metal") : TEXT("knock_rock"), P, 0.35f, FMath::FRandRange(0.9f, 1.15f));
	}
	else if (B.Hp > B.SeenHp && Now - B.HitAt > 0.6) B.SeenHp = B.Hp;
	B.Glint = FMath::Max(0.f, B.Glint - Dt * 7.5f);
	B.Mesh->SetCustomPrimitiveDataFloat(5, B.Glint);

	const FVector Up = P.GetSafeNormal();
	const FVector V = Dt > 0.f && !bFresh ? (P - Was) / Dt : FVector::ZeroVector;
	const uint32 Sd = B.Seed;
	const FQuat Cur = B.Mesh->GetComponentQuat();
	FQuat Q;
	const FSatSpeciesDef& Def = FSatData::Species(B.Species);
	const bool bAlive = !bAnchor && Def.Class == ESatClass::Life;
	if (bAnchor)
	{
		const FVector Out = (P - WhopperAt(Now) * SatM).GetSafeNormal();
		Q = SatMath::Frame(SatMath::AnyTangent(Out), Out);
	}
	else if (bHangs && !bFresh) Q = TurnStep[FMath::Clamp<int32>(B.Holder - 1, 0, 3)] * Cur;
	else if (bAlive || FCString::Strcmp(Def.Id, TEXT("roadster")) == 0 || FCString::Strcmp(Def.Id, TEXT("duck")) == 0)
	{
		// things with a front look where they are going
		const FVector Way = SatMath::Tangent(V.SizeSquared() > 1.0 ? V : SatMath::AnyTangent(Up), Up);
		const double W = FMath::Sin(Now * 1.3 + Sd % 7);
		const FQuat Want = SatMath::Frame(Way, Up) * FQuat(FVector(1, 0, 0), 0.16 * W) * FQuat(FVector(0, 1, 0), 0.13 * FMath::Sin(Now * 0.9 + 1.0));
		Q = bFresh ? Want : FQuat::Slerp(Cur, Want, FMath::Min(1.f, Dt * 3.f));
		if (B.State == ESatBodyState::Falling) Q = FQuat(SatMath::RandDir(Sd, 6), Dt * 5.0) * Cur;
	}
	else
	{
		const double Rate = SatMath::Rand(Sd, 13, 0.18f, 0.55f) * (B.State == ESatBodyState::Falling ? 10.0 : B.Is(SatBody::Comet) ? 5.0 : 1.0 + 9.0 * B.Glint);
		Q = FQuat(SatMath::RandDir(Sd, 6), Rate * Dt) * (bFresh ? FQuat(SatMath::RandDir(Sd, 7), SatMath::Rand(Sd, 14) * 6.28) : Cur);
	}
	Q.Normalize();
	const float Pulse = (bAnchor ? 1.5f + 0.07f * FMath::Sin((float)Now * 5.f + B.Species) : 1.f) * (1.f + 0.13f * B.Glint);
	B.Mesh->SetWorldTransform(FTransform(Q, P, FVector(B.Radius * Pulse * FMath::Max(0.02f, Grown))));

	if (!Fx) return;
	const FLinearColor C = ColourOf(B);
	const float Rad = B.Radius * 100.f;
	if (B.Variant && FMath::FRand() < Dt * 12.f) Fx->Burst(ESatBit::Star, P + FMath::VRand() * Rad, Up, C, 1, 60.f, 9.f + Rad * 0.03f, 0.9f, 2.f, 2.2f);
	if (B.Variant) Fx->Glow(P, Rad * 5.2f, C, 0.30f + 0.06f * FMath::Sin((float)Now * 3.f));
	if (bHangs) return;
	if (B.Is(SatBody::Marked) && bFree) Fx->RingFacing(P, Rad * 1.55f + 30.f * FMath::Sin((float)Now * 5.f), FLinearColor(1.f, 0.85f, 0.4f), 0.75f);
	if (bAnchor)
	{
		Fx->Glow(P, Rad * 6.f, C, 0.42f + 0.2f * FMath::Sin((float)Now * 5.f + B.Species));
		Fx->RingFacing(P, Rad * (1.9f + 0.3f * FMath::Sin((float)Now * 4.f)), C, 0.8f);
	}
	if (KindOf(B) == ESatKind::Bomb && bFree && !bAnchor)
	{
		// anybody can see that this one goes off
		const float Beat = FMath::Pow(0.5f + 0.5f * FMath::Sin((float)Now * 7.f + (B.Flock % 17)), 3.f);
		Fx->Glow(P, Rad * (3.4f + 1.6f * Beat), FLinearColor(1.f, 0.16f, 0.07f), 0.35f + 0.55f * Beat);
		Fx->RingFacing(P, Rad * 1.45f, FLinearColor(1.f, 0.3f, 0.12f), 0.35f + 0.4f * Beat);
	}
	if (B.Is(SatBody::Giant) && bFree) Fx->Glow(P, Rad * 4.4f, C, 0.16f);
	const bool bBurns = B.Is(SatBody::Meteor | SatBody::Debris);
	if ((bBurns || B.Is(SatBody::Comet) || B.State == ESatBodyState::Falling) && !InHaul(B) && V.SizeSquared() > 100.0)
	{
		const FLinearColor TailC = bBurns ? FLinearColor(1.f, 0.55f, 0.18f) : B.Is(SatBody::Comet) ? (B.Variant ? FLinearColor(1.f, 0.76f, 0.25f) : FLinearColor(0.55f, 0.85f, 1.f)) : C;
		Fx->Tail(P, -V.GetSafeNormal(), Rad * (B.Is(SatBody::Comet) ? 9.f : 5.f) + 250.f, Rad * 1.05f, TailC, B.Is(SatBody::Comet) ? 0.7f : 0.45f);
		if (bBurns || B.Is(SatBody::Comet)) Fx->Glow(P, Rad * 5.f, TailC, 0.5f);
	}

	if (B.State != ESatBodyState::Falling) return;
	if (InHaul(B)) { if (Now >= B.T0 + B.Dur + 0.02) B.Mesh->SetVisibility(false); return; }
	// where it is going to land
	const FVector L = FVector(B.Land).GetSafeNormal();
	const float U = FMath::Clamp((float)((Now - B.T0) / FMath::Max(B.Dur, 0.05f)), 0.f, 1.f);
	const float R = B.Radius * 0.95f + 0.55f;
	const bool bSmall = B.Is(SatBody::Knocked) && !B.Is(SatBody::Giant);
	const FLinearColor Mark = FMath::Lerp(FLinearColor(1.f, 0.72f, 0.2f), FLinearColor(1.f, 0.16f, 0.08f), U);
	Fx->Shadow(L * G->Ground(L) * SatM, L, R * 100.f * (0.55f + 0.6f * U), 0.25f + 0.45f * U);
	if (!bSmall)
	{
		Fx->Marker(L, R, Mark, (float)Now * 0.8f, FMath::Clamp(FMath::RoundToInt32(R * 7.f), 14, 48), 1.6f);
		Fx->Marker(L, FMath::Lerp(R * 2.4f, R * 0.35f, U), Mark, -(float)Now * 0.8f, FMath::Clamp(FMath::RoundToInt32(R * 4.f), 12, 40), 1.2f);
		if (!B.bWhistled && Audio)
		{
			B.bWhistled = true;
			const float Fit = 2.05f / FMath::Max(0.6f, B.Dur);
			if (!B.Is(SatBody::Debris) || (B.Id % 3) == 0) Audio->Play(TEXT("fall_whistle"), L * G->Ground(L) * SatM, B.Is(SatBody::Meteor) ? 0.35f : 0.6f, FMath::Clamp(Fit * (1.18f - B.Radius * 0.03f), 0.6f, 1.7f));
		}
	}
	if (Now >= B.T0 + B.Dur && !B.bBoomed) BoomHere(B);
	if (B.bBoomed) B.Mesh->SetVisibility(false);
}

// ---------------------------------------------------------------- landings

void ASatSky::BoomHere(FSatBody& B)
{
	if (B.bBoomed) return;
	B.bBoomed = true;
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	if (!G || InHaul(B)) return;                            // a haul lands as one: SlamHere
	const FVector L = FVector(B.Land).GetSafeNormal();
	const FVector At = L * G->Ground(L) * SatM;
	const FSatPalette& Pal = FSatData::Sector(G->Run.Sector).Palette;
	const float R = B.Radius;
	const bool bSmall = B.Is(SatBody::Knocked) && !B.Is(SatBody::Giant);
	if (Fx)
	{
		if (bSmall)
		{
			Fx->Burst(ESatBit::Puff, At, L, FLinearColor::FromSRGBColor(Pal.Mid), 5, 320.f, 26.f + R * 12.f, 0.6f, 1.1f);
			Fx->Burst(ESatBit::Shard, At, L, ColourOf(B), 6, 760.f, 11.f + R * 6.f, 0.7f, 0.9f, 0.2f);
			Fx->Shock(At + L * 25.0, L, R * 50.f, R * 260.f + 160.f, 0.35f, FMath::Lerp(ColourOf(B), FLinearColor::White, 0.4f), 0.5f);
		}
		else Fx->Boom(At, L, R, ColourOf(B), FLinearColor::FromSRGBColor(Pal.Mid));
	}
	if (Audio)
	{
		const TCHAR* Bang = R < 1.9f || bSmall ? TEXT("impact_s") : R < 3.6f ? TEXT("impact_m") : R < 8.f ? TEXT("impact_l") : TEXT("impact_xl");
		Audio->Play(Bang, At, B.Is(SatBody::Debris) ? 0.55f : bSmall ? 0.5f : 1.f, FMath::FRandRange(0.93f, 1.08f) * (bSmall ? 1.15f : 1.f));
	}
	if (ASatMachines* Yard = ASatMachines::Get(this)) Yard->Wobble(L, R * 2.f + (bSmall ? 3.f : 9.f), FMath::Clamp(R / 4.f, 0.2f, 1.4f) * (bSmall ? 0.5f : 1.f));
	if (bSmall) return;

	// was anybody standing there?
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ASatPawn* Me = PC ? Cast<ASatPawn>(PC->GetPawn()) : nullptr;
	if (Me && Me->On == 0 && !Me->IsFlat())
	{
		const double D = SatMath::Angle(Me->Dir, L) * G->Radius();
		if (D < R * 0.85 + 0.3 && Me->Height < 1.6 + R * 0.4) Me->Flatten();
		else if (D < R * 1.5 + 3.0 && Me->Height < 3.0)
		{
			const FVector Away = -SatMath::Tangent(L, Me->Dir);
			const double K = 1.0 - D / (R * 1.5 + 3.4);
			Me->Launch(Away * (3.0 + 6.0 * K) + Me->Dir * (3.5 + 4.5 * K));
		}
	}
}

void ASatSky::Numbers(const FVector& AtCm, const FVector& Up, const FSatPurse& Loot, float Size, int32 Most)
{
	ASatFx* Fx = ASatFx::Get(this);
	if (!Fx) return;
	int32 Row = 0;
	for (int32 r = SatNumRes - 1; r >= 0; --r)
	{
		int32 Better = 0;
		for (const double V : Loot.V) Better += V > Loot.V[r];
		if (Loot.V[r] > 0.0 && Better < Most) Fx->Pop(AtCm, Up, TEXT("+") + SatFormat::Number(Loot.V[r]), FLinearColor::FromSRGBColor(FSatData::Res((ESatRes)r).Colour), Size, r, 1.1f + 0.25f * Size, Row++);
	}
}

void ASatSky::SlamHere(const FSatCatch& C)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	if (!G || G->Gone()) return;
	const FVector L = FVector(C.Dir).GetSafeNormal();
	const FVector At = L * G->Ground(L) * SatM;
	const FSatPalette& Pal = FSatData::Sector(G->Run.Sector).Palette;
	const int32 Rank = C.Grade == (uint8)ESatGrade::Mad ? 3 : C.Grade == (uint8)ESatGrade::Over ? 2 : C.Grade == (uint8)ESatGrade::Full ? 1 : 0;
	const bool bTorn = C.Grade == (uint8)ESatGrade::Torn;
	int32 Most = 0;
	for (int32 i = 1; i < SatNumClasses; ++i) if (C.Kinds[i] > C.Kinds[Most]) Most = i;
	const FLinearColor Col = ClassColour(Most);
	const float R = C.Radius * (1.f + 0.13f * Rank + 0.25f * C.Whip);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ASatPawn* Me = PC ? Cast<ASatPawn>(PC->GetPawn()) : nullptr;
	const bool bMine = Me && Me->Slot() == C.Slot;
	if (Fx)
	{
		Fx->Boom(At, L, R, Col, FLinearColor::FromSRGBColor(Pal.Mid));
		static const FLinearColor Ranks[4] = { FLinearColor(1.f, 1.f, 1.f), FLinearColor(1.f, 0.85f, 0.35f), FLinearColor(1.f, 0.55f, 0.18f), FLinearColor(1.f, 0.3f, 0.5f) };
		for (int32 i = 0; i < Rank; ++i) Fx->Shock(At, L, R * 60.f, R * (460.f + 260.f * i) + 700.f + 500.f * i, 0.75f + 0.22f * i, Ranks[FMath::Min(i + 1, 3)], 1.6f);
		if (Rank) Fx->Burst(ESatBit::Star, At + L * R * 60.0, L, Ranks[Rank], 14 + 16 * Rank, 1300.f + 300.f * Rank, 20.f + 5.f * Rank, 1.0f, 0.9f, 1.9f);
		// splashes of whatever was in it
		for (int32 i = 0; i < SatNumClasses; ++i) if (C.Kinds[i]) Fx->Burst(ESatBit::Shard, At + L * 60.0, L, ClassColour(i), FMath::Min(4 + 2 * C.Kinds[i], 22), 1200.f + 160.f * R, 15.f + R * 5.f, 1.2f, 0.75f, 0.3f);
		if (C.Flags & FSatCatch::Bowl) Fx->Burst(ESatBit::Box, At + L * 200.0, L, FLinearColor(1.f, 0.7f, 0.3f), 18, 1500.f, 18.f, 1.1f, 0.6f, 0.6f);
		Fx->Shake((bMine ? 0.16f : 0.05f) + 0.07f * Rank + 0.14f * C.Whip);
		// what a friend brings down is shown in short: with four players there is a crash every second
		const float Size = FMath::Clamp(1.15f + 0.09f * C.Things * 0.5f + 0.15f * Rank, 1.15f, 2.3f);
		if (!bTorn || C.Things) Numbers(At + L * (180.0 + R * 70.0), L, C.Loot, bMine ? Size : 0.55f * Size, bMine ? SatNumRes : 2);
	}
	if (Audio)
	{
		const TCHAR* Bang = R < 1.9f ? TEXT("impact_s") : R < 3.4f ? TEXT("impact_m") : R < 6.5f ? TEXT("impact_l") : TEXT("impact_xl");
		Audio->Play(Bang, At, 1.f, FMath::FRandRange(0.95f, 1.04f));
		if (C.Whip > 0.25f) Audio->Play(TEXT("slam_whip"), At, 0.5f + 0.5f * C.Whip, 1.f);
		if (C.Flags & FSatCatch::Bowl) Audio->Play(TEXT("crunch"), At, 0.9f);
		if (Rank && bMine) Audio->Ui(Rank == 3 ? TEXT("slam_mad") : Rank == 2 ? TEXT("slam_over") : TEXT("slam_full"), 0.75f);
		const FString Id = FSatData::Species(C.Species).Id;
		if (Id == TEXT("duck") || Id == TEXT("teapot") || Id == TEXT("jelly") || Id == TEXT("whale")) Audio->Play(*Id, At, 0.9f);
	}
	if (ASatMachines* Yard = ASatMachines::Get(this)) Yard->Wobble(L, R * 2.5f + 11.f, FMath::Clamp(R / 3.f, 0.4f, 1.7f));
	if (ASatLoot* Loot = ASatLoot::Get(this)) Loot->Fountain(L, R, C.Loot, FMath::Clamp(6 + 3 * C.Things + 8 * Rank, 6, 90), C.Slot, C.Variant, C.Kinds[(int32)ESatClass::Weird] > 0);

	// friends should look up now and then. Nobody is ever hit by their own haul.
	if (Me && !bMine && Me->On == 0 && !Me->IsFlat())
	{
		const double D = SatMath::Angle(Me->Dir, L) * G->Radius();
		if (D < C.Radius * 0.85 + 0.3 && Me->Height < 1.6 + C.Radius * 0.4) Me->Flatten();
		else if (D < C.Radius * 1.5 + 3.0 && Me->Height < 3.0)
		{
			const FVector Away = -SatMath::Tangent(L, Me->Dir);
			const double K = 1.0 - D / (C.Radius * 1.5 + 3.4);
			Me->Launch(Away * (3.0 + 6.0 * K) + Me->Dir * (3.5 + 4.5 * K));
		}
	}
}

// ---------------------------------------------------------------- the big ones

void ASatSky::DrawMoons(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	while (MoonMeshes.Num() < 8) MoonMeshes.Add(nullptr);
	for (int32 s = 0; s < 8; ++s)
	{
		const FSatMoon* M = MoonIn(s);
		const int32 Key = M ? M->Species * 4 + M->Variant : -1;
		if (Key != MoonsShown[s])
		{
			MoonsShown[s] = Key;
			if (MoonMeshes[s]) { GiveMesh(MoonMeshes[s]); MoonMeshes[s] = nullptr; }
			if (M)
			{
				MoonMeshes[s] = TakeMesh(FString(TEXT("sky_")) + FSatData::Species(M->Species).Id);
				MoonMeshes[s]->SetCustomPrimitiveDataFloat(4, M->Variant == 1 ? 1.f : M->Variant == 2 ? 2.f : 0.f);
				MoonMeshes[s]->SetCustomPrimitiveDataFloat(5, 0.f);
			}
		}
		if (!M || !MoonMeshes[s]) continue;
		const FVector P = MoonAt(s, G->Now()) * SatM;
		const FVector Up = P.GetSafeNormal();
		// always the same side towards the planet, or whoever stands on it would slide about
		const FQuat Q = SatMath::Frame(SatMath::Tangent(FSatOrbit::Moon(s, (uint32)G->WorldSeed).Axis ^ Up, Up), Up);
		MoonMeshes[s]->SetWorldTransform(FTransform(Q, P, FVector(MoonRadius(s))));
		if (Fx)
		{
			// a rope with little lights, down to the mooring post by the lighthouse
			const FLinearColor C = FLinearColor::FromSRGBColor(FSatData::Class(FSatData::Species(M->Species).Class).Colour);
			Fx->RingFacing(P, MoonRadius(s) * 135.f, C, 0.20f);
			const FVector Home = FVector(0, 0, 1);
			if ((Up | Home) > 0.35)
			{
				const FVector Post = SatMath::Walk(Home, FVector(1, 0, 0).RotateAngleAxis(262.0, Home), 6.2 / G->Radius());
				const FVector A = Post * (G->Ground(Post) + 0.6) * SatM;
				Fx->Rope(A, P - Up * MoonRadius(s) * 80.0, (float)FVector::Dist(A, P) * 0.05f, Up, 2.2f, FMath::Lerp(C, FLinearColor::White, 0.4f), 0.45f * FMath::Clamp(((float)(Up | Home) - 0.35f) * 5.f, 0.f, 1.f), 12);
			}
		}
	}
}

void ASatSky::DrawWhopper(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	const bool bOn = Whopper.Phase != ESatWhop::None;
	if (!WhopperMesh)
	{
		if (!bOn) return;
		auto Make = [this]()
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->RegisterComponent();
			return C;
		};
		WhopperMesh = Make();
		RingMesh = Make();
	}
	WhopperMesh->SetVisibility(bOn);
	RingMesh->SetVisibility(bOn && G->Run.Sector == 4);
	if (!bOn) return;
	if (WhopperShown != G->Run.Sector)
	{
		WhopperShown = G->Run.Sector;
		WhopperMesh->SetStaticMesh(USatAssets::Mesh(FString(TEXT("whopper_")) + FSatData::Sector(G->Run.Sector).WhopperId));
		if (G->Run.Sector == 4) RingMesh->SetStaticMesh(USatAssets::Mesh(TEXT("whopper_saturn_ring")));
	}
	const double Now = G->Now();
	const FVector P = WhopperAt(Now) * SatM;
	const FVector Down = -FVector(Whopper.Dir).GetSafeNormal();
	const FVector Side = SatMath::AnyTangent(Down);
	// Saturn leans: enough to see that it has rings, not so much that they come down between the players and the posts
	const FQuat Base = G->Run.Sector == 4 ? SatMath::Frame(Down, (Side * 0.57 - Down * 0.82).GetSafeNormal()) : SatMath::Frame(Down, Side);
	const FQuat Q = Base * FQuat(FVector(0, 0, 1), G->Run.Sector == 4 ? Now * 0.05 : 0.22 * FMath::Sin(Now * 0.13));
	const float R = WhopperRadius();
	WhopperMesh->SetWorldTransform(FTransform(Q, P, FVector(R)));
	RingMesh->SetWorldTransform(FTransform(Q, P, FVector(R)));
	if (!Fx) return;
	const FLinearColor Air = FLinearColor::FromSRGBColor(FSatData::Sector(G->Run.Sector).Palette.Accent);
	Fx->Glow(P + Down * -R * 60.0, R * 520.f, Air, 0.20f);
	// a trail of soft light: narrower, dimmer and a little unsteady towards its end
	auto Trail = [&](double Start, double Length, float Wide, const FLinearColor& Hot, const FLinearColor& Cold, float Alpha)
	{
		constexpr int32 Num = 18;
		for (int32 i = 0; i < Num; ++i)
		{
			const float V = (float)i / Num;
			const FVector At = P - Down * R * (Start + Length * V) + Side * R * 9.0 * V * FMath::Sin(Now * 7.0 - i * 0.9);
			Fx->Glow(At, R * Wide * (1.f - 0.72f * V) * (0.93f + 0.07f * FMath::Sin((float)Now * 23.f + i * 2.1f)), FMath::Lerp(Hot, Cold, FMath::Min(1.f, V * 1.5f)), Alpha * FMath::Pow(1.f - V, 1.3f));
		}
	};
	if (G->Run.Sector == 0) Trail(70.0, 620.0, 170.f, FLinearColor(0.75f, 0.95f, 1.f), FLinearColor(0.25f, 0.55f, 1.f), 0.20f);
	if (Whopper.Phase == ESatWhop::Falling)
	{
		const float U = FMath::Clamp((float)((Now - Whopper.T0) / SatNova::Fall), 0.f, 1.f);
		Fx->Shake(Dt * (0.6f + 2.4f * U));
		// it glows on the side that meets the air, and drags fire behind
		const FLinearColor Fire = FMath::Lerp(FLinearColor(1.f, 0.42f, 0.12f), FLinearColor(1.f, 0.80f, 0.45f), U);
		const float Heat = SatMath::Smooth(0.12f, 0.80f, U) * FMath::Clamp(1.f - (float)(Now - Whopper.T0 - SatNova::Fall) * 1.6f, 0.f, 1.f);
		Fx->Glow(P + Down * R * 96.0, R * 270.f, Fire, 0.50f * Heat);
		Trail(40.0, 160.0 + 760.0 * U, 330.f, Fire, FLinearColor(1.f, 0.20f, 0.05f), 0.42f * Heat);
		Fx->Glow(-Down * G->Radius() * SatM, R * 420.f * Heat, Fire, 0.45f * Heat * Heat);
		if (FMath::FRand() < Dt * 30.f)
			if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
				if (const ASatPawn* Me = Cast<ASatPawn>(PC->GetPawn())) Fx->Burst(ESatBit::Shard, Me->FeetCm() + FMath::VRand() * 1500.0, Me->Dir, FLinearColor(0.7f, 0.6f, 0.5f), 2, 700.f * U + 200.f, 14.f, 1.2f, 0.3f);
	}
	if (Whopper.Phase == ESatWhop::Heave)
		for (int32 s = 0; s < SatMaxPlayers; ++s)
			if (const ASatPawn* Pn = G->PawnInSlot(s))
			{
				const FVector To = P + Down * R * 88.0 + Side.RotateAngleAxis(s * 90.0, Down) * R * 35.0;
				Fx->Rope(Pn->RodTip(), To, 60.f * (1.f - Whopper.Heave), Pn->Dir, 4.f, FMath::Lerp(FLinearColor(0.9f, 0.9f, 1.f), FLinearColor(1.f, 0.6f, 0.2f), Whopper.Heave), 1.2f, 16);
			}
}

void ASatSky::DrawBolts(float Dt)
{
	ASatFx* Fx = ASatFx::Get(this);
	for (int32 i = Bolts.Num() - 1; i >= 0; --i)
	{
		FBolt& B = Bolts[i];
		B.Age += Dt;
		const float Life = B.Kind == 0 ? 0.34f : 0.16f;
		if (B.Age > Life || !Fx) { Bolts.RemoveAtSwap(i); continue; }
		const float K = 1.f - B.Age / Life;
		for (int32 j = 1; j < B.At.Num(); ++j)
		{
			const FVector A = B.At[j - 1], E = B.At[j];
			const double Len = FVector::Dist(A, E);
			if (B.Kind == 1)
			{
				const FVector Head = FMath::Lerp(A, E, (double)FMath::Min(1.f, (1.f - K) * 1.6f)), Back = FMath::Lerp(A, E, (double)FMath::Max(0.f, (1.f - K) * 1.6f - 0.35f));
				Fx->Segment(Back, Head, 9.f, FLinearColor(0.6f, 1.f, 0.9f), 2.f);
				continue;
			}
			FVector Last = A;
			for (int32 p = 1; p <= 6; ++p)
			{
				const FVector P = FMath::Lerp(A, E, p / 6.0) + (p < 6 ? FMath::VRand() * Len * 0.07 : FVector::ZeroVector);
				Fx->Segment(Last, P, 13.f * K + 3.f, FLinearColor(0.72f, 0.86f, 1.f), 3.f * K);
				Last = P;
			}
			Fx->Glow(E, 700.f * K, FLinearColor(0.6f, 0.8f, 1.f), 0.7f * K);
		}
	}
}

void ASatSky::ViewTick(float Dt)
{
	if (const ASatGameState* G = ASatGameState::Get(this); !G || G->Gone()) return;
	ViewAge += Dt;
	HangHauls(Dt);
	for (FSatBody& B : Bodies.Items) DrawBody(B, Dt);
	DrawFalling(Dt);
	DrawMoons(Dt);
	DrawWhopper(Dt);
	DrawBolts(Dt);
	if (SprinkleLeft > 0.f && (SprinkleLeft -= Dt) <= 0.f)
	{
		Numbers(SprinkleAt, SprinkleAt.GetSafeNormal(), Sprinkle, 1.0f);
		Sprinkle = FSatPurse();
	}
}

void ASatSky::OnRep_Whopper(const FSatWhopper& Old)
{
	(void)Old;
}

void ASatSky::MulticastCatch_Implementation(const FSatCatch& C)
{
	if (!(C.Flags & (FSatCatch::Moon | FSatCatch::Meteor))) SlamHere(C);
	OnCatch.Broadcast(C);
}

void ASatSky::MulticastDrop_Implementation(uint8 Slot, uint8 Class, FVector_NetQuantizeNormal Dir, float Size, FSatPurse Loot)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || G->Gone()) return;
	const FVector L = FVector(Dir).GetSafeNormal();
	if (ASatLoot* Chunks = ASatLoot::Get(this)) Chunks->Fountain(L, Size, Loot, FMath::Clamp(FMath::RoundToInt32(2.f + Size * 1.4f), 2, 26), Slot < SatMaxPlayers ? Slot : -1, 0, Class == (uint8)ESatClass::Weird);
	// a rain of small things makes one number
	Sprinkle.Add(Loot);
	SprinkleAt = L * (G->Ground(L) + 1.6 + Size * 0.6) * SatM;
	if (SprinkleLeft <= 0.f) SprinkleLeft = 0.30f;
}

void ASatSky::MulticastBolt_Implementation(const TArray<FVector_NetQuantize>& Points, uint8 Kind)
{
	const ASatGameState* G = ASatGameState::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	if (!G || G->Gone() || Points.Num() == 0) return;
	if (Kind == 2) { if (ASatLoot* L = ASatLoot::Get(this)) L->Fetch(Points[0]); return; }
	FBolt B;
	B.Kind = Kind;
	for (const FVector_NetQuantize& P : Points) B.At.Add(P);
	if (Kind == 1 && B.At.Num() == 2)
	{
		if (ASatMachines* Yard = ASatMachines::Get(this))
		{
			int32 Id = 0;
			double Best = 1e18;
			for (const FSatPlaced& M : G->Run.Placed)
				if (M.Machine() == ESatMachine::Autocaster) if (const double D = (FVector(M.Dir) * G->Radius() * SatM - B.At[0]).SizeSquared(); D < Best) { Best = D; Id = M.Id; }
			if (Id) { Yard->AimAuto(Id, B.At[1]); B.At[0] = Yard->MuzzleOf(Id); }
		}
		if (Audio) Audio->Play(TEXT("cast"), B.At[0], 0.35f, 1.35f);
	}
	else if (Audio) Audio->Play(TEXT("lightning"), B.At.Last(), 0.8f, FMath::FRandRange(0.92f, 1.1f));
	Bolts.Add(MoveTemp(B));
}

void ASatSky::MulticastPuff_Implementation(FVector_NetQuantize At, uint8 Kind, float Size)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatFx* Fx = ASatFx::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	if (!Fx || !Audio || !G || G->Gone()) return;
	const FVector P = At, Up = P.GetSafeNormal();
	const float Cm = Size * 100.f;
	switch (Kind)
	{
	case 1:   // a meteor shot down
		Fx->Flash(P, Size * 900.f + 500.f, 0.25f, FLinearColor(1.f, 0.7f, 0.3f), 1.f);
		Fx->Burst(ESatBit::Shard, P, -Up, FLinearColor(0.75f, 0.55f, 0.42f), 22, 900.f, 24.f, 1.1f, 1.4f);
		Fx->Burst(ESatBit::Star, P, -Up, FLinearColor(1.f, 0.7f, 0.3f), 14, 900.f, 18.f, 0.8f, 1.5f, 1.8f);
		Audio->Play(TEXT("impact_s"), P, 0.9f, 1.25f);
		break;
	case 2:   // a mooring post tears off
		Fx->Flash(P, Size * 1400.f, 0.35f, FLinearColor(1.f, 0.8f, 0.4f), 1.f);
		Fx->Burst(ESatBit::Shard, P, -Up, FLinearColor(0.8f, 0.7f, 0.55f), 40, 1500.f, 60.f, 1.6f, 1.2f);
		Fx->Burst(ESatBit::Star, P, -Up, FLinearColor(1.f, 0.75f, 0.3f), 24, 1700.f, 34.f, 1.1f, 1.4f, 1.8f);
		Fx->Shake(0.5f);
		Audio->Ui(TEXT("anchor_break"), 0.9f);
		break;
	case 3: Audio->Ui(TEXT("whopper_roar"), 0.6f, 0.9f + 0.2f * FMath::FRand()); Fx->Shake(0.35f); break;
	case 4:   // something that should not have been hit, or should it
		Fx->Flash(P, Cm * 1.5f, 0.28f, FLinearColor(1.f, 0.75f, 0.35f), 1.f);
		Fx->Flash(P, Cm * 0.8f, 0.16f, FLinearColor::White, 1.f);
		Fx->Halo(P, SatMath::RandDir((uint32)P.X, 1), Cm * 0.15f, Cm * 1.05f, 0.36f, FLinearColor(1.f, 0.6f, 0.25f), 0.6f);
		Fx->Burst(ESatBit::Puff, P, Up, FLinearColor(0.42f, 0.34f, 0.32f), 16, Cm * 0.9f, Cm * 0.10f, 0.9f, 2.f);
		Fx->Burst(ESatBit::Star, P, Up, FLinearColor(1.f, 0.6f, 0.2f), 22, Cm * 1.8f, Cm * 0.022f + 8.f, 0.7f, 2.f, 2.f);
		Fx->Burst(ESatBit::Shard, P, Up, FLinearColor(0.5f, 0.52f, 0.58f), 14, Cm * 1.3f, Cm * 0.02f + 8.f, 1.0f, 2.f, 0.2f);
		Fx->Shake(0.22f);
		Audio->Play(TEXT("explosion"), P, 1.f, FMath::FRandRange(0.9f, 1.1f));
		break;
	case 5:   // ice
		Fx->Flash(P, Cm * 4.5f, 0.15f, FLinearColor(0.7f, 0.92f, 1.f), 0.8f);
		Fx->Burst(ESatBit::Shard, P, Up, FLinearColor(0.72f, 0.92f, 1.f), 13, 1500.f, 9.f + Cm * 0.07f, 0.6f, 2.f, 0.8f);
		Fx->Burst(ESatBit::Puff, P, Up, FLinearColor(0.85f, 0.95f, 1.f), 4, 260.f, Cm * 0.22f, 0.5f, 2.f);
		Audio->Play(TEXT("knock_ice"), P, 0.7f, FMath::FRandRange(0.95f, 1.25f));
		break;
	case 6:   // crystal
		Fx->Flash(P, Cm * 5.f, 0.2f, FLinearColor(0.85f, 0.5f, 1.f), 0.9f);
		Fx->Halo(P, Up, Cm * 0.5f, Cm * 4.5f, 0.35f, FLinearColor(0.85f, 0.5f, 1.f), 0.8f);
		Fx->Burst(ESatBit::Shard, P, Up, FLinearColor(0.82f, 0.45f, 1.f), 10, 1100.f, 9.f + Cm * 0.06f, 0.7f, 2.f, 1.4f);
		Fx->Burst(ESatBit::Star, P, Up, FLinearColor(0.95f, 0.8f, 1.f), 8, 900.f, 13.f, 0.7f, 2.f, 2.f);
		Audio->Play(TEXT("knock_crystal"), P, 0.9f, FMath::FRandRange(0.95f, 1.2f));
		break;
	case 7:   // two hauls meet
		Fx->Flash(P, Cm * 1.6f, 0.35f, FLinearColor(0.75f, 0.9f, 1.f), 1.f);
		for (int32 i = 0; i < 3; ++i) Fx->Halo(P, SatMath::RandDir((uint32)(P.X + i * 77), 3), Cm * 0.1f, Cm * (0.8f + 0.25f * i), 0.4f + 0.1f * i, FLinearColor(0.7f, 0.88f, 1.f), 0.9f);
		Fx->Burst(ESatBit::Star, P, Up, FLinearColor(0.8f, 0.92f, 1.f), 40, Cm * 1.5f, 24.f, 0.9f, 2.f, 2.f);
		Fx->Shake(0.5f);
		Audio->Play(TEXT("conkers"), P, 1.f);
		break;
	case 8:   // the planet answers
		for (int32 i = 0; i < 3; ++i) Fx->Shock(P + Up * (30.0 + 600.0 * i), Up, Cm * 0.1f, Cm * (1.2f - 0.2f * i), 0.6f + 0.12f * i, FLinearColor(1.f, 0.7f, 0.35f), 0.6f);
		Fx->Cone(P + Up * Cm * 2.2f, -Up, Cm * 2.2f, Cm * 0.9f, FLinearColor(1.f, 0.75f, 0.4f), 0.9f);
		Fx->Burst(ESatBit::Shard, P, Up, FLinearColor(0.8f, 0.55f, 0.35f), 26, 3200.f, 26.f, 1.2f, 0.45f, 0.4f);
		Fx->Shake(0.3f);
		Audio->Play(TEXT("quake"), P, 0.9f);
		break;
	case 9:   // and spits something out
		Fx->Burst(ESatBit::Puff, P, Up, FLinearColor(0.85f, 0.93f, 1.f), 24, 2600.f, 60.f, 1.1f, 0.25f);
		Fx->Burst(ESatBit::Star, P, Up, FLinearColor(0.6f, 0.9f, 1.f), 16, 2900.f, 16.f, 0.9f, 0.3f, 1.4f);
		Audio->Play(TEXT("geyser"), P, 0.8f);
		break;
	default: break;
	}
}
