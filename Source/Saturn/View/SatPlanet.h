// What you see of the planet: ground, sea, plants, props, sky and sunlight. Pure decoration, nothing here is replicated.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Core/SatMath.h"
#include "GameFramework/Actor.h"
#include "SatPlanet.generated.h"

class UDirectionalLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPostProcessComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class ASatGameState;

/** An icosphere shared by the ground, the sea and the sky. */
struct FSatIcosphere
{
	TArray<FVector3f> Points;
	TArray<int32> Triangles;
	static const FSatIcosphere& Get(int32 Level);
};

UCLASS()
class SATURN_API ASatPlanet : public AActor
{
	GENERATED_BODY()
public:
	ASatPlanet();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Fades the whole picture to a colour, for the supernova */
	void SetVeil(const FLinearColor& Colour, float Amount);
	/** Vertices the finished ground has, for the performance overlay */
	int32 GroundVerts() const { return LastVerts; }

private:
	struct FPaintJob { FSatTerrain Terrain; float Green; double Sea; int32 Sector; };
	struct FBuilt { TArray<FVector> Verts, Normals; TArray<FColor> Colours; int32 Level = 0; double Radius = 0; };
	void StartBuild();
	void FinishBuild();
	void UpdateDecor(float Dt);
	/** Everything that decides where plants and rocks stand, copied for the threads that work it out */
	struct FDecorJob { FSatTerrain Terrain; float Green = 0.f; int32 Sector = 0; double Sea = 0.0, Radius = 0.0; FVector Eye = FVector::ZeroVector; TArray<FVector4> Taken; };
	struct FDecorList { double Radius = 1.0; TArray<TArray<FTransform>> Kinds; };
	static void Grow(const FDecorJob& Job, int32 Index, TArray<FTransform>& Out);
	uint32 DecorState() const;
	void UpdateLight(float Dt);
	void PlaceProps();
	/** Five seconds of trembling, a bang, and what is left */
	void TickNova(float Dt);
	void ShowPlanet(bool bShow);
	static FColor Paint(const FPaintJob& Job, const FVector3f& Dir, float Rel, float Steep);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> Grower;      // scaled between rebuilds
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ground;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sea;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Dome;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Decor;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Props;
	TArray<FVector> PropAt;                             // angle, metres from the pole, turn
	int32 PropSerial = -1;
	double PropRadius = 0.0;
	UPROPERTY() TObjectPtr<UPointLightComponent> Fire;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Clouds;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SkyMat;

	TFuture<TSharedPtr<FBuilt>> Pending;
	bool bBuilding = false;
	int32 BuiltSerial = -1;
	double BuiltRadius = 0.0;
	int32 BuiltLevel = 0;
	float BuiltGreen = -1.f;
	int32 BuiltSector = -1;
	int32 LastVerts = 0;
	TFuture<TSharedPtr<FDecorList>> DecorPending;
	TSharedPtr<FDecorList> DecorNew;
	TArray<double> DecorAt;                            // the radius each kind was worked out for
	bool bDecorBusy = false, bDecorStale = true;
	FVector DecorEye = FVector::ZeroVector;
	double DecorRadius = 0.0;
	uint32 DecorKey = 0;
	int32 DecorLeft = 0;
	FString SkyShown;
	float CloudCount = 0.f;
	bool bNova = false, bBoomed = false, bHidden = false;
	int32 Beams = 0;
	float Heat = 0.f;
};
