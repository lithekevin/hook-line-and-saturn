#include "View/SatShot.h"

#include "Core/SatMath.h"
#include "Game/SatGameState.h"
#include "Game/SatSky.h"

namespace
{
	/** A Whopper on its way down, seen from the side with planet and all. Up and Back are the frame for what follows. */
	FSatShot FallShot(const ASatGameState& G, double In, FVector& Up, FVector& Back)
	{
		FSatShot S;
		const double R = G.Radius(), W = G.Sky->WhopperRadius();
		Up = FVector(G.Sky->Whopper.Dir).GetSafeNormal();
		Back = SatMath::Tangent(G.SunDir(), Up).RotateAngleAxis(40.0, Up);
		const FVector Side = Back.RotateAngleAxis(In * 3.0, Up);
		// from the middle of the planet up to just over the Whopper, closing in as it falls
		const double Top = G.Sky->WhopperAt(G.Now()).Size() + W * 1.5, Low = R * 0.42;
		const double Far = FMath::Max(Top - Low, R * 1.1) * 1.86;
		const FVector Look = Up * (Top + Low) * 0.5;
		S.At = (Side * Far + Up * ((Top + Low) * 0.5 + (Top - Low) * 0.14)) * SatM;
		S.Rot = FRotationMatrix::MakeFromXZ(Look * SatM - S.At, Up).ToQuat();
		S.Fov = 56.f;
		S.Share = In > SatNova::FallCut ? 1.f : 0.f;
		return S;
	}
}

FSatShot FSatShot::Now(const ASatGameState& G, const FVector& Dir, const FVector& Fwd)
{
	FSatShot S;
	const double R = G.Radius() * SatM;
	if (!G.bPlaying)
	{
		// a slow walk round the planet, which sits to the right of the menu
		const double Az = FMath::DegreesToRadians(-30.0 + G.Now() * 1.2), El = FMath::DegreesToRadians(21.0 + 4.0 * FMath::Sin(G.Now() * 0.05));
		const FVector Out(FMath::Cos(Az) * FMath::Cos(El), FMath::Sin(Az) * FMath::Cos(El), FMath::Sin(El));
		S.At = Out * R * 3.0;
		S.Rot = FRotationMatrix::MakeFromXZ(-Out, FVector::UpVector).ToQuat() * FRotator(10.5, -11.5, 0.0).Quaternion();
		S.Fov = 56.f;
		S.Share = 1.f;
		return S;
	}
	const double T = G.NovaAge();
	const bool bBig = G.Sky && (G.Nova.bActive ? G.Nova.bWhopper && G.Sky->Whopper.Phase == ESatWhop::Falling : G.FallAge() >= 0.0);
	FVector Up = Dir, Back = -Fwd;
	FSatShot From;
	if (bBig) From = FallShot(G, G.Nova.bActive ? SatNova::Fall + T : G.FallAge(), Up, Back);
	if (T < 0.0) return From;
	// straight back from where the angler was looking, then a slow turn
	const FVector Out = (Up * 0.80 + Back * 0.60).GetSafeNormal().RotateAngleAxis(T < 60.0 ? T * 2.2 : 132.0 + (T - 60.0) * 0.8, Up);
	const double Far = R * (4.3 + 0.10 * FMath::Min(T, 5.0) + 0.9 * SatMath::Smooth(5.f, 9.f, (float)T)) + 1100.0;
	S.At = Out * Far;
	S.Rot = FRotationMatrix::MakeFromXZ(-Out, FMath::Abs(Out | Up) > 0.97 ? Back : Up).ToQuat();
	S.Fov = 64.f;
	S.Share = SatMath::Smooth(0.f, 2.2f, (float)T);
	if (bBig)
	{
		// on from where the fall was seen
		const float K = SatMath::Smooth(0.3f, 3.6f, (float)T);
		S.At = FMath::Lerp(From.At, S.At, (double)K);
		S.Rot = FQuat::Slerp(From.Rot, S.Rot, K);
		S.Fov = FMath::Lerp(From.Fov, S.Fov, K);
		S.Share = 1.f;
	}
	return S;
}
