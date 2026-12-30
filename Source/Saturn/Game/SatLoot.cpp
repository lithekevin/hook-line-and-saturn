#include "Game/SatLoot.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/SatData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"

namespace
{
	/** More than this many at once only costs time */
	constexpr int32 Plenty = 420;
}

ASatLoot::ASatLoot()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Rng.GenerateNewSeed();
}

ASatLoot* ASatLoot::Get(const UObject* Context)
{
	const ASatGameState* G = ASatGameState::Get(Context);
	return G ? G->Loot.Get() : nullptr;
}

void ASatLoot::BeginPlay()
{
	Super::BeginPlay();
	static const TCHAR* const Names[6] = { TEXT("chunk_ore"), TEXT("chunk_ice"), TEXT("chunk_alloy"), TEXT("chunk_crystal"), TEXT("chunk_life"), TEXT("chunk_weird") };
	for (const TCHAR* N : Names)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bDisableCollision = true;
		C->SetCastShadow(true);
		C->SetStaticMesh(USatAssets::Mesh(N));
		C->RegisterComponent();
		Meshes.Add(C);
	}
}

void ASatLoot::Fountain(const FVector& InDir, float Radius, const FSatPurse& Loot, int32 Count, int32 To, uint8 Variant, bool bWeird)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double Sum = Loot.Sum();
	Count = FMath::Min(Count, Plenty - Chunks.Num());
	if (!G || Sum <= 0.0 || Count <= 0) return;
	const FVector D = InDir.GetSafeNormal(), T = SatMath::AnyTangent(D);
	const double R = G->Radius();
	for (int32 i = 0; i < Count; ++i)
	{
		FChunk C;
		// as many of each kind as there is of it
		const double At = (i + 0.5) / Count * Sum;
		double Run = 0.0;
		C.Kind = SatNumRes - 1;
		for (int32 r = 0; r < SatNumRes; ++r) { Run += Loot.V[r]; if (At <= Run) { C.Kind = (uint8)r; break; } }
		if (bWeird && i % 4 == 0) C.Kind = 5;
		const double An = i * 137.508 + Rng.FRandRange(-20.f, 20.f);
		const double Far = Radius * 0.9 + 0.8 + (2.4 + Radius * 0.8) * FMath::Sqrt((i + 0.4) / Count) * Rng.FRandRange(0.75f, 1.3f);
		C.From = D;
		C.Rest = SatMath::Walk(D, T.RotateAngleAxis(An, D), Far / R);
		C.Arc = Rng.FRandRange(0.55f, 0.95f);
		C.Peak = Rng.FRandRange(2.4f, 5.5f) + Radius * 0.7f;
		// one after the other: they arrive as a stream
		C.Wait = C.Arc * 0.8f + 0.25f + i * FMath::Min(0.05f, 1.15f / Count) + Rng.FRandRange(0.f, 0.06f);
		C.Size = Rng.FRandRange(0.9f, 1.25f) * FMath::Clamp(0.8f + Radius * 0.10f, 0.8f, 1.7f);
		C.Spin = Rng.FRandRange(0.f, 6.28f);
		C.To = (int8)To;
		C.Variant = Variant;
		Chunks.Add(C);
	}
}

void ASatLoot::Fetch(const FVector& At)
{
	int32 Best = -1;
	double BestD = 1e18;
	for (int32 i = 0; i < Drones.Num(); ++i)
	{
		const double Dd = FVector::DistSquared(Drones[i].At, At) + (Drones[i].Busy > 0.f ? 1e10 : 0.0);
		if (Dd < BestD) { BestD = Dd; Best = i; }
	}
	if (Best < 0) return;
	Drones[Best].Goal = At;
	Drones[Best].Busy = 0.9f;
}

// ---------------------------------------------------------------- drones

void ASatLoot::TickDrones(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const int32 Want = !G->Stats.Has(ESatFlag::Drones) ? 0 : G->Stats[ESatStat::DroneRate] > 4.0 ? 6 : G->Stats[ESatStat::DroneRate] > 1.0 ? 4 : 2;
	while (Drones.Num() < Want)
	{
		FDrone D;
		D.At = FVector(0, 0, G->Radius() + 12.0) * SatM;
		Drones.Add(D);
		for (int32 k = 0; k < 3; ++k)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetStaticMesh(USatAssets::Mesh(k == 0 ? TEXT("drone") : TEXT("drone_wing")));
			C->SetCustomPrimitiveDataVector4(0, FVector4(0.9f, 0.7f, 0.2f, 1.f));
			C->RegisterComponent();
			DroneMeshes.Add(C);
		}
	}
	for (int32 i = 0; i < Drones.Num(); ++i)
	{
		FDrone& D = Drones[i];
		const bool bOn = i < Want;
		for (int32 k = 0; k < 3; ++k) DroneMeshes[i * 3 + k]->SetVisibility(bOn);
		if (!bOn) continue;
		FVector Goal = D.Goal;
		double Speed = 5200.0;
		if (D.Busy > 0.f)
		{
			D.Busy -= Dt;
			if (FVector::Dist(Goal, D.At) < 160.0 && D.Busy > 0.12f)
			{
				D.Busy = 0.12f;
				if (ASatFx* Fx = ASatFx::Get(this)) Fx->Burst(ESatBit::Star, Goal, Goal.GetSafeNormal(), FLinearColor(1.f, 0.85f, 0.4f), 6, 500.f, 12.f, 0.4f, 1.3f, 1.6f);
				if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("knock_rock"), Goal, 0.3f, 1.4f);
			}
		}
		else
		{
			Speed = 900.0;
			// circling over the anglers
			const ASatPawn* Pn = G->PawnInSlot(i % FMath::Max(1, G->Crew()));
			const FVector Up = Pn ? Pn->Dir : FVector(0, 0, 1);
			const FVector T = SatMath::AnyTangent(Up), U = Up ^ T;
			const double A = G->Now() * 0.9 + i * 2.1;
			const FVector Dn = SatMath::Walk(Up, T * FMath::Cos(A) + U * FMath::Sin(A), (4.0 + i * 0.7) / G->Radius());
			Goal = Dn * (G->Ground(Dn) + 4.2 + 0.7 * FMath::Sin(G->Now() * 1.7 + i)) * SatM;
		}
		const FVector To = Goal - D.At;
		if (To.SizeSquared() > FMath::Square(14000.0)) D.At = Goal;
		D.Vel = SatMath::Ease(D.Vel, To.GetClampedToMaxSize(Speed * 0.25) * 4.0, D.Busy > 0.f ? 11.f : 6.f, Dt);
		D.At += D.Vel * Dt;
		D.Flap += Dt * (14.f + (float)D.Vel.Size() * 0.012f);
		const FVector Up = D.At.GetSafeNormal();
		const FQuat Q = SatMath::Frame(SatMath::Tangent(D.Vel.SizeSquared() > 400.0 ? D.Vel : FVector(1, 0.2, 0), Up), Up);
		DroneMeshes[i * 3]->SetWorldLocationAndRotation(D.At, Q);
		const double F = FMath::Sin(D.Flap) * 0.75 + 0.15;
		for (int32 k = 0; k < 2; ++k)
		{
			const double S = k ? -1.0 : 1.0;
			const FTransform W(FQuat(FVector(1, 0, 0), -F * S), FVector(1.8, -8.8 * S, 4.2), FVector(1.0, S, 1.0));
			DroneMeshes[i * 3 + 1 + k]->SetWorldTransform(W * FTransform(Q, D.At));
		}
	}
}

// ---------------------------------------------------------------- frame

void ASatLoot::Tick(float Dt)
{
	Super::Tick(Dt);
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	Dt = FMath::Min(Dt, 0.1f);
	const bool bGone = G->Gone();
	if (bGone) Chunks.Reset();
	const double Now = G->Now();
	ASatFx* Fx = ASatFx::Get(this);
	USatAudio* Audio = USatAudio::Get(this);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ASatPawn* Me = PC ? Cast<ASatPawn>(PC->GetPawn()) : nullptr;
	for (TArray<FTransform>& P : Places) P.Reset();

	for (int32 i = Chunks.Num() - 1; i >= 0; --i)
	{
		FChunk& C = Chunks[i];
		C.Age += Dt;
		const float U = FMath::Clamp(C.Age / C.Arc, 0.f, 1.f);
		const double Floor = FMath::Max(G->Ground(C.Rest), G->Sea()) + 0.28;
		FVector P;
		if (U < 1.f)
		{
			const FVector D = SatMath::Walk(C.From, SatMath::Tangent(C.Rest, C.From), SatMath::Angle(C.From, C.Rest) * U);
			P = D * (FMath::Lerp(G->Ground(C.From) + 0.5, Floor, (double)U) + C.Peak * 4.0 * U * (1.0 - U));
		}
		else
		{
			const float Since = C.Age - C.Arc;
			P = C.Rest * (Floor + (Since < 0.3f ? FMath::Sin(Since / 0.3f * UE_PI) * 0.55 : 0.0));
		}
		float Size = C.Size * FMath::Min(1.f, 0.3f + U * 2.5f);
		if (C.Age > C.Wait)
		{
			const ASatPawn* Who = C.To >= 0 ? G->PawnInSlot(C.To) : Me;
			if (C.Fly < 0.f) { C.Fly = 0.f; C.Left = P; }
			const FVector Goal = Who ? (Who->FeetCm() + Who->Dir * 75.0) / SatM : C.Left + C.Rest * 6.0;
			// further away means faster, so that the stream does not tear
			C.Fly += Dt / FMath::Clamp(0.22f + (float)FVector::Dist(C.Left, Goal) * 0.008f, 0.22f, 0.5f);
			if (C.Fly >= 1.f)
			{
				if (Who && Audio)
				{
					static const float Scale[8] = { 1.f, 1.122f, 1.26f, 1.498f, 1.682f, 2.f, 2.245f, 2.52f };
					const bool bMine = Who == Me;
					if (bMine && Now - LastPop > 0.8) PopStep = 0;
					if (bMine) LastPop = Now;
					Audio->Play(TEXT("chunk_pop"), Who->HeadCm(), bMine ? 0.6f : 0.18f, Scale[FMath::Min(PopStep / 4, 7)] * FMath::FRandRange(0.985f, 1.015f));
					if (bMine) ++PopStep;
				}
				if (Who && Fx && (i % 2 == 0)) Fx->Burst(ESatBit::Star, Who->HeadCm() - Who->Dir * 50.0, Who->Dir, C.Kind < 5 ? FLinearColor::FromSRGBColor(FSatData::Res((ESatRes)C.Kind).Colour) : FLinearColor(1.f, 0.5f, 0.9f), 1, 260.f, 8.f, 0.35f, 1.4f, 1.5f);
				Chunks.RemoveAtSwap(i);
				continue;
			}
			P = FMath::Lerp(C.Left, Goal, (double)(C.Fly * C.Fly)) + C.Rest * (1.4 * FMath::Sin(C.Fly * UE_PI));
			Size *= 1.f - 0.45f * C.Fly;
			if (Fx) Fx->Tail(P * SatM, (C.Left - Goal).GetSafeNormal(), 160.f * C.Fly + 20.f, 17.f, C.Kind < 5 ? FLinearColor::FromSRGBColor(FSatData::Res((ESatRes)C.Kind).Colour) : FLinearColor(1.f, 0.5f, 0.9f), 0.5f);
		}
		const FVector Up = P.GetSafeNormal();
		const FQuat Q = FQuat(Up, Now * 4.0 + C.Spin) * SatMath::Frame(SatMath::AnyTangent(Up), Up);
		Places[FMath::Min<int32>(C.Kind, 5)].Add(FTransform(Q, P * SatM, FVector(1.15 * Size)));
		if (Fx && C.Variant) Fx->Glow(P * SatM, 120.f, C.Variant == 2 ? FLinearColor::MakeFromHSV8((uint8)((int32)(Now * 90.0 + i * 25) % 255), 150, 255) : FLinearColor(1.f, 0.76f, 0.22f), 0.42f);
	}

	for (int32 k = 0; k < 6 && k < Meshes.Num(); ++k)
	{
		UInstancedStaticMeshComponent* M = Meshes[k];
		const int32 Have = M->GetInstanceCount(), N = Places[k].Num();
		if (N > Have) { TArray<FTransform> Extra; Extra.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0)), FMath::Max(N - Have, 24)); M->AddInstances(Extra, false, true, false); }
		const int32 Total = M->GetInstanceCount();
		if (Total == 0) continue;
		while (Places[k].Num() < Total) Places[k].Add(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0)));
		M->BatchUpdateInstancesTransforms(0, Places[k], true, true, true);
	}
	if (!bGone) TickDrones(Dt);
}
