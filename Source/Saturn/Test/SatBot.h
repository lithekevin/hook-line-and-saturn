// Plays the game by itself: throws the harpoon, swings the haul through whatever is close, lets go and goes shopping.
// Used by the automated tests (-satbot) and nowhere else.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"

class ASatPawn;
class ASatPlayerController;

class SATURN_API FSatBot
{
public:
	void Think(float Dt, ASatPlayerController& C, ASatPawn& P);
	/** 0..1, how well it plays */
	float Skill = 0.75f;
	bool bShop = true;
	bool bFish = true;
	/** Calls the Whopper when it is strong enough, and goes on to the next planet */
	bool bFinish = false;
	/** Share of the time it runs about while it plays: 0 stands where it is, 1 runs round and round the planet */
	float Roam = 0.f;
	/** Rides the moons now and then. Until when, and when again. */
	bool bRide = true;
	double RideEnd = 0.0, RideNext = 0.0;
	int32 Rides = 0;
	int32 Hooks = 0, Bought = 0;
	/** What it thought of the things in the sky since the last report: gone, given up, too tough, below the horizon, out of reach, fine */
	FString Report(const ASatPawn& P);
	/** Turns the view towards a point (cm), no faster than Most degrees a second */
	static void AimAt(ASatPawn& P, const FVector& At, float Dt, float Rate = 9.f, float Most = 100000.f);
private:
	void Play(float Dt, ASatPlayerController& C, ASatPawn& P);
	FVector Heading = FVector::ZeroVector;
	double RoamAt = 0.0;
	bool bRunning = false, bUp = false;
	/** Up onto a moon, and down again: true while it is busy with that */
	bool Ride(float Dt, ASatPawn& P);
	void Shop(ASatPlayerController& C, ASatPawn& P);
	/** After a supernova: spends the Stardust and starts the furthest planet there is */
	void Between(ASatPlayerController& C);
	int32 Goal = 0;
	double GoalTime = 0.0;
	float ShopLeft = 5.f, EmoteLeft = 20.f, Rest = 0.f, Greed = 1.f;
	double Later = 0.0;
	int32 Looks = 0;
	int64 Verdict[6] = {};
	float NoGoal = 0.f, Chased = 0.f, Dodged = 0.f;
	double LastCast = 0.0, Moan = 0.0, DownAt = 0.0;
	bool bWhip = false, bDown = false, bWasSwing = false;
	/** People need a moment to see the next thing, and do not aim at its very middle */
	int32 WasGoal = 0;
	double React = 0.0;
	FVector Miss = FVector::ZeroVector;
	TMap<int32, double> Skip;
};
