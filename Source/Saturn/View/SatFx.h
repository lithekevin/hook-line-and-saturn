// Everything short-lived you can see: particles, ropes, rings, glows, rising numbers and camera shake.
// Immediate things (Rope, Glow, Marker...) are drawn for one frame, so whoever wants them calls every frame.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"
#include "GameFramework/Actor.h"
#include "SatFx.generated.h"

class UInstancedStaticMeshComponent;

enum class ESatBit : uint8 { Shard, Puff, Star, Box, Num };

/** A number or word that rises from a place in the world. Painted by the HUD. */
struct FSatPop
{
	FVector At;
	FVector Up;
	FString Text;
	FLinearColor Colour;
	float Age = 0.f;
	float Life = 1.4f;
	float Size = 1.f;
	int32 Icon = -1;       // ESatRes, 5 = mass
	int32 Row = 0;         // several at one place stand on top of each other
};

UCLASS()
class SATURN_API ASatFx : public AActor
{
	GENERATED_BODY()
public:
	ASatFx();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	static ASatFx* Get(const UObject* Context);

	// ---- fire and forget, positions in centimetres
	void Burst(ESatBit Bit, const FVector& At, const FVector& Up, const FLinearColor& Colour, int32 Count, float Speed, float Size, float Life, float Spread = 1.f, float Glow = 0.f);
	void Shock(const FVector& At, const FVector& Up, float From, float To, float Life, const FLinearColor& Colour, float Alpha = 1.f);
	/** Like Shock, but a soft glowing band instead of a flat one */
	void Halo(const FVector& At, const FVector& Axis, float From, float To, float Life, const FLinearColor& Colour, float Alpha = 1.f);
	void Flash(const FVector& At, float Size, float Life, const FLinearColor& Colour, float Alpha = 1.f);
	/** A landing: dust, shards, shock ring, shake. Radius in metres. */
	void Boom(const FVector& At, const FVector& Up, float Radius, const FLinearColor& Colour, const FLinearColor& Dust);
	void Pop(const FVector& At, const FVector& Up, const FString& Text, const FLinearColor& Colour, float Size = 1.f, int32 Icon = -1, float Life = 1.4f, int32 Row = 0);
	void Shake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }

	// ---- for this frame only
	void Rope(const FVector& A, const FVector& B, float Sag, const FVector& Up, float Width, const FLinearColor& Colour, float Glow = 0.8f, int32 Pieces = 10);
	void Segment(const FVector& A, const FVector& B, float Width, const FLinearColor& Colour, float Glow = 0.8f);
	void Glow(const FVector& At, float Size, const FLinearColor& Colour, float Alpha);
	void RingFlat(const FVector& At, const FVector& Up, float Radius, const FLinearColor& Colour, float Alpha);
	void RingFacing(const FVector& At, float Radius, const FLinearColor& Colour, float Alpha);
	void Cone(const FVector& At, const FVector& Along, float Length, float Width, const FLinearColor& Colour, float Alpha);
	void Tail(const FVector& At, const FVector& Along, float Length, float Width, const FLinearColor& Colour, float Alpha);
	void Shadow(const FVector& At, const FVector& Up, float Radius, float Alpha);
	/** Dashes lying on the ground around a direction. Radius in metres. */
	void Marker(const FVector& Dir, float Radius, const FLinearColor& Colour, float Spin, int32 Dashes = 24, float Glow = 1.4f);

	const TArray<FSatPop>& Pops() const { return PopList; }
	FRotator ShakeRotation() const;
	int32 Count() const { return Bits.Num(); }

	/** No ground and nothing that pulls */
	bool bSpace = false;

	/** 0..1 from the settings */
	static float ShakeScale;

private:
	struct FBit { FVector P, V; FVector Up; FQuat Q; FVector Spin; FLinearColor C; float Age, Life, Size, Glow, Drag, Fall; uint8 Bit; };
	struct FWave { FVector P, Up; FLinearColor C; float Age, Life, From, To, Alpha; uint8 Kind; };
	struct FChannel { TArray<FTransform> T; TArray<float> D; int32 Shown = 0; float Bounds = 0; };

	enum EChannel { ChShard, ChPuff, ChStar, ChBox, ChRope, ChDisc, ChRing, ChFacing, ChCone, ChTail, ChShadow, ChNum };
	void Put(EChannel C, const FTransform& T, const FLinearColor& Colour, float Fourth);
	void Flush(int32 C);

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	FChannel Channels[ChNum];
	TArray<FBit> Bits;
	TArray<FWave> Waves;
	TArray<FSatPop> PopList;
	FVector Eye = FVector::ZeroVector;
	FQuat EyeQ = FQuat::Identity;
	float Trauma = 0.f;
	double Clock = 0.0;
	FRandomStream Rng;
};
