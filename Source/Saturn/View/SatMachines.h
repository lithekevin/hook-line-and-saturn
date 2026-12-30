// How machines look: standing, working, wobbling, being carried, being planned. Also the moon sheep.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatTypes.h"
#include "GameFramework/Actor.h"
#include "SatMachines.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class SATURN_API ASatMachines : public AActor
{
	GENERATED_BODY()
public:
	ASatMachines();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	static ASatMachines* Get(const UObject* Context);

	/** Top of an autocaster's rod, cm */
	FVector MuzzleOf(int32 Id) const;
	FVector TopOf(int32 Id) const;
	void Wobble(const FVector& Dir, float Radius, float Power);
	/** Preview for whoever is building on this machine */
	void Ghost(ESatMachine M, const FVector& Dir, float Yaw, bool bOk);
	void AimAuto(int32 Id, const FVector& AtCm);
	/** Nearest machine or sheep in arm's reach of a direction */
	int32 Near(const FVector& Dir, double Metres) const;
	int32 NearSheep(const FVector& Dir, double Metres) const;
	FVector SheepAt(int32 i) const;                 // cm
	int32 SheepCount() const;
	void Pat(int32 i);
	static FQuat Stand(const FVector& Dir, float Yaw);

private:
	struct FView
	{
		int32 Id = 0; uint8 Type = 255;
		float Wob = 0.f, WobSpeed = 0.f; FVector WobAxis = FVector(1, 0, 0);
		float Grow = 0.f; float Phase = 0.f; float Work = 0.f; FVector Aim = FVector::ZeroVector; double AimTime = -10.0; FVector At = FVector::ZeroVector; bool bLive = false;
		bool bWasHeld = false;
	};
	TArray<FView> Views;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Bodies;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GhostMesh;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Sheep;
	UPROPERTY() TObjectPtr<UPointLightComponent> Lamp;
	struct FSheep { FVector Dir = FVector(0, 0, 1), To = FVector(0, 0, 1); float Wait = 0.f, Hop = 0.f, Joy = 0.f; FVector Fwd = FVector(1, 0, 0); };
	TArray<FSheep> Flock;
	int32 GhostKind = -1;
	double GhostTime = -1.0;
	double Clock = 0.0;
	FRandomStream Rng;
	void TickSheep(float Dt);
};
