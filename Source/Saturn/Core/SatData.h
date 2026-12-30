// All content tables. Balance lives here and in SatRules.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"

struct FSatResDef { const TCHAR* Id; const TCHAR* Name; FColor Colour; };
struct FSatClassDef { const TCHAR* Id; const TCHAR* Name; FColor Colour; ESatRes Main; };

struct FSatSpeciesDef
{
	const TCHAR* Id;
	const TCHAR* Name;
	ESatClass Class;
	uint8 Band;            // 0..4, five tiers each
	ESatKind Kind;
	float Mass, Heft, Value, Size;
	const TCHAR* Blurb;
};

struct FSatMachineDef
{
	const TCHAR* Id;
	const TCHAR* Name;
	int32 Makes;           // ESatRes, or -1
	double Base;           // per second at level 1
	FSatPurse Cost;        // first level
	double Growth;
	float Unlock;          // tenfolds of the first tonne: 0.3 is 2 t, 1 is 10 t
	float Radius;          // metres, footprint
	float Height;
	const TCHAR* Desc;
	const TCHAR* Neighbours;
};

struct FSatUpgradeDef
{
	const TCHAR* Id;
	const TCHAR* Name;
	FSatPurse Cost;
	double Growth;
	int32 Max;
	float Unlock;
	const TCHAR* Desc;
};

struct FSatEffect { ESatStat Stat; double Add; double Mul; };

struct FSatNodeDef
{
	const TCHAR* Name;
	const TCHAR* Desc;
	const TCHAR* Icon;
	FSatPurse Cost;        // star chart
	double Dust = 0.0;     // nebula
	TArray<FSatEffect> Effects;
	uint64 Flags = 0;
	FVector2D Pos = FVector2D::ZeroVector;
	TArray<int32> Parents; // any one of them has to be lit
	float Tier = 0.f;      // when it is expected
};

struct FSatConstellationDef
{
	const TCHAR* Id;
	const TCHAR* Name;
	const TCHAR* Desc;
	FColor Colour;
	FVector2D Centre;
	ESatRes A, B;          // what its stars cost
	const TCHAR* Brighten; // what the endless upgrade does
	TArray<FSatEffect> BrightenEffects;
};

struct FSatPalette
{
	FColor Low, Mid, High, Crater, Accent, Water, Grass, Leaf, Air, Sun, Ambient;
};

struct FSatSectorDef
{
	const TCHAR* Id;
	const TCHAR* Name;
	const TCHAR* Blurb;
	const TCHAR* Rule;     // what is special here
	float Weights[6];      // per ESatClass
	double HeftMul, HeftGrow;   // heft of a plain thing of tier K = 10 * HeftMul * HeftGrow^K * (1 + K)^0.8
	double LootBase, LootGrow;  // loot of a plain thing of tier K = LootBase * LootGrow^K, before any upgrade
	double Grow;           // what a full line adds to the planet, compared with Low Orbit. Later trips are longer and have better upgrades from the start
	double MassMul, LootMul, SpeedMul;
	const TCHAR* WhopperId;
	const TCHAR* WhopperName;
	const TCHAR* WhopperBlurb;
	double WhopperMass;
	double WhopperToughness; // 1 = as hard as its mass suggests
	float WhopperRadius;   // metres
	double Dust;           // extra Stardust the first time
	FSatPalette Palette;
};

struct FSatLureDef { const TCHAR* Id; const TCHAR* Name; const TCHAR* Desc; int32 Class; ESatRes Pay; double Hauls; float Seconds; };
struct FSatRankDef { double Mass; const TCHAR* Name; };
struct FSatHatDef { const TCHAR* Id; const TCHAR* Name; int32 Pearls; const TCHAR* Blurb; };
struct FSatFeatDef { const TCHAR* Name; const TCHAR* Desc; int32 Pearls; };
struct FSatTradeDef { const TCHAR* Id; const TCHAR* Name; const TCHAR* Desc; const TCHAR* Ability; const TCHAR* AbilityDesc; float Cooldown; float Duration; };

/** Whole-tier scaling. A tier is one power of ten in mass. */
namespace SatScale
{
	/** Kilograms one plain thing adds to the planet. */
	inline double Mass(double Tier) { return 11.0 * FMath::Pow(10.0, Tier); }
	/** What a whole haul is expected to pay by then, upgrades included. All prices are written in these. */
	inline double Income(double Tier) { return 14.0 * FMath::Pow(10.0, Tier) * (1.0 + 23.0 * FMath::Max(0.0, Tier) / (FMath::Max(0.0, Tier) + 0.45)); }
}

struct SATURN_API FSatData
{
	static const FSatResDef& Res(ESatRes R);
	static const FSatClassDef& Class(ESatClass C);
	static const FSatSpeciesDef& Species(int32 i);
	static int32 FindSpecies(const TCHAR* Id);
	static const FSatMachineDef& Machine(ESatMachine M);
	static const FSatUpgradeDef& Upgrade(ESatUpgrade U);
	static const FSatNodeDef& Star(int32 i);
	static const FSatNodeDef& Perk(int32 i);
	static const FSatConstellationDef& Constellation(int32 i);
	static const FSatSectorDef& Sector(int32 i);
	static const FSatLureDef& Lure(ESatLure L);
	static const FSatHatDef& Hat(int32 i);
	static const FSatFeatDef& Feat(int32 i);
	static const FSatTradeDef& Trade(ESatTrade T);
	static const TArray<FSatRankDef>& Ranks();
	static int32 RankOf(double Mass);

	static constexpr int32 NumConstellations = SatNumConstellations;
	static constexpr int32 StarsPerConstellation = 8;
	/** Bases that every stat starts from. */
	static double StatBase(ESatStat S);
};
