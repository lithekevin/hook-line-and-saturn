// Everything the whole crew shares. The server changes it, everybody computes the same derived numbers from it.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatRules.h"
#include "Core/SatTypes.h"
#include "GameFramework/GameStateBase.h"
#include "SatGameState.generated.h"

class ASatPlanet;
class ASatSky;
class ASatLoot;
class ASatFx;
class ASatMachines;
class ASatPawn;
class ASatPlayerState;

/** Short messages that appear on every screen. */
UENUM()
enum class ESatNews : uint8
{
	Landed, Snapped, Escaped, Rank, Discovery, Golden, ContractNew, ContractDone, Feat, Bought, Built, Star, Constellation, Moon, MoonDrop, Lure, Shower, ShowerEnd,
	WhopperNear, WhopperCome, WhopperAnchor, WhopperGone, WhopperDown, Joined, Left, Trade, Sheep, Squash, TooHeavy, Unlock, Offline, Saved, StreakLost,
	Frenzy, FrenzyEnd, Conkers, Event, Giant, Record
};

/** Numbers for the supernova screen */
USTRUCT()
struct FSatNova
{
	GENERATED_BODY()
	UPROPERTY() bool bActive = false;
	UPROPERTY() uint8 Sector = 0;
	UPROPERTY() bool bWhopper = false;
	UPROPERTY() bool bFirst = false;
	UPROPERTY() double Dust = 0.0;
	UPROPERTY() double Mass = 0.0;
	UPROPERTY() double Seconds = 0.0;
	UPROPERTY() int32 Catches = 0;
	UPROPERTY() int32 Snaps = 0;
	UPROPERTY() int32 Hauls = 0;
	UPROPERTY() int32 BestHaul = 0;
	UPROPERTY() double Start = 0.0;
};

/** Somebody pointing at something */
struct FSatPing { int32 Slot = 0; int32 Body = 0; FVector Dir = FVector(0, 0, 1); double Time = 0.0; };

DECLARE_MULTICAST_DELEGATE_ThreeParams(FSatNewsEvent, ESatNews, const FString&, double);

UCLASS()
class SATURN_API ASatGameState : public AGameStateBase
{
	GENERATED_BODY()
public:
	ASatGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	static ASatGameState* Get(const UObject* Context);

	// ---- shared state
	UPROPERTY(ReplicatedUsing = OnRep_Run) FSatRun Run;
	UPROPERTY(ReplicatedUsing = OnRep_Meta) FSatMeta Meta;
	UPROPERTY(ReplicatedUsing = OnRep_Craters) TArray<FSatCrater> Craters;
	UPROPERTY(Replicated) int32 WorldSeed = 1;
	UPROPERTY(Replicated) uint8 Event = 0;
	UPROPERTY(Replicated) double EventStart = 0.0;
	UPROPERTY(Replicated) double EventEnd = 0.0;
	UPROPERTY(Replicated) float Streak = 0.f;
	UPROPERTY(Replicated) double StreakEnd = 0.0;
	UPROPERTY(Replicated) double OverdriveEnd = 0.0;
	/** Fills with every hit. At 1 a feeding frenzy breaks out. */
	UPROPERTY(Replicated) float Fever = 0.f;
	UPROPERTY(Replicated) double FrenzyEnd = -100.0;
	UPROPERTY(Replicated) FSatNova Nova;
	/** False on the title screen */
	UPROPERTY(Replicated) bool bPlaying = false;
	UPROPERTY(Replicated) FString JoinCode;
	UPROPERTY(Replicated) FString WorldName;

	// ---- derived, on every machine
	FSatStats Stats;
	const FSatStats& StatsFor(ESatTrade T) const { return TradeStats[(int32)T]; }
	FSatTerrain Terrain;
	int32 TerrainSerial = 0;
	int32 StateSerial = 0;                 // goes up when anything but the purse changed

	void Refresh();
	void RefreshTerrain();
	/** Smooth time that is the same for the whole crew */
	double Now() const { return SmoothNow; }
	/** Seconds since the supernova began, below zero without one */
	double NovaAge() const { return Nova.bActive ? FMath::Max(0.0, SmoothNow - Nova.Start) : -1.0; }
	/** Seconds since a Whopper began to come down, below zero when none does */
	double FallAge() const;
	/** The planet has gone up in light */
	bool Gone() const { return NovaAge() > 5.0; }
	/** Metres, eases after the real size */
	double Radius() const { return ViewRadius; }
	/** Metres from the middle of the planet to the ground */
	double Ground(const FVector& Dir) const { return ViewRadius * (1.0 + Terrain.Rel(Dir)); }
	double Room() const { return 1.0 + 0.011 * FMath::Max(0.0, ViewRadius - 14.0); }
	/** Metres from the middle to the sea, 0 while there is none */
	double Sea() const;
	float Green() const;
	FVector SunDir() const;
	bool IsEvent(ESatEvent E) const { return Event == (uint8)E; }
	bool Frenzy() const { return SmoothNow < FrenzyEnd; }
	/** Server: hits feed the bar */
	void AddFever(double Amount);
	ASatPlayerState* PlayerInSlot(int32 Slot) const;
	ASatPawn* PawnInSlot(int32 Slot) const;
	int32 Crew() const;

	UFUNCTION(NetMulticast, Reliable) void News(ESatNews Kind, const FString& Text, double Value);
	FSatNewsEvent OnNews;

	UPROPERTY(Transient) TObjectPtr<ASatPlanet> Planet;
	UPROPERTY(Transient) TObjectPtr<ASatMachines> Machines;
	UPROPERTY(Transient) TObjectPtr<ASatFx> Fx;
	UPROPERTY(Transient) TObjectPtr<ASatLoot> Loot;
	UPROPERTY(Replicated, Transient) TObjectPtr<ASatSky> Sky;

	UFUNCTION() void OnRep_Run();
	UFUNCTION() void OnRep_Meta();
	UFUNCTION() void OnRep_Craters();

	TArray<FSatPing> Pings;
	void AddPing(int32 Slot, int32 Body, const FVector& Dir);

	/** Production right now: overdrive and engineers included */
	FSatPurse LiveRate;
	double LiveMassRate = 0.0;

	/** Skips the slow growth, for loading and tests */
	void SnapRadius();
	double WantedRadius() const;

private:
	double SmoothNow = 0.0;
	double ViewRadius = 14.0;
	uint32 LastHash = 0;
	FSatStats TradeStats[SatNumTrades];
	uint32 HashOfRun() const;
	float RateLeft = 0.f;
	void UpdateRates();
};
