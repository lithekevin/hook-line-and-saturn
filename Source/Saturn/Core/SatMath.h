// Sphere geometry, deterministic randomness and the shape of the planet. Everything here gives the same answer on
// every machine, so most of the world never has to be sent over the network.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"

/** Centimetres per metre. Rules and tables use metres, the engine uses centimetres. */
constexpr double SatM = 100.0;

namespace SatMath
{
	inline uint32 Hash(uint32 X) { X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16; return X; }
	inline uint32 Hash(uint32 A, uint32 B) { return Hash(A * 0x9E3779B9u ^ Hash(B + 0x85ebca6bu)); }
	/** 0..1, the same for the same seed and index */
	inline float Rand(uint32 Seed, uint32 Index) { return (Hash(Seed, Index) >> 8) * (1.f / 16777216.f); }
	inline float Rand(uint32 Seed, uint32 Index, float A, float B) { return A + (B - A) * Rand(Seed, Index); }
	/** Even direction on the sphere */
	SATURN_API FVector RandDir(uint32 Seed, uint32 Index);

	inline FVector Flat(const FVector& V, const FVector& Up) { return V - Up * (V | Up); }
	SATURN_API FVector AnyTangent(const FVector& Up);
	/** Forward as close to Want as the ground allows */
	SATURN_API FVector Tangent(const FVector& Want, const FVector& Up);
	/** X forward, Z up */
	inline FQuat Frame(const FVector& Forward, const FVector& Up) { return FRotationMatrix::MakeFromZX(Up, Forward).ToQuat(); }
	/** Angle between two directions, exact even when they nearly agree */
	inline double Angle(const FVector& A, const FVector& B) { return FMath::Atan2((A ^ B).Size(), A | B); }
	/** Turns direction A towards B by at most MaxAngle */
	SATURN_API FVector Turn(const FVector& A, const FVector& B, double MaxAngle);
	/** Walks an angle from Dir along a tangent */
	inline FVector Walk(const FVector& Dir, const FVector& Along, double Radians) { return (Dir * FMath::Cos(Radians) + Along * FMath::Sin(Radians)).GetSafeNormal(); }

	/** Smooth 3D noise, -1..1 */
	SATURN_API float Noise(const FVector3f& P, uint32 Seed);
	/** Endless list of well spread points on the sphere. Adding more never moves the ones already there. */
	SATURN_API FVector3f Scatter(uint32 Index, uint32 Seed);

	/** Frame-rate independent easing towards a target */
	template <typename T> T Ease(const T& From, const T& To, float Rate, float Dt) { return From + (To - From) * (1.f - FMath::Exp(-Rate * Dt)); }
	inline float Smooth(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }
}

/** The ground. Heights are fractions of the radius, so growing the planet is just scaling it. */
struct SATURN_API FSatTerrain
{
	struct FCrater { FVector3f Dir; float Angle; float CosOuter; float Depth; uint8 Class; };

	uint32 Seed = 1;
	double Radius = 14.0;                 // metres, decides how much fine detail there is
	TArray<FCrater> Craters;

	void SetCraters(const TArray<FSatCrater>& In, double Now);
	/** Without craters */
	float Base(const FVector3f& Dir) const;
	float Rel(const FVector3f& Dir) const;
	float Rel(const FVector& Dir) const { return Rel(FVector3f(Dir)); }
	/** Metres above the middle of the planet */
	double Height(const FVector& Dir) const { return Radius * (1.0 + Rel(Dir)); }
	FVector Normal(const FVector& Dir) const;
};

/** A moon's path around the planet, that everybody can work out from a seed. */
struct SATURN_API FSatOrbit
{
	FVector Axis = FVector(0, 0, 1);
	FVector Start = FVector(1, 0, 0);
	double Altitude = 30.0;               // metres above the ground
	double Turn = 0.1;                    // radians per second, however big the planet is: it grows while they fly

	static FSatOrbit Moon(int32 Slot, uint32 Seed);
	/** Metres from the middle of the planet, so many radians after the point that is closest to home */
	FVector At(double Angle, double PlanetRadius) const;
};
