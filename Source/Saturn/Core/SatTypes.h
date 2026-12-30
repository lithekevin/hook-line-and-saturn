// Basic vocabulary of the game: resources, catches, machines, and the state that is saved and replicated.
#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "SatTypes.generated.h"

/** Spendable resources. Mass is separate: it is never spent. */
UENUM()
enum class ESatRes : uint8 { Ore, Ice, Alloy, Crystal, Life, Num UMETA(Hidden) };

UENUM()
enum class ESatClass : uint8 { Rock, Ice, Metal, Crystal, Life, Weird, Num UMETA(Hidden) };

/** What happens when a haul runs into it. */
UENUM()
enum class ESatKind : uint8 { Plain, Magnetic, Splinters, Shatters, Swims, Odd, Bomb };

UENUM()
enum class ESatVariant : uint8 { Normal, Golden, Cosmic, Num UMETA(Hidden) };

UENUM()
enum class ESatTrade : uint8 { Angler, Engineer, Magpie, Stargazer, Num UMETA(Hidden) };

UENUM()
enum class ESatMachine : uint8 { Lighthouse, Drill, Crusher, Scrapper, Condenser, Kiln, Greenhouse, Press, Autocaster, Num UMETA(Hidden) };

UENUM()
enum class ESatUpgrade : uint8 { Rod, Line, Hook, Magnet, Boots, Sack, Ballast, Num UMETA(Hidden) };

UENUM()
enum class ESatLure : uint8 { None, Gravel, Snowcone, Horseshoe, Prism, Plankton, Whistle, Clover, Num UMETA(Hidden) };

/** How greedy a haul was. */
UENUM()
enum class ESatGrade : uint8 { Torn, Fine, Full, Over, Mad };

UENUM()
enum class ESatEvent : uint8 { None, Shower, Whopper, Nova, Migration, Junk, Golden, Comet };

UENUM()
enum class ESatContractKind : uint8 { CatchAny, CatchClass, Full, Criticals, Crusher, OneHaul, Conkers, Golden, GainMass, Streak, Giants, Bombs, Num UMETA(Hidden) };

constexpr int32 SatNumRes = (int32)ESatRes::Num;
constexpr int32 SatNumClasses = (int32)ESatClass::Num;
constexpr int32 SatNumVariants = (int32)ESatVariant::Num;
constexpr int32 SatNumMachines = (int32)ESatMachine::Num;
constexpr int32 SatNumUpgrades = (int32)ESatUpgrade::Num;
constexpr int32 SatNumLures = (int32)ESatLure::Num;
constexpr int32 SatNumTrades = (int32)ESatTrade::Num;
constexpr int32 SatNumSpecies = 33;
constexpr int32 SatNumSectors = 5;
constexpr int32 SatNumChart = 48;
constexpr int32 SatNumConstellations = 6;
constexpr int32 SatNumNebula = 33;
constexpr int32 SatNumHats = 14;
constexpr int32 SatNumFeats = 30;
constexpr int32 SatMaxPlayers = 4;
constexpr double SatStartMass = 1000.0;

/** Everything a character can be told to do beyond numbers. Bit positions in FSatStats::Flags. */
enum class ESatFlag : uint8
{
	Boomerang, Crits, Bolas, SafeLine,
	Quake, AssemblyLine, PerpetualMotion,
	Moor, TidalPull, MoonWalk, Interest, FullHouse,
	JetBoots, Topper, Drones,
	Photosynthesis, Sheep, Geyser, OldGrowth,
	Lures, Lightning, ChainBlast, GoldenShoals, Deckhand, Contracts, Chart, Build
};

/** Numbers that upgrades change. Value = (base + adds) * muls. */
enum class ESatStat : uint8
{
	Power, Reach, Strain, CastSpeed, HookSize, CritPower, Line, PerThing, Skewer,
	LootAll, LootOre, LootIce, LootAlloy, LootCrystal, LootLife, ChunkValue, MassGain,
	Magnet, Run, Jump,
	MachineAll, MachOre, MachIce, MachAlloy, MachCrystal, MachLife, MachMass, MachAuto,
	Neighbour, Plots, CrusherBonus,
	MoonSlots, MoonPower,
	Sky, Luck, BigOnes, Showers, LurePower, LureTime,
	StreakMax, StreakGain, TeamBonus, Cooldown, DroneRate, ContractPay,
	Offline, Stardust, ChartCost, StartMass,
	Blast, Fever, FrenzyTime,
	Num
};
constexpr int32 SatNumStats = (int32)ESatStat::Num;

/** One amount per spendable resource. */
USTRUCT()
struct SATURN_API FSatPurse
{
	GENERATED_BODY()

	UPROPERTY() double V[5] = { 0, 0, 0, 0, 0 };

	double& operator[](ESatRes R) { return V[(int32)R]; }
	double operator[](ESatRes R) const { return V[(int32)R]; }

	static FSatPurse Of(ESatRes R, double Amount) { FSatPurse P; P[R] = Amount; return P; }
	static FSatPurse Of(ESatRes A, double AmountA, ESatRes B, double AmountB) { FSatPurse P; P[A] += AmountA; P[B] += AmountB; return P; }

	bool Covers(const FSatPurse& Cost) const { for (int32 i = 0; i < SatNumRes; ++i) if (V[i] < Cost.V[i]) return false; return true; }
	void Add(const FSatPurse& O, double Scale = 1.0) { for (int32 i = 0; i < SatNumRes; ++i) V[i] += O.V[i] * Scale; }
	void Pay(const FSatPurse& Cost) { for (int32 i = 0; i < SatNumRes; ++i) V[i] = FMath::Max(0.0, V[i] - Cost.V[i]); }
	double Sum() const { double S = 0; for (double X : V) S += X; return S; }
	FSatPurse operator*(double S) const { FSatPurse P = *this; for (double& X : P.V) X *= S; return P; }
};

/** A machine standing on the planet. */
USTRUCT()
struct FSatPlaced
{
	GENERATED_BODY()

	UPROPERTY() int32 Id = 0;
	UPROPERTY() uint8 Type = 0;
	UPROPERTY() uint8 HeldBy = 0;          // player slot + 1 while someone carries it
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector(0, 0, 1);
	UPROPERTY() float Yaw = 0.f;

	ESatMachine Machine() const { return (ESatMachine)Type; }
};

/** A haul that was tied up in orbit instead of dropped. */
USTRUCT()
struct FSatMoon
{
	GENERATED_BODY()

	UPROPERTY() uint8 Slot = 0;
	UPROPERTY() uint8 Species = 0;
	UPROPERTY() uint8 Variant = 0;
	UPROPERTY() uint8 Tier = 0;
	UPROPERTY() uint8 Things = 5;          // how many were tied together
	UPROPERTY() float Roll = 1.f;
	UPROPERTY() float Interest = 0.f;      // minutes in orbit
	UPROPERTY() double Since = 0.0;        // shared clock when it was tied up
	UPROPERTY() FVector_NetQuantize10 From = FVector::ZeroVector;
};

USTRUCT()
struct FSatContract
{
	GENERATED_BODY()

	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() uint8 Param = 0;
	UPROPERTY() float Need = 1.f;
	UPROPERTY() float Have = 0.f;
	UPROPERTY() uint8 PayRes = 0;
	UPROPERTY() float PaySeconds = 60.f;   // reward in seconds of catching income
	UPROPERTY() uint8 Pearls = 1;
	UPROPERTY() int32 Serial = 0;
};

USTRUCT()
struct FSatCrater
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector(0, 0, 1);
	UPROPERTY() float Size = 1.f;          // metres
	UPROPERTY() uint8 Class = 0;
	UPROPERTY() double Time = 0.0;
};

/** One playthrough of one sector. Reset by a supernova. */
USTRUCT()
struct SATURN_API FSatRun
{
	GENERATED_BODY()

	UPROPERTY() uint8 Sector = 0;
	UPROPERTY() double Mass = SatStartMass;
	UPROPERTY() double BestMass = SatStartMass;
	UPROPERTY() FSatPurse Purse;
	UPROPERTY() FSatPurse Earned;          // lifetime totals this run, also decides which resources are shown
	UPROPERTY() TArray<uint16> Upgrades;
	UPROPERTY() TArray<uint16> Machines;   // level per machine type, 0 = not unlocked
	UPROPERTY() uint64 Chart = 0;
	UPROPERTY() TArray<uint16> Brightness;  // endless upgrade per finished constellation
	UPROPERTY() TArray<FSatPlaced> Placed;
	UPROPERTY() TArray<FSatMoon> Moons;
	UPROPERTY() TArray<FSatContract> Contracts;
	UPROPERTY() uint8 Lure = 0;
	UPROPERTY() float LureLeft = 0.f;
	UPROPERTY() double Seconds = 0.0;
	UPROPERTY() int32 Catches = 0;         // things brought down
	UPROPERTY() int32 Hauls = 0;
	UPROPERTY() int32 Snaps = 0;           // lines torn
	UPROPERTY() int32 BestHaul = 0;        // most things in one go
	UPROPERTY() int32 NextId = 1;
	UPROPERTY() uint8 WhopperTries = 0;
	UPROPERTY() uint8 Crew = 1;            // players right now: more hands, heavier fish

	void Reset(uint8 InSector);
	int32 Level(ESatUpgrade U) const { return Upgrades.IsValidIndex((int32)U) ? Upgrades[(int32)U] : 0; }
	int32 Level(ESatMachine M) const { return Machines.IsValidIndex((int32)M) ? Machines[(int32)M] : 0; }
	bool HasStar(int32 Node) const { return (Chart >> Node) & 1ull; }
	bool Complete(int32 Constellation) const { return ((Chart >> (Constellation * 8)) & 0xFFull) == 0xFFull; }
	int32 Bright(int32 Constellation) const { return Brightness.IsValidIndex(Constellation) ? Brightness[Constellation] : 0; }
	int32 CountPlaced(ESatMachine M) const;
	/** Order of magnitude of the planet: 0 for 1 t, 11 for 10^14 kg. Decides what drifts past. */
	double Decade() const { return FMath::LogX(10.0, FMath::Max(Mass, 1.0)) - 3.0; }
	int32 Tier() const { return FMath::Max(0, FMath::FloorToInt32(Decade() + 1e-6)); }
};

/** What survives a supernova. */
USTRUCT()
struct SATURN_API FSatMeta
{
	GENERATED_BODY()

	UPROPERTY() double Stardust = 0.0;
	UPROPERTY() double StardustEarned = 0.0;
	UPROPERTY() int32 Pearls = 0;
	UPROPERTY() uint64 Nebula = 0;
	UPROPERTY() TArray<uint16> Caught;     // species * 3 + variant
	UPROPERTY() TArray<uint8> Whoppers;    // times each sector's Whopper was landed
	UPROPERTY() int32 Novas = 0;
	UPROPERTY() uint32 Feats = 0;
	UPROPERTY() uint32 Hats = 1;
	UPROPERTY() double Seconds = 0.0;
	UPROPERTY() int32 TotalCatches = 0;
	UPROPERTY() int32 TotalHauls = 0;
	UPROPERTY() int32 TotalFull = 0;       // full lines or better
	UPROPERTY() int32 TotalGiants = 0;
	UPROPERTY() int32 TotalBombs = 0;
	UPROPERTY() int32 TotalFrenzies = 0;
	UPROPERTY() int32 BestHaul = 0;
	UPROPERTY() int32 TotalContracts = 0;
	UPROPERTY() int32 TotalSquashed = 0;
	UPROPERTY() double HeaviestCatch = 0.0;
	UPROPERTY() uint8 Finished = 0;

	void Reset();
	bool HasPerk(int32 Node) const { return (Nebula >> Node) & 1ull; }
	int32 CaughtCount(int32 Species, int32 Variant) const { const int32 i = Species * SatNumVariants + Variant; return Caught.IsValidIndex(i) ? Caught[i] : 0; }
	int32 CaughtTotal(int32 Species) const { return CaughtCount(Species, 0) + CaughtCount(Species, 1) + CaughtCount(Species, 2); }
	/** Almanac stars of one species, 0..5. */
	/** So many of a kind give it a star in the almanac */
	static constexpr int32 StarAt[5] = { 1, 10, 40, 120, 300 };
	int32 Stars(int32 Species) const;
	int32 StarsTotal() const;
	int32 WhopperCount(int32 Sector) const { return Whoppers.IsValidIndex(Sector) ? Whoppers[Sector] : 0; }
	bool SectorOpen(int32 Sector) const { return Sector == 0 || WhopperCount(Sector - 1) > 0; }
};

/** Everything derived from FSatRun and FSatMeta. Never replicated: every machine computes the same numbers. */
struct SATURN_API FSatStats
{
	double S[SatNumStats];
	uint64 Flags = 0;
	double Rate[5] = { 0, 0, 0, 0, 0 };    // machines, per second
	double MassRate = 0.0;
	TMap<int32, float> MachineBonus;       // placed machine id -> neighbour multiplier
	double AllGains = 1.0;                 // almanac, feats, capstones: already included in the loot stats

	double operator[](ESatStat St) const { return S[(int32)St]; }
	bool Has(ESatFlag F) const { return (Flags >> (int32)F) & 1ull; }
};

/** What a body in the sky is worth, before the catch itself changes it. */
struct FSatBodyWorth
{
	double Mass = 0.0;
	double Heft = 1.0;
	FSatPurse Loot;
	float Radius = 1.f;                    // metres
	int32 Chunks = 10;
};

namespace SatFormat
{
	/** 1234 -> "1.23K", 1e45 -> "1.00e45" */
	SATURN_API FString Number(double V, int32 Digits = 3);
	/** "+12.3K/s" */
	SATURN_API FString Rate(double V);
	/** 1.2e10 -> "12.0 Mt" (tonnes with SI prefixes) */
	SATURN_API FString Mass(double Kg);
	SATURN_API FString Time(double Seconds);
	SATURN_API FString Percent(double Fraction, int32 Digits = 0);
	SATURN_API FString Mult(double V);
}
