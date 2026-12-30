#include "View/SatMachines.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "Engine/StaticMesh.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "GameFramework/PlayerController.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"

namespace
{
	enum class EMotion : uint8 { None, Spin, SpinBob, Turn, Slam, Aim };
	struct FPart { const TCHAR* Mesh; FVector Mount; FVector Axis; EMotion Motion; float Rate; float Travel; };
	/** From rig.json: where the moving part of each machine sits (cm) */
	const FPart& PartOf(int32 Type)
	{
		static const FPart T[SatNumMachines] = {
			{ TEXT("machine_lighthouse_lamp"), FVector(-62, 0, 716), FVector(0, 0, 1), EMotion::Spin, 0.9f, 0.f },
			{ TEXT("machine_drill_bit"), FVector(0, 0, 210), FVector(0, 0, 1), EMotion::SpinBob, 5.f, 25.f },
			{ TEXT("machine_crusher_rotor"), FVector(0, 0, 26), FVector(0, 0, 1), EMotion::Spin, 2.2f, 0.f },
			{ TEXT("machine_scrapper_arm"), FVector(-35, 0, 292), FVector(0, 0, 1), EMotion::Turn, 0.5f, 0.f },
			{ TEXT("machine_condenser_fan"), FVector(46, 0, 372), FVector(1, 0, 0), EMotion::Spin, 2.8f, 0.f },
			{ TEXT("machine_kiln_crystal"), FVector(0, 0, 344), FVector(0, 0, 1), EMotion::SpinBob, 1.2f, 12.f },
			{ TEXT("machine_greenhouse_sprinkler"), FVector(0, 0, 202), FVector(0, 0, 1), EMotion::Spin, 2.0f, 0.f },
			{ TEXT("machine_press_hammer"), FVector(0, 0, 230), FVector(0, 0, 1), EMotion::Slam, 1.f, 90.f },
			{ TEXT("machine_autocaster_head"), FVector(0, 0, 205), FVector(0, 0, 1), EMotion::Aim, 1.f, 0.f },
		};
		return T[FMath::Clamp(Type, 0, SatNumMachines - 1)];
	}
}

ASatMachines::ASatMachines()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->SetCastShadows(false);
	Lamp->SetIntensityUnits(ELightUnits::Unitless);
	Lamp->bUseInverseSquaredFalloff = false;
	Lamp->LightFalloffExponent = 2.f;
	Lamp->SetIntensity(1.6f);
	Lamp->SetAttenuationRadius(2600.f);
	Lamp->SetLightColor(FLinearColor(1.f, 0.82f, 0.5f));
	Rng.GenerateNewSeed();
}

ASatMachines* ASatMachines::Get(const UObject* Context)
{
	const ASatGameState* G = ASatGameState::Get(Context);
	return G ? G->Machines.Get() : nullptr;
}

void ASatMachines::BeginPlay() { Super::BeginPlay(); }

FQuat ASatMachines::Stand(const FVector& Dir, float Yaw)
{
	return SatMath::Frame(SatMath::Tangent(FVector(0.31, -0.87, 0.38), Dir).RotateAngleAxis(Yaw, Dir), Dir);
}

FVector ASatMachines::TopOf(int32 Id) const
{
	for (const FView& V : Views) if (V.Id == Id && V.bLive) return V.At + V.At.GetSafeNormal() * FSatData::Machine((ESatMachine)V.Type).Height * SatM;
	return FVector::ZeroVector;
}

FVector ASatMachines::MuzzleOf(int32 Id) const
{
	for (int32 i = 0; i < Views.Num(); ++i) if (Views[i].Id == Id && Views[i].bLive && Parts[i]) return Parts[i]->GetComponentTransform().TransformPosition(FVector(150, 0, 0));
	return TopOf(Id);
}

void ASatMachines::AimAuto(int32 Id, const FVector& AtCm)
{
	for (FView& V : Views) if (V.Id == Id) { V.Aim = AtCm; V.AimTime = Clock; }
}

void ASatMachines::Wobble(const FVector& Dir, float Radius, float Power)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	for (FView& V : Views)
	{
		if (!V.bLive) continue;
		const FVector D = V.At.GetSafeNormal();
		const double Dist = SatMath::Angle(D, Dir) * G->Radius();
		if (Dist > Radius) continue;
		V.WobAxis = (D ^ SatMath::Tangent(D - Dir, D)).GetSafeNormal(UE_SMALL_NUMBER, FVector(1, 0, 0));
		V.WobSpeed += Power * 5.5f * (1.f - (float)Dist / Radius);
	}
	for (FSheep& S : Flock) if (SatMath::Angle(S.Dir, Dir) * G->Radius() < Radius) S.Hop = FMath::Max(S.Hop, 1.f);
}

void ASatMachines::Ghost(ESatMachine M, const FVector& Dir, float Yaw, bool bOk)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	if (!GhostMesh)
	{
		GhostMesh = NewObject<UStaticMeshComponent>(this);
		GhostMesh->SetupAttachment(RootComponent);
		GhostMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GhostMesh->SetCastShadow(false);
		GhostMesh->RegisterComponent();
	}
	if (GhostKind != (int32)M)
	{
		GhostKind = (int32)M;
		UStaticMesh* S = USatAssets::Mesh(FString(TEXT("machine_")) + FSatData::Machine(M).Id);
		GhostMesh->SetStaticMesh(S);
		for (int32 i = 0; S && i < S->GetStaticMaterials().Num(); ++i) GhostMesh->SetMaterial(i, USatAssets::Mat(TEXT("M_Ghost")));
	}
	const FLinearColor C = bOk ? FLinearColor(0.35f, 1.f, 0.6f, 1.f) : FLinearColor(1.f, 0.25f, 0.15f, 1.f);
	GhostMesh->SetCustomPrimitiveDataVector4(0, FVector4(C.R, C.G, C.B, 1.f));
	const FVector D = Dir.GetSafeNormal();
	const FVector At = D * FMath::Max(G->Ground(D), G->Sea()) * SatM;
	GhostMesh->SetWorldLocationAndRotation(At, Stand(D, Yaw));
	GhostMesh->SetVisibility(true);
	GhostTime = Clock;
	ASatFx* Fx = ASatFx::Get(this);
	if (!Fx) return;
	const FSatMachineDef& Def = FSatData::Machine(M);
	Fx->Marker(D, Def.Radius + 0.15f, C, 0.f, 20, 1.2f);
	// ropes to the neighbours that will like it, and to those that will not
	for (const FSatPlaced& P : G->Run.Placed)
	{
		if (P.HeldBy || P.Machine() == ESatMachine::Lighthouse) continue;
		const FVector O = FVector(P.Dir).GetSafeNormal();
		if (SatMath::Angle(O, D) * G->Radius() > 9.0) continue;
		FSatRun One; One.Reset(G->Run.Sector); One.Mass = G->Run.Mass; One.Placed.Add(P);
		const float Me = FSatRules::NeighbourBonus(One, G->Stats, M, D, 0, G->Radius());
		FSatRun Two; Two.Reset(G->Run.Sector); Two.Mass = G->Run.Mass; FSatPlaced Mine; Mine.Id = 999999; Mine.Type = (uint8)M; Mine.Dir = D; Two.Placed.Add(Mine);
		const float Them = FSatRules::NeighbourBonus(Two, G->Stats, P.Machine(), O, 0, G->Radius());
		if (FMath::IsNearlyEqual(Me, 1.f) && FMath::IsNearlyEqual(Them, 1.f)) continue;
		const bool bGood = Me * Them >= 1.f;
		Fx->Rope(At + D * 160.0, O * (G->Ground(O) + 1.6) * SatM, -90.f, D, 4.5f, bGood ? FLinearColor(0.35f, 1.f, 0.55f) : FLinearColor(1.f, 0.3f, 0.2f), 1.5f, 10);
	}
}

int32 ASatMachines::Near(const FVector& Dir, double Metres) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	int32 Best = 0;
	double BestD = Metres;
	if (G)
		for (const FSatPlaced& P : G->Run.Placed)
		{
			if (P.HeldBy) continue;
			const double D = SatMath::Angle(Dir, FVector(P.Dir).GetSafeNormal()) * G->Radius() - FSatData::Machine(P.Machine()).Radius;
			if (D < BestD) { BestD = D; Best = P.Id; }
		}
	return Best;
}

// ---------------------------------------------------------------- sheep

int32 ASatMachines::SheepCount() const { return Flock.Num(); }
FVector ASatMachines::SheepAt(int32 i) const { return Sheep.IsValidIndex(i) ? Sheep[i]->GetComponentLocation() : FVector::ZeroVector; }

int32 ASatMachines::NearSheep(const FVector& Dir, double Metres) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	int32 Best = -1;
	double BestD = Metres;
	if (G) for (int32 i = 0; i < Flock.Num(); ++i) { const double D = SatMath::Angle(Dir, Flock[i].Dir) * G->Radius(); if (D < BestD) { BestD = D; Best = i; } }
	return Best;
}

void ASatMachines::Pat(int32 i) { if (Flock.IsValidIndex(i)) { Flock[i].Joy = 1.f; Flock[i].Hop = 1.f; } }

void ASatMachines::TickSheep(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const int32 Want = G->Stats.Has(ESatFlag::Sheep) ? 5 : 0;
	while (Flock.Num() > Want) { Flock.Pop(); Sheep.Pop()->DestroyComponent(); }
	while (Flock.Num() < Want)
	{
		// the same meadow on every screen, more or less
		FSheep S;
		S.Dir = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(Flock.Num() * 72.0, FVector(0, 0, 1)), 9.0 / G->Radius());
		S.To = S.Dir;
		Flock.Add(S);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetStaticMesh(USatAssets::Mesh(TEXT("critter")));
		C->RegisterComponent();
		Sheep.Add(C);
	}
	for (int32 i = 0; i < Flock.Num(); ++i)
	{
		FSheep& S = Flock[i];
		S.Wait -= Dt;
		S.Joy = FMath::Max(0.f, S.Joy - Dt * 0.5f);
		const uint32 Slot = (uint32)FMath::FloorToInt64(G->Now() / 7.0 + i * 0.37);
		const FVector Home = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(SatMath::Rand(Slot, i * 2 + 1) * 360.0, FVector(0, 0, 1)), SatMath::Rand(Slot, i * 2 + 2, 7.f, 24.f) / G->Radius());
		S.To = Home;
		const double Gap = SatMath::Angle(S.Dir, S.To) * G->Radius();
		const bool bGo = Gap > 0.6;
		if (bGo)
		{
			const FVector W = SatMath::Tangent(S.To, S.Dir);
			S.Fwd = SatMath::Tangent(FMath::Lerp(S.Fwd, W, FMath::Min(1.0, Dt * 4.0)), S.Dir);
			S.Dir = SatMath::Walk(S.Dir, S.Fwd, 1.5 * Dt / G->Radius());
			S.Fwd = SatMath::Tangent(S.Fwd, S.Dir);
			for (const FSatPlaced& P : G->Run.Placed)
			{
				const FVector M = FVector(P.Dir).GetSafeNormal();
				const double Rad = FSatData::Machine(P.Machine()).Radius + 0.4, D = SatMath::Angle(S.Dir, M) * G->Radius();
				if (D < Rad) S.Dir = SatMath::Walk(S.Dir, -SatMath::Tangent(M, S.Dir), (Rad - D) / G->Radius());
			}
		}
		S.Hop = FMath::Max(0.f, S.Hop - Dt * 1.9f);
		const double Step = bGo ? FMath::Abs(FMath::Sin(G->Now() * 8.0 + i)) * 0.10 : 0.0;
		const double Leap = FMath::Sin(S.Hop * UE_PI) * 0.8;
		const FVector At = S.Dir * (FMath::Max(G->Ground(S.Dir), G->Sea()) + Step + Leap) * SatM;
		Sheep[i]->SetWorldTransform(FTransform(SatMath::Frame(S.Fwd, S.Dir) * FQuat(FVector(1, 0, 0), bGo ? 0.07 * FMath::Sin(G->Now() * 8.0 + i) : 0.0), At, FVector(1.25 * (1.0 + 0.25 * S.Joy))));
		if (S.Joy > 0.6f && FMath::FRand() < Dt * 20.f) if (ASatFx* Fx = ASatFx::Get(this)) Fx->Burst(ESatBit::Star, At + S.Dir * 60.0, S.Dir, FLinearColor(1.f, 0.5f, 0.6f), 1, 160.f, 9.f, 0.7f, 0.8f, 1.6f);
	}
}

// ---------------------------------------------------------------- frame

void ASatMachines::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || G->Gone()) return;
	ASatFx* Fx = ASatFx::Get(this);
	if (GhostMesh && Clock - GhostTime > 0.05) GhostMesh->SetVisibility(false);

	for (FView& V : Views) V.bLive = false;
	const double Night = 1.0;
	const bool bFast = G->Now() < G->OverdriveEnd;
	for (const FSatPlaced& P : G->Run.Placed)
	{
		int32 i = Views.IndexOfByPredicate([&P](const FView& V) { return V.Id == P.Id; });
		if (i == INDEX_NONE)
		{
			i = Views.IndexOfByPredicate([](const FView& V) { return V.Id == 0; });
			if (i == INDEX_NONE)
			{
				i = Views.AddDefaulted();
				for (TArray<TObjectPtr<UStaticMeshComponent>>* L : { &Bodies, &Parts })
				{
					UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
					C->SetupAttachment(RootComponent);
					C->SetMobility(EComponentMobility::Movable);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->RegisterComponent();
					L->Add(C);
				}
			}
			Views[i] = FView();
			Views[i].Id = P.Id;
			Views[i].Phase = (P.Id % 7) * 0.9f;
		}
		FView& V = Views[i];
		V.bLive = true;
		if (V.Type != P.Type)
		{
			V.Type = P.Type;
			Bodies[i]->SetStaticMesh(USatAssets::Mesh(FString(TEXT("machine_")) + FSatData::Machine(P.Machine()).Id));
			Parts[i]->SetStaticMesh(USatAssets::Mesh(PartOf(P.Type).Mesh));
			Bodies[i]->SetVisibility(true);
			Parts[i]->SetVisibility(true);
		}
		const FVector D = FVector(P.Dir).GetSafeNormal();
		FVector At = D * FMath::Max(G->Ground(D), G->Sea()) * SatM;
		FQuat Q = Stand(D, P.Yaw);
		if (P.HeldBy)
		{
			// over the head of whoever carries it
			if (const ASatPawn* Pn = G->PawnInSlot(P.HeldBy - 1))
			{
				At = Pn->HeadCm() + Pn->Dir * (62.0 + 5.0 * FMath::Sin(G->Now() * 9.0));
				Q = SatMath::Frame(Pn->Fwd, Pn->Dir);
			}
			V.bWasHeld = true;
		}
		else if (V.bWasHeld)
		{
			V.bWasHeld = false;
			V.Grow = 0.55f;
			if (Fx) Fx->Burst(ESatBit::Puff, At, D, FLinearColor(0.72f, 0.62f, 0.52f), 14, 360.f, 26.f, 0.7f, 1.6f);
			if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("place"), At, 0.8f);
		}
		V.At = At;
		if (V.Grow == 0.f && P.Type != 0 && Fx && Clock > 2.0)
		{
			Fx->Burst(ESatBit::Puff, At, D, FLinearColor(0.72f, 0.62f, 0.52f), 16, 420.f, 30.f, 0.8f, 1.6f);
			if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("place"), At, 0.9f);
		}
		V.Grow = FMath::Min(1.f, V.Grow + Dt * 2.4f);
		const float Pop = V.Grow < 1.f ? 1.f + 0.32f * FMath::Sin(V.Grow * UE_PI * 1.6f) * (1.f - V.Grow) * 2.f : 1.f;
		V.WobSpeed += -V.Wob * 190.f * Dt;
		V.WobSpeed *= FMath::Exp(-5.f * Dt);
		V.Wob = FMath::Clamp(V.Wob + V.WobSpeed * Dt, -0.35f, 0.35f);
		if (FMath::Abs(V.Wob) > 0.0005f) Q = FQuat(V.WobAxis, V.Wob) * Q;
		const float Scale = (P.HeldBy ? 0.42f : 1.f) * FMath::Max(0.05f, FMath::Min(1.f, V.Grow * 1.6f)) * Pop;
		const FTransform T(Q, At, FVector(Scale));
		Bodies[i]->SetWorldTransform(T);

		// the part that works
		const FPart& Part = PartOf(P.Type);
		const float Bonus = G->Stats.MachineBonus.FindRef(P.Id);
		const float Rate = (P.HeldBy ? 0.f : 1.f) * (bFast && P.Type ? 5.f : 1.f) * (0.75f + 0.35f * FMath::Max(Bonus, 0.4f));
		const float Before = V.Phase;
		V.Phase += Dt * Rate;
		FTransform L(FQuat::Identity, Part.Mount);
		switch (Part.Motion)
		{
		case EMotion::Spin: L.SetRotation(FQuat(Part.Axis, V.Phase * Part.Rate)); break;
		case EMotion::SpinBob: L.SetRotation(FQuat(Part.Axis, V.Phase * Part.Rate)); L.SetTranslation(Part.Mount + FVector(0, 0, FMath::Sin(V.Phase * 1.9f) * Part.Travel)); break;
		case EMotion::Turn: L.SetRotation(FQuat(Part.Axis, FMath::Sin(V.Phase * Part.Rate) * 1.5)); break;
		case EMotion::Slam:
		{
			// rises slowly, comes down hard
			const float C = FMath::Frac(V.Phase * 0.42f);
			const float Y = C < 0.72f ? 1.f - SatMath::Smooth(0.f, 0.72f, C) : SatMath::Smooth(0.86f, 0.93f, C);
			L.SetTranslation(Part.Mount - FVector(0, 0, Part.Travel * Y));
			if (FMath::Frac(Before * 0.42f) < 0.93f && C >= 0.93f && Fx && !P.HeldBy) Fx->Burst(ESatBit::Star, At + D * 150.0, D, FLinearColor(1.f, 0.75f, 0.3f), 5, 380.f, 9.f, 0.4f, 1.4f, 1.6f);
			break;
		}
		case EMotion::Aim:
		{
			const bool bAim = Clock - V.AimTime < 0.4;
			const FVector Loc = bAim ? T.InverseTransformPosition(V.Aim) - Part.Mount : FVector(FMath::Cos(V.Phase * 0.35), FMath::Sin(V.Phase * 0.35), 0.55);
			const FQuat Want = FRotationMatrix::MakeFromXZ(Loc.GetSafeNormal(), FVector(0, 0, 1)).ToQuat();
			const FQuat Cur = T.InverseTransformRotation(Parts[i]->GetComponentQuat());
			L.SetRotation(FQuat::Slerp(Cur, Want, FMath::Min(1.f, Dt * (bAim ? 12.f : 2.f))));
			break;
		}
		default: break;
		}
		Parts[i]->SetWorldTransform(L * T);

		// little signs of life
		if (Fx && !P.HeldBy && V.Grow >= 1.f)
		{
			const ESatMachine Kind = P.Machine();
			if (Kind == ESatMachine::Lighthouse)
			{
				const FVector Eye = T.TransformPosition(Part.Mount);
				const FVector Beam = T.TransformVector(FVector(FMath::Cos(V.Phase * Part.Rate), FMath::Sin(V.Phase * Part.Rate), 0.16)).GetSafeNormal();
				const FSatLureDef& Lure = FSatData::Lure((ESatLure)G->Run.Lure);
				const FLinearColor C = Lure.Class >= 0 ? FLinearColor::FromSRGBColor(FSatData::Class((ESatClass)Lure.Class).Colour) : G->Run.Lure ? FLinearColor(1.f, 0.8f, 0.2f) : FLinearColor(1.f, 0.88f, 0.62f);
				Fx->Cone(Eye, Beam, 4200.f, 420.f, C, G->Run.Lure ? 0.42f : 0.26f);
				Fx->Cone(Eye, -Beam, 4200.f, 420.f, C, G->Run.Lure ? 0.30f : 0.15f);
				Fx->Glow(Eye, 420.f, C, 0.55f);
				Lamp->SetWorldLocation(Eye);
				Lamp->SetLightColor(C);
			}
			else
			{
				V.Work -= Dt * Rate;
				if (V.Work <= 0.f)
				{
					V.Work = 1.6f + Rng.FRand() * 0.8f;
					if (Kind == ESatMachine::Drill) Fx->Burst(ESatBit::Shard, At + D * 30.0, D, FLinearColor(0.85f, 0.5f, 0.25f), 4, 300.f, 8.f, 0.7f, 0.8f);
					else if (Kind == ESatMachine::Kiln) Fx->Burst(ESatBit::Puff, T.TransformPosition(FVector(0, 0, 320)), D, FLinearColor(0.8f, 0.7f, 0.78f), 2, 130.f, 17.f, 1.7f, 0.3f);
					else if (Kind == ESatMachine::Greenhouse) Fx->Burst(ESatBit::Star, T.TransformPosition(FVector(0, 0, 210)), D, FLinearColor(0.55f, 0.95f, 0.45f), 2, 140.f, 7.f, 1.1f, 1.3f, 1.f);
					else if (Kind == ESatMachine::Condenser) Fx->Burst(ESatBit::Star, T.TransformPosition(FVector(0, 0, 330)), D, FLinearColor(0.5f, 0.85f, 1.f), 2, 90.f, 7.f, 1.1f, 1.5f, 1.f);
				}
			}
			if (bFast && P.Type && FMath::FRand() < Dt * 9.f) Fx->Burst(ESatBit::Star, At + D * 200.0 + FMath::VRand() * 150.0, D, FLinearColor(1.f, 0.8f, 0.3f), 1, 300.f, 11.f, 0.6f, 1.f, 1.8f);
		}
	}
	(void)Night;
	for (int32 i = 0; i < Views.Num(); ++i)
		if (!Views[i].bLive && Views[i].Id != 0)
		{
			if (Fx) Fx->Burst(ESatBit::Puff, Views[i].At, Views[i].At.GetSafeNormal(), FLinearColor(0.72f, 0.62f, 0.52f), 14, 420.f, 26.f, 0.7f, 1.6f);
			Views[i] = FView();
			Bodies[i]->SetVisibility(false);
			Parts[i]->SetVisibility(false);
		}

	// one quiet hum for whatever is closest
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		if (const ASatPawn* Me = Cast<ASatPawn>(PC->GetPawn()))
			if (const int32 Id = Me->On ? 0 : Near(Me->Dir, 14.0))
				if (const FSatPlaced* P = G->Run.Placed.FindByPredicate([Id](const FSatPlaced& X) { return X.Id == Id; }); P && P->Type)
				{
					const double Dist = SatMath::Angle(Me->Dir, FVector(P->Dir).GetSafeNormal()) * G->Radius();
					if (USatAudio* A = USatAudio::Get(this)) A->Loop(TEXT("hum"), TEXT("hum_loop"), FVector(P->Dir) * G->Radius() * SatM, 0.35f * FMath::Clamp(1.f - (float)Dist / 16.f, 0.f, 1.f), bFast ? 1.5f : 1.f, true);
				}
	TickSheep(Dt);
}
