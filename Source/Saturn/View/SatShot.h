// Cameras that are not behind the angler: the title screen and the supernova.
#pragma once

#include "CoreMinimal.h"

class ASatGameState;

struct SATURN_API FSatShot
{
	FVector At = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	float Fov = 60.f;
	/** How much of this shot to use, 0..1 */
	float Share = 0.f;

	/** Dir and Fwd: where the angler stood and looked when it began */
	static FSatShot Now(const ASatGameState& G, const FVector& Dir, const FVector& Fwd);
};

namespace SatNova
{
	/** Seconds from the first rumble until the planet is gone */
	constexpr double Boom = 5.0;
	/** Seconds until the numbers appear */
	constexpr double Summary = 7.6;
	/** Seconds after a Whopper lets go until the camera cuts to space, and how long it falls */
	constexpr double FallCut = 0.45, Fall = 5.0;
}
