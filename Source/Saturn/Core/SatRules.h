// The rules of the game as pure functions on plain state. The server applies them, clients use the same code
// for prices and previews.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"
#include "Core/SatData.h"

/** Everything that decides what comes out of a slam. */
struct FSatHaul
{
	FSatPurse Loot;             // plain worth of everything in it
	double Mass = 0.0;
	int32 Things = 0;           // what takes room on the line
	int32 Line = 5;             // how many it holds
	double PerThing = 0.0;      // how much each of them adds to all the others
	double Extra = 0.0;         // shattered crystals
	ESatGrade Grade = ESatGrade::Fine;
	float Whip = 0.f;           // 0..1: how hard it was driven into the ground
	bool bCrusher = false;
	bool bFrenzy = false;
	bool bTogether = false;     // a friend slammed at the same time
	double Streak = 0.0;
	double Scale = 1.0;         // dropped moons pay interest, drones and autocasters pay less
	bool bShakes = true;        // whether it shakes anything out of the machines
	void Add(const FSatBodyWorth& W, double Times = 1.0) { Loot.Add(W.Loot, Times); Mass += W.Mass * Times; }
};

struct FSatReward
{
	FSatPurse Loot;
	double Mass = 0.0;
	double Mul = 1.0;           // what the slam itself did, as shown on the card
};

/** A group of things that drift past together. */
struct FSatShoal
{
	int32 Species = 0;
	int32 Tier = 0;
	int32 Count = 1;
	bool bGiant = false;
	bool bComet = false;
	double Bombs = 0.0;         // share of its members that go off when they are hit
};

struct SATURN_API FSatRules
{
	// ---- derived numbers
	static void Compute(const FSatRun& Run, const FSatMeta& Meta, FSatStats& Out);
	static FSatStats ForTrade(const FSatStats& Shared, ESatTrade Trade);
	static float NeighbourBonus(const FSatRun& Run, const FSatStats& Stats, ESatMachine Type, const FVector& Dir, int32 IgnoreId, double PlanetRadius);
	static double PlanetRadius(double Mass);   // metres
	static int32 Plots(const FSatRun& Run, const FSatStats& Stats);
	static int32 UsedPlots(const FSatRun& Run);

	// ---- the sky
	static int32 PickTier(const FSatRun& Run, const FSatStats& Stats, FRandomStream& Rng);
	static bool ClassSeen(const FSatRun& Run, const FSatMeta& Meta, int32 Class);
	static int32 PickSpecies(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, int32 Tier, FRandomStream& Rng, int32 OnlyClass = -1);
	/** Shoals grow with the line, so that filling it takes about as long as ever */
	static double ShoalSize(const FSatStats& Stats) { return FMath::Clamp(0.72 + Stats[ESatStat::Line] / 26.0, 1.0, 2.2); }
	static FSatShoal PickShoal(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, FRandomStream& Rng, int32 OnlyClass = -1);
	/** How big something looks: as large as its tier compared with the planet it drifts past. Metres. */
	static float Girth(const FSatRun& Run, int32 Species, int32 Tier, float Roll, bool bGiant);
	/** A giant is this many times as tough, and pays this many times as much */
	static constexpr double GiantHeft = 7.0;
	static constexpr double GiantWorth = 16.0;
	static constexpr double CometWorth = 5.0;
	static constexpr double OddWorth = 3.0;
	static ESatVariant PickVariant(const FSatRun& Run, const FSatStats& Stats, FRandomStream& Rng);
	static FSatBodyWorth Worth(const FSatRun& Run, int32 Species, ESatVariant Variant, int32 Tier, float Roll);
	static FString BodyName(int32 Species, ESatVariant Variant, int32 Tier);
	/** One hit takes this share of something's health */
	static double Damage(double Power, double Force, int32 Things, double Heft);

	// ---- slams
	/** What the planet really keeps of a haul. It can only swallow so much at once: a fifth of its own mass, less with a big crew. */
	/** How much heavier a slam makes the planet. Haul: its mass times its multiplier. Gain: everything that says "mass from hauls". */
	static double Swallow(const FSatRun& Run, double Haul, double Gain);
	/** How far a run has come, 0 to about 11, whatever the sector */
	static double Progress(const FSatRun& Run) { return FMath::Clamp(Run.Decade() / ChartStretch(Run), 0.0, 11.0); }
	static double CrewHeft(const FSatRun& Run) { return 1.0 + CrewTough * (FMath::Max<int32>(1, Run.Crew) - 1); }
	/** With every friend things get this much heavier, and a haul adds 1 / crew ^ CrewMass of what it would add alone */
	static double CrewTough;
	static double CrewMass;
	/** Heft of a plain thing of a tier, fractions allowed: a swing with this much power knocks it loose. */
	static double Heft(const FSatRun& Run, double Tier) { const FSatSectorDef& S = FSatData::Sector(Run.Sector); return 10.0 * S.HeftMul * FMath::Pow(S.HeftGrow, Tier) * FMath::Pow(1.0 + FMath::Max(0.0, Tier), 0.8) * CrewHeft(Run); }
	static FSatReward Reward(const FSatRun& Run, const FSatStats& Stats, const FSatHaul& Haul);
	/** What a full line pays right now: the yardstick for contracts, sheep and lures. */
	static FSatPurse TypicalHaul(const FSatRun& Run, const FSatStats& Stats);

	// ---- shop
	static FSatPurse UpgradeCost(const FSatRun& Run, ESatUpgrade U, int32 Levels);
	static int32 UpgradeAffordable(const FSatRun& Run, ESatUpgrade U, int32 Limit = 1000);
	static bool BuyUpgrade(FSatRun& Run, ESatUpgrade U, int32 Levels);
	static bool UpgradeUnlocked(const FSatRun& Run, ESatUpgrade U);
	/** Mass at which something unlocks */
	static double UnlockMass(float Tenfolds) { return SatStartMass * FMath::Pow(10.0, (double)Tenfolds); }

	static bool MachineUnlocked(const FSatRun& Run, const FSatMeta& Meta, ESatMachine M);
	static FSatPurse MachineCost(const FSatRun& Run, ESatMachine M, int32 Levels);
	static int32 MachineAffordable(const FSatRun& Run, ESatMachine M, int32 Limit = 1000);
	static bool BuyMachineLevels(FSatRun& Run, ESatMachine M, int32 Levels);
	/** Every slam shakes the planet: it also brings this many seconds of what the machines make, times whatever the slam was worth. */
	static constexpr double ShakeSeconds = 1.2;
	/** How much better a machine gets with its level: level 1 is 1. */
	static double MachineOutput(ESatMachine M, int32 Level);
	/** What one standing machine makes per second, for the ones that make something you can spend. */
	static double MachineRate(const FSatRun& Run, const FSatStats& Stats, const FSatPlaced& P);
	/** Price for standing one more copy on the planet. */
	static FSatPurse PlaceCost(const FSatRun& Run, ESatMachine M);
	static bool CanPlace(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, ESatMachine M, FString* Why = nullptr);
	/** True when nothing is in the way. IgnoreId is the machine being moved. */
	static bool SpotFree(const FSatRun& Run, ESatMachine M, const FVector& Dir, int32 IgnoreId, double PlanetRadius);
	static int32 Place(FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, ESatMachine M, const FVector& Dir, float Yaw);
	static bool Scrap(FSatRun& Run, int32 Id);

	/** Mass that opens the machines, the star chart and the contracts */
	static constexpr double BuildMass = 2000.0;
	static constexpr double ChartMass = 4000.0;
	static constexpr double ContractMass = 8000.0;
	static bool ChartOpen(const FSatRun& Run, const FSatMeta& Meta);
	static bool StarReachable(const FSatRun& Run, int32 Node);
	/** The chart is stretched over the whole sector: the same star costs more where the Whopper is bigger. */
	static double ChartStretch(const FSatRun& Run);
	/** Loot of one plain thing of this tier before any upgrade */
	static double Value(const FSatRun& Run, double Tier);
	static FSatPurse StarCost(const FSatRun& Run, const FSatStats& Stats, int32 Node);
	static bool BuyStar(FSatRun& Run, const FSatStats& Stats, int32 Node);
	static FSatPurse BrightenCost(const FSatRun& Run, const FSatStats& Stats, int32 Constellation);
	static bool Brighten(FSatRun& Run, const FSatStats& Stats, int32 Constellation);

	static bool PerkReachable(const FSatMeta& Meta, int32 Node);
	static bool BuyPerk(FSatMeta& Meta, int32 Node);

	static FSatPurse LureCost(const FSatRun& Run, const FSatStats& Stats, ESatLure L);
	static float LureSeconds(const FSatStats& Stats, ESatLure L);

	// ---- moons
	static int32 Berths(const FSatStats& Stats);
	/** Multiplier such as 1.35 and what it applies to. */
	static double MoonPower(const FSatMoon& Moon, const FSatStats& Stats);
	static FString MoonText(const FSatMoon& Moon, const FSatStats& Stats);

	// ---- contracts
	static FSatContract NewContract(const FSatRun& Run, const FSatStats& Stats, int32 Players, FRandomStream& Rng);
	static FString ContractText(const FSatContract& C);
	static FSatPurse ContractPay(const FSatRun& Run, const FSatStats& Stats, const FSatContract& C);

	// ---- whopper and supernova
	static double WhopperNeeds(const FSatRun& Run) { return FSatData::Sector(Run.Sector).WhopperMass * 0.25; }
	static bool WhopperReady(const FSatRun& Run) { return Run.Mass >= WhopperNeeds(Run); }
	static double WhopperHeft(const FSatRun& Run, int32 Players);
	static double NovaDust(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, bool bWhopper);
	static bool NovaPossible(const FSatRun& Run) { return Run.Mass >= 1e11; }
	/** Pays out the Stardust and writes the run into the books. The run itself stays until BeginRun. */
	static double PayNova(const FSatRun& Run, FSatMeta& Meta, const FSatStats& Stats, bool bWhopper);
	/** Pays out, wipes the run and prepares the next one. */
	static double Supernova(FSatRun& Run, FSatMeta& Meta, const FSatStats& Stats, int32 NextSector, bool bWhopper);
	static void BeginRun(FSatRun& Run, const FSatMeta& Meta, int32 Sector);

	/** Earnings for time spent away. Adds them and returns what was added. */
	static FSatPurse OfflineGains(FSatRun& Run, const FSatStats& Stats, double Seconds, double& OutMass);
};
