// How a haul swings, hits, strains the line and what it is worth when it comes down.
// Shared by the player, the server, the HUD and the test player.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatTypes.h"

namespace SatSwing
{
	/** More than this never fits on one line */
	constexpr int32 Most = 60;
	/** Seconds before the same thing can be hit again */
	constexpr double Again = 0.30;
	/** What a shattered crystal adds to the chain */
	constexpr double PerCrystal = 0.25;
	/** A slam at full speed pays this much more */
	constexpr double WhipBonus = 0.30;
	/** From this force on a hit is a critical, once Crack the Whip is lit */
	constexpr float CritForce = 1.45f;

	/** Every thing on the line makes all of them worth more */
	inline double Chain(int32 N, double PerThing, double Extra) { return 1.0 + PerThing * FMath::Max(0, N - 1) + Extra; }

	/** How many things it takes for the better grades */
	inline int32 NeedOver(int32 Line) { return FMath::CeilToInt32(Line * 1.25f); }
	inline int32 NeedMad(int32 Line) { return FMath::Max(NeedOver(Line) + 1, FMath::CeilToInt32(Line * 1.5f)); }
	inline ESatGrade Grade(int32 N, int32 Line) { return N >= NeedMad(Line) ? ESatGrade::Mad : N >= NeedOver(Line) ? ESatGrade::Over : N >= Line ? ESatGrade::Full : ESatGrade::Fine; }
	inline double GradeMul(ESatGrade G) { return G == ESatGrade::Mad ? 1.6 : G == ESatGrade::Over ? 1.35 : G == ESatGrade::Full ? 1.2 : 1.0; }
	inline const TCHAR* GradeName(ESatGrade G)
	{
		switch (G)
		{
		case ESatGrade::Torn: return TEXT("Torn line");
		case ESatGrade::Full: return TEXT("Full line");
		case ESatGrade::Over: return TEXT("Overloaded");
		case ESatGrade::Mad: return TEXT("Ridiculous");
		default: return TEXT("Slam");
		}
	}

	/** Share of the line that gives way every second while too much hangs on it */
	inline float Tear(int32 N, int32 Line) { return N <= Line ? 0.f : 0.32f + 2.3f * (float)(N - Line) / FMath::Max(1, Line); }

	/** So many full lines fill the frenzy bar, whatever the line holds; more of them once bombs and lightning help */
	inline double LinesPerFrenzy(double Decade) { return 13.0 * (1.0 + 0.34 * FMath::Clamp(Decade, 0.0, 6.0)); }

	/** How hard a hit is, from how fast the haul goes (metres per second) */
	inline float Force(double Speed, double Room) { return (float)FMath::Clamp(Speed / (34.0 * Room), 0.45, 2.0); }

	/** How quickly the haul follows the crosshair, in radians per second. A full line is a heavy line. */
	inline double Stiff(int32 N, int32 Line) { return FMath::Lerp(17.0, 7.5, FMath::Clamp((double)N / (1.35 * FMath::Max(1, Line)), 0.0, 1.0)); }

	/** Radius of a haul from the sum of its members' radii cubed */
	inline double Radius(double Cubes) { return 1.12 * FMath::Pow(FMath::Max(Cubes, 0.0), 1.0 / 3.0); }

	/** The most that one hit takes off a mooring post, however strong the rod is: a Whopper is won by swinging hard and often, not by numbers */
	inline double PostMost(double Force, bool bCrit, bool bFrenzy, int32 Crew) { return 0.055 * Force * (bCrit ? 1.35 : 1.0) * (bFrenzy ? 1.6 : 1.0) / FMath::Pow((double)FMath::Max(1, Crew), 0.8); }

	/** What a haul weighs in a hit, compared with an empty hook */
	inline double Weight(int32 N) { return 1.0 + 0.07 * FMath::Max(0, N - 1); }
}
