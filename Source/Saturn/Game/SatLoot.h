// Chunks that fly out of a crater and home to whoever brought it down, and the drones. Only for show: the host has paid by then.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatTypes.h"
#include "GameFramework/Actor.h"
#include "SatLoot.generated.h"

class ASatPawn;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

UCLASS()
class SATURN_API ASatLoot : public AActor
{
	GENERATED_BODY()
public:
	ASatLoot();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	static ASatLoot* Get(const UObject* Context);

	/** To: slot of the player they fly to, or -1 for whoever is watching. Variant: golden and cosmic chunks shine. */
	void Fountain(const FVector& Dir, float Radius, const FSatPurse& Loot, int32 Count, int32 To, uint8 Variant, bool bWeird);
	/** A drone dashes over there (cm) */
	void Fetch(const FVector& At);
	/** How many are in the air or on the ground */
	int32 Loose() const { return Chunks.Num(); }

private:
	struct FChunk
	{
		FVector From = FVector(0, 0, 1), Rest = FVector(0, 0, 1);    // directions
		FVector Left = FVector::ZeroVector;                         // metres: where it took off for home
		float Age = 0.f, Arc = 0.8f, Peak = 3.f, Wait = 1.f, Fly = -1.f, Size = 1.f, Spin = 0.f;
		int8 To = -1;
		uint8 Kind = 0, Variant = 0;
	};
	struct FDrone { FVector At = FVector::ZeroVector, Vel = FVector::ZeroVector, Goal = FVector::ZeroVector; float Busy = 0.f, Flap = 0.f; };
	TArray<FChunk> Chunks;
	TArray<FDrone> Drones;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DroneMeshes;
	TArray<FTransform> Places[6];
	int32 PopStep = 0;
	double LastPop = 0.0;
	FRandomStream Rng;
	void TickDrones(float Dt);
};
