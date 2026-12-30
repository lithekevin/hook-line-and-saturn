#include "Core/SatRules.h"

#include "Core/SatSwing.h"

namespace
{
	double Steps(int32 Level, double PerStep, int32 Every = 25) { return FMath::Pow(PerStep, (double)(Level / Every)); }

	/** Price of Levels levels starting at Level when each costs Growth times the last. */
	double Series(double Growth, int32 Level, int32 Levels)
	{
		if (Growth <= 1.0 + 1e-9) return (double)Levels;
		return FMath::Pow(Growth, (double)Level) * (FMath::Pow(Growth, (double)Levels) - 1.0) / (Growth - 1.0);
	}

	/** How many levels a purse can pay for. */
	int32 Affordable(const FSatPurse& Purse, const FSatPurse& First, double Growth, int32 Level, int32 Limit)
	{
		double Best = Limit;
		const double Scale = FMath::Pow(Growth, (double)Level);
		for (int32 i = 0; i < SatNumRes; ++i)
		{
			if (First.V[i] <= 0.0) continue;
			const double N = FMath::LogX(Growth, 1.0 + Purse.V[i] * (Growth - 1.0) / (First.V[i] * Scale));
			Best = FMath::Min(Best, FMath::FloorToDouble(N + 1e-9));
		}
		return FMath::Clamp((int32)Best, 0, Limit);
	}

	const ESatStat LootStat[SatNumRes] = { ESatStat::LootOre, ESatStat::LootIce, ESatStat::LootAlloy, ESatStat::LootCrystal, ESatStat::LootLife };
	const ESatStat MachStat[SatNumRes] = { ESatStat::MachOre, ESatStat::MachIce, ESatStat::MachAlloy, ESatStat::MachCrystal, ESatStat::MachLife };
}

// ---------------------------------------------------------------- derived numbers

void FSatRules::Compute(const FSatRun& Run, const FSatMeta& Meta, FSatStats& Out)
{
	double Add[SatNumStats] = {};
	double Mul[SatNumStats];
	for (double& M : Mul) M = 1.0;
	uint64 Flags = 0;
	auto M = [&Mul](ESatStat St, double V) { Mul[(int32)St] *= V; };
	auto A = [&Add](ESatStat St, double V) { Add[(int32)St] += V; };
	auto Take = [&](const FSatNodeDef& N)
	{
		for (const FSatEffect& E : N.Effects) { Add[(int32)E.Stat] += E.Add; Mul[(int32)E.Stat] *= E.Mul; }
		Flags |= N.Flags;
	};

	// workshop
	const int32 Rod = Run.Level(ESatUpgrade::Rod), Line = Run.Level(ESatUpgrade::Line), Hook = Run.Level(ESatUpgrade::Hook);
	const int32 Sack = Run.Level(ESatUpgrade::Sack), Ballast = Run.Level(ESatUpgrade::Ballast), Boots = Run.Level(ESatUpgrade::Boots);
	M(ESatStat::Power, FMath::Pow(1.14, (double)Rod) * Steps(Rod, 1.5));
	A(ESatStat::Line, Line);
	A(ESatStat::Reach, 1.0 * Line);
	M(ESatStat::CastSpeed, 1.0 + 0.06 * Hook);
	M(ESatStat::HookSize, 1.0 + 0.07 * Hook);
	M(ESatStat::CritPower, 1.0 + 0.05 * Hook);
	A(ESatStat::Magnet, 0.8 * Run.Level(ESatUpgrade::Magnet));
	M(ESatStat::Run, 1.0 + 0.04 * Boots);
	M(ESatStat::Jump, 1.0 + 0.05 * Boots);
	M(ESatStat::LootAll, FMath::Pow(1.10, (double)Sack));
	M(ESatStat::MassGain, 1.0 + 0.04 * Ballast);

	// stars and perks
	for (int32 i = 0; i < SatNumChart; ++i) if (Run.HasStar(i)) Take(FSatData::Star(i));
	for (int32 c = 0; c < SatNumConstellations; ++c)
		if (const int32 B = Run.Bright(c))
			for (const FSatEffect& E : FSatData::Constellation(c).BrightenEffects) Mul[(int32)E.Stat] *= FMath::Pow(E.Mul, (double)B);
	for (int32 i = 0; i < SatNumNebula; ++i) if (Meta.HasPerk(i)) Take(FSatData::Perk(i));

	// almanac and feats
	double All = 1.0 + 0.02 * Meta.StarsTotal() + 0.01 * FMath::CountBits64((uint64)Meta.Feats);
	for (int32 i = 0; i < SatNumSpecies; ++i)
	{
		if (Meta.CaughtCount(i, 1) > 0) All += 0.03;
		if (Meta.CaughtCount(i, 2) > 0) All += 0.08;
	}
	M(ESatStat::LootAll, All);
	Out.AllGains = All;

	auto Has = [&Flags](ESatFlag F) { return (Flags >> (int32)F) & 1ull; };

	// open features
	if (Run.BestMass >= BuildMass || Meta.Novas > 0) Flags |= 1ull << (int32)ESatFlag::Build;
	if (ChartOpen(Run, Meta)) Flags |= 1ull << (int32)ESatFlag::Chart;
	if (Run.BestMass >= ContractMass || Meta.Novas > 0) Flags |= 1ull << (int32)ESatFlag::Contracts;

	// moons need MoonPower first
	{
		const double Power = (FSatData::StatBase(ESatStat::MoonPower) + Add[(int32)ESatStat::MoonPower]) * Mul[(int32)ESatStat::MoonPower];
		FSatStats Tmp;
		Tmp.S[(int32)ESatStat::MoonPower] = Power;
		// moons of one kind add up, different kinds multiply: variety pays
		double Sum[SatNumClasses] = {};
		for (const FSatMoon& Moon : Run.Moons) Sum[(int32)FSatData::Species(Moon.Species).Class] += MoonPower(Moon, Tmp) - 1.0;
		auto Of = [&Sum](ESatClass C) { return 1.0 + Sum[(int32)C]; };
		M(ESatStat::MassGain, Of(ESatClass::Rock));
		M(ESatStat::LootIce, Of(ESatClass::Ice)); M(ESatStat::LootCrystal, Of(ESatClass::Ice));
		M(ESatStat::Power, Of(ESatClass::Metal));
		M(ESatStat::LootAll, Of(ESatClass::Crystal));
		M(ESatStat::MachineAll, Of(ESatClass::Life));
		M(ESatStat::Luck, Of(ESatClass::Weird)); M(ESatStat::Fever, Of(ESatClass::Weird));
		if (Has(ESatFlag::TidalPull)) M(ESatStat::Power, FMath::Pow(1.15, (double)Run.Moons.Num()));
		const int32 Slots = (int32)(FSatData::StatBase(ESatStat::MoonSlots) + Add[(int32)ESatStat::MoonSlots]);
		if (Has(ESatFlag::FullHouse) && Slots > 0 && Run.Moons.Num() >= Slots) { M(ESatStat::LootAll, 2.0); M(ESatStat::MassGain, 1.25); }
	}

	if (Has(ESatFlag::OldGrowth)) M(ESatStat::LootAll, FMath::Pow(1.06, FMath::LogX(10.0, FMath::Max(1.0, Run.Earned[ESatRes::Life]))));

	// machines
	{
		uint32 Kinds = 0;
		int32 Greenhouses = 0;
		for (const FSatPlaced& P : Run.Placed)
		{
			if (P.Machine() == ESatMachine::Lighthouse) continue;
			Kinds |= 1u << P.Type;
			if (P.Machine() == ESatMachine::Greenhouse) ++Greenhouses;
		}
		if (Has(ESatFlag::AssemblyLine)) M(ESatStat::MachineAll, 1.0 + 0.08 * FMath::CountBits64((uint64)Kinds));
		if (Has(ESatFlag::Photosynthesis)) M(ESatStat::MachineAll, 1.0 + 0.06 * Greenhouses);
		if (Has(ESatFlag::PerpetualMotion))
		{
			int32 Levels = 0;
			for (int32 m = 1; m < SatNumMachines; ++m) Levels += Run.Level((ESatMachine)m);
			M(ESatStat::MachineAll, 1.0 + 0.002 * Levels);
		}
	}

	for (int32 i = 0; i < SatNumStats; ++i) Out.S[i] = (FSatData::StatBase((ESatStat)i) + Add[i]) * Mul[i];
	Out.Flags = Flags;

	// production
	for (double& R : Out.Rate) R = 0.0;
	Out.MassRate = 0.0;
	Out.MachineBonus.Reset();
	const double Radius = PlanetRadius(Run.Mass);
	for (const FSatPlaced& P : Run.Placed)
	{
		const ESatMachine Type = P.Machine();
		if (Type == ESatMachine::Lighthouse) continue;
		const float Bonus = P.HeldBy ? 0.f : NeighbourBonus(Run, Out, Type, P.Dir, P.Id, Radius);
		Out.MachineBonus.Add(P.Id, Bonus);
		const int32 Level = Run.Level(Type);
		if (Level <= 0) continue;
		const FSatMachineDef& D = FSatData::Machine(Type);
		if (D.Makes >= 0) Out.Rate[D.Makes] += MachineRate(Run, Out, P);
		else if (Type == ESatMachine::Press)
			// a share of the planet every second: useful at any size, never the main thing
			Out.MassRate += Run.Mass * 0.0004 * MachineOutput(Type, Level) * Bonus * Out[ESatStat::MachMass];
	}
	Out.MassRate = FMath::Min(Out.MassRate, Run.Mass * 0.0025);
}

double FSatRules::MachineRate(const FSatRun& Run, const FSatStats& Stats, const FSatPlaced& P)
{
	const ESatMachine Type = P.Machine();
	const FSatMachineDef& D = FSatData::Machine(Type);
	const int32 Level = Run.Level(Type);
	if (D.Makes < 0 || Level <= 0 || P.HeldBy) return 0.0;
	// a bigger planet gives every machine more to work with
	const double Global = Stats[ESatStat::MachineAll] * Stats[ESatStat::LootAll] * FSatData::Sector(Run.Sector).LootMul * Value(Run, FMath::Max(0.0, Run.Decade() - 0.35));
	return D.Base * MachineOutput(Type, Level) * Stats.MachineBonus.FindRef(P.Id) * Global * Stats[MachStat[D.Makes]];
}

FSatStats FSatRules::ForTrade(const FSatStats& Shared, ESatTrade Trade)
{
	FSatStats P = Shared;
	auto M = [&P](ESatStat St, double V) { P.S[(int32)St] *= V; };
	switch (Trade)
	{
	case ESatTrade::Angler: M(ESatStat::Power, 1.6); P.S[(int32)ESatStat::Line] += 2.0; break;
	case ESatTrade::Magpie: M(ESatStat::Run, 1.2); M(ESatStat::ChunkValue, 1.3); break;
	case ESatTrade::Stargazer: M(ESatStat::Fever, 1.3); break;
	default: break;
	}
	return P;
}

double FSatRules::PlanetRadius(double Mass)
{
	return 14.0 + 5.5 * FMath::Max(0.0, FMath::LogX(10.0, FMath::Max(Mass, 1.0)) - 3.0);
}

float FSatRules::NeighbourBonus(const FSatRun& Run, const FSatStats& Stats, ESatMachine Type, const FVector& Dir, int32 IgnoreId, double Radius)
{
	double Plus = 0.0;
	double Times = 1.0;
	uint32 Kinds = 0;
	for (const FSatPlaced& O : Run.Placed)
	{
		if (O.Id == IgnoreId || O.HeldBy) continue;
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, FVector(O.Dir).GetSafeNormal()), -1.0, 1.0));
		const double Dist = Angle * Radius;
		const ESatMachine T = O.Machine();
		if (Type == ESatMachine::Autocaster && T == ESatMachine::Autocaster && Dist < 20.0) Times = 0.5;
		if (Dist > 9.0 || T == ESatMachine::Lighthouse) continue;
		Kinds |= 1u << (int32)T;
		switch (Type)
		{
		case ESatMachine::Drill: if (T == ESatMachine::Drill || T == ESatMachine::Crusher) Plus += 0.30; break;
		case ESatMachine::Scrapper: if (T == ESatMachine::Drill) Plus += 0.40; break;
		case ESatMachine::Condenser: if (T == ESatMachine::Greenhouse) Plus += 0.40; if (T == ESatMachine::Kiln) Times = 0.5; break;
		case ESatMachine::Kiln: if (T == ESatMachine::Drill || T == ESatMachine::Scrapper) Plus += 0.40; break;
		case ESatMachine::Greenhouse: if (T == ESatMachine::Condenser) Plus += 0.50; if (T == ESatMachine::Kiln || T == ESatMachine::Press) Times = 0.5; break;
		default: break;
		}
	}
	if (Type == ESatMachine::Press) Plus += 0.20 * FMath::CountBits64((uint64)(Kinds & ~(1u << (int32)ESatMachine::Press)));
	return (float)((1.0 + Plus * Stats[ESatStat::Neighbour]) * Times);
}

int32 FSatRules::Plots(const FSatRun& Run, const FSatStats& Stats)
{
	return (int32)(Stats[ESatStat::Plots] + 0.5) + FMath::FloorToInt32(0.8 * Run.Tier());
}

int32 FSatRules::UsedPlots(const FSatRun& Run)
{
	int32 N = 0;
	for (const FSatPlaced& P : Run.Placed) if (P.Machine() != ESatMachine::Lighthouse) ++N;
	return N;
}

// ---------------------------------------------------------------- the sky

int32 FSatRules::PickTier(const FSatRun& Run, const FSatStats& Stats, FRandomStream& Rng)
{
	const double D = FMath::Max(0.0, Run.Decade());
	const int32 K = (int32)D;
	const double Frac = D - K;
	double Big = Stats[ESatStat::BigOnes];
	if ((ESatLure)Run.Lure == ESatLure::Whistle) Big *= 1.0 + Stats[ESatStat::LurePower];
	// small fry fades out as the planet grows, the next size up fades in
	const double W[3] = { K >= 1 ? 0.34 - 0.26 * Frac : 0.0, 0.52, (0.07 + 0.36 * Frac) * (0.7 + 0.3 * Big) };
	double Roll = Rng.FRand() * (W[0] + W[1] + W[2]);
	for (int32 i = 0; i < 3; ++i)
	{
		if (Roll < W[i]) return FMath::Clamp(K - 1 + i, 0, 27);
		Roll -= W[i];
	}
	return K;
}

bool FSatRules::ClassSeen(const FSatRun& Run, const FSatMeta& Meta, int32 Class)
{
	// new kinds of things turn up one after the other in the first two minutes of the very first run
	static const double From[SatNumClasses] = { 0.0, 1150.0, 0.0, 2400.0, 1600.0, 1350.0 };
	return Meta.Novas > 0 || Run.BestMass >= From[FMath::Clamp(Class, 0, SatNumClasses - 1)];
}

int32 FSatRules::PickSpecies(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, int32 Tier, FRandomStream& Rng, int32 OnlyClass)
{
	const FSatSectorDef& Sector = FSatData::Sector(Run.Sector);
	const FSatLureDef& Lure = FSatData::Lure((ESatLure)Run.Lure);
	int32 Class = OnlyClass;
	if (Class < 0)
	{
		double W[SatNumClasses], Total = 0;
		for (int32 c = 0; c < SatNumClasses; ++c)
		{
			W[c] = ClassSeen(Run, Meta, c) ? Sector.Weights[c] : 0.0;
			if (Lure.Class == c) W[c] *= 1.0 + 3.0 * Stats[ESatStat::LurePower];
			Total += W[c];
		}
		double Roll = Rng.FRand() * Total;
		Class = 0;
		while (Class < SatNumClasses - 1 && Roll >= W[Class]) { Roll -= W[Class]; ++Class; }
	}
	int32 Band = FMath::Clamp(Tier / 5, 0, 4);
	if (Band > 0 && Rng.FRand() < 0.2) --Band;   // an enormous boot is still a boot
	TArray<int32, TInlineAllocator<8>> Pool;
	for (int32 i = 0; i < SatNumSpecies; ++i)
	{
		const FSatSpeciesDef& S = FSatData::Species(i);
		if ((int32)S.Class == Class && S.Band == Band) Pool.Add(i);
	}
	return Pool.Num() ? Pool[Rng.RandRange(0, Pool.Num() - 1)] : 0;
}

FSatShoal FSatRules::PickShoal(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, FRandomStream& Rng, int32 OnlyClass)
{
	FSatShoal S;
	const double Big = Stats[ESatStat::BigOnes] * ((ESatLure)Run.Lure == ESatLure::Whistle ? 3.0 * Stats[ESatStat::LurePower] : 1.0);
	S.Tier = PickTier(Run, Stats, Rng);
	const bool bEarly = Meta.Novas == 0 && Run.BestMass < 1500.0;
	const double Roll = Rng.FRand();
	const double Giant = bEarly ? 0.0 : FMath::Min(0.35, 0.085 * Big), Comet = Meta.Novas == 0 && Run.BestMass < 3000.0 ? 0.0 : 0.07;
	if (OnlyClass < 0 && Roll < Giant)
	{
		S.bGiant = true;
		S.Tier = FMath::Max(0, (int32)FMath::Max(0.0, Run.Decade()));
		// a giant boot, a giant whale, a giant rock: not a giant bomb
		do S.Species = PickSpecies(Run, Meta, Stats, S.Tier, Rng); while (FSatData::Species(S.Species).Kind == ESatKind::Bomb);
		return S;
	}
	if (OnlyClass < 0 && Roll < Giant + Comet)
	{
		S.bComet = true;
		S.Species = PickSpecies(Run, Meta, Stats, S.Tier, Rng, (int32)ESatClass::Ice);
		return S;
	}
	S.Species = PickSpecies(Run, Meta, Stats, S.Tier, Rng, OnlyClass);
	const FSatSpeciesDef& D = FSatData::Species(S.Species);
	switch (D.Class)
	{
	case ESatClass::Rock: S.Count = Rng.RandRange(8, 13); break;
	case ESatClass::Ice: S.Count = Rng.RandRange(6, 9); break;
	case ESatClass::Metal: S.Count = Rng.RandRange(6, 10); S.Bombs = bEarly ? 0.0 : Stats.Has(ESatFlag::ChainBlast) ? 0.24 : 0.13; break;
	case ESatClass::Crystal: S.Count = Rng.RandRange(4, 7); break;
	case ESatClass::Life: S.Count = Rng.RandRange(8, 14); break;
	default: S.Count = Rng.RandRange(1, 2); break;
	}
	if (D.Class != ESatClass::Weird) S.Count = FMath::RoundToInt32(S.Count * ShoalSize(Stats));
	if (D.Kind == ESatKind::Bomb) { S.Count = Rng.RandRange(1, 2); S.Bombs = 1.0; }
	return S;
}

float FSatRules::Girth(const FSatRun& Run, int32 Species, int32 Tier, float Roll, bool bGiant)
{
	const double Room = 1.0 + 0.011 * FMath::Max(0.0, PlanetRadius(Run.Mass) - 14.0);
	const double Above = FMath::Clamp(Tier + 0.45 - FMath::Max(0.0, Run.Decade()), -2.0, 2.5);
	return (float)(1.02 * Room * FMath::Pow(1.36, Above) * FMath::Pow((double)Roll, 0.3333) * FSatData::Species(Species).Size * (bGiant ? 3.1 : 1.0));
}

ESatVariant FSatRules::PickVariant(const FSatRun& Run, const FSatStats& Stats, FRandomStream& Rng)
{
	double Gold = Stats[ESatStat::Luck];
	if ((ESatLure)Run.Lure == ESatLure::Clover) Gold *= 1.0 + 4.0 * Stats[ESatStat::LurePower];
	const double Cosmic = Gold / 14.0 * (Stats.Has(ESatFlag::GoldenShoals) ? 4.0 : 1.0);
	const double Roll = Rng.FRand();
	if (Roll < FMath::Min(0.10, Cosmic)) return ESatVariant::Cosmic;
	return Roll < FMath::Min(0.5, Cosmic + Gold) ? ESatVariant::Golden : ESatVariant::Normal;
}

FSatBodyWorth FSatRules::Worth(const FSatRun& Run, int32 Species, ESatVariant Variant, int32 Tier, float Roll)
{
	const FSatSpeciesDef& S = FSatData::Species(Species);
	const FSatSectorDef& Sector = FSatData::Sector(Run.Sector);
	FSatBodyWorth W;
	W.Mass = SatScale::Mass(Tier) * Roll * S.Mass * Sector.MassMul;
	W.Heft = Heft(Run, Tier) * FMath::Pow((double)Roll, 0.6) * S.Heft;
	const double VariantMul = Variant == ESatVariant::Golden ? 10.0 : Variant == ESatVariant::Cosmic ? 40.0 : 1.0;
	double Total = Value(Run, Tier) * FMath::Pow((double)Roll, 0.7) * S.Value * Sector.LootMul * VariantMul;
	if (Run.Sector == 2 && S.Class == ESatClass::Life) Total *= 2.0;
	switch (S.Class)
	{
	case ESatClass::Rock: W.Loot[ESatRes::Ore] = Total * 0.9; W.Loot[ESatRes::Alloy] = Total * 0.1; break;
	case ESatClass::Ice: W.Loot[ESatRes::Ice] = Total * 0.75; W.Loot[ESatRes::Ore] = Total * 0.25; break;
	case ESatClass::Metal: W.Loot[ESatRes::Alloy] = Total * 0.7; W.Loot[ESatRes::Ore] = Total * 0.3; break;
	case ESatClass::Crystal: W.Loot[ESatRes::Crystal] = Total * 0.7; W.Loot[ESatRes::Ore] = Total * 0.3; break;
	case ESatClass::Life: W.Loot[ESatRes::Life] = Total * 0.75; W.Loot[ESatRes::Ice] = Total * 0.25; break;
	default: for (int32 i = 0; i < SatNumRes; ++i) W.Loot.V[i] = Total * 0.25; break;
	}
	W.Radius = Girth(Run, Species, Tier, Roll, false);
	return W;
}

FString FSatRules::BodyName(int32 Species, ESatVariant Variant, int32 Tier)
{
	const FSatSpeciesDef& S = FSatData::Species(Species);
	FString N = S.Name;
	if (Tier / 5 > S.Band) N = TEXT("Enormous ") + N;
	if (Variant == ESatVariant::Golden) N = TEXT("Golden ") + N;
	if (Variant == ESatVariant::Cosmic) N = TEXT("Cosmic ") + N;
	return N;
}

double FSatRules::Damage(double Power, double Force, int32 Things, double Heft) { return Power * Force * SatSwing::Weight(Things) / FMath::Max(Heft, 1e-9); }

// ---------------------------------------------------------------- slams

double FSatRules::CrewTough = 0.3;
double FSatRules::CrewMass = 0.9;

double FSatRules::Swallow(const FSatRun& Run, double Haul, double Gain)
{
	const double M = FMath::Max(Run.Mass, 1.0);
	// An ordinary full line adds about an eighth of the planet. A poor haul counts for what it is, what goes beyond counts as its square root.
	// What is ordinary grows with the upgrades that people have by then.
	const double P = Progress(Run);
	const double X = Haul / M / (0.22 + 0.19 * P * P);   // 1 is what an ordinary full line weighs at that point
	const double G = 0.16 * FSatData::Sector(Run.Sector).Grow * FMath::Pow(0.963, P) * Gain * (X < 1.0 ? X : FMath::Sqrt(X)) / FMath::Pow((double)FMath::Max<int32>(1, Run.Crew), CrewMass);
	return M * G / (1.0 + G / 1.5);
}

FSatReward FSatRules::Reward(const FSatRun& Run, const FSatStats& Stats, const FSatHaul& H)
{
	FSatReward Out;
	Out.Mul = SatSwing::Chain(H.Things, H.PerThing, H.Extra) * SatSwing::GradeMul(H.Grade) * (1.0 + SatSwing::WhipBonus * H.Whip);
	if (H.bFrenzy) Out.Mul *= 2.0;
	if (H.bTogether) Out.Mul *= 1.0 + Stats[ESatStat::TeamBonus];
	Out.Mul *= (1.0 + 0.02 * H.Streak) * H.Scale;
	Out.Mass = Swallow(Run, H.Mass * Out.Mul, Stats[ESatStat::MassGain]);
	if (H.bCrusher) Out.Mul *= Stats[ESatStat::CrusherBonus] + 0.04 * FMath::Max(0, Run.Level(ESatMachine::Crusher) - 1);
	double Sum = 0.0;
	for (double V : H.Loot.V) Sum += V;
	for (int32 i = 0; i < SatNumRes; ++i)
	{
		Out.Loot.V[i] = H.Loot.V[i] * Out.Mul * Stats[ESatStat::LootAll] * Stats[LootStat[i]] * Stats[ESatStat::ChunkValue];
		if (H.bShakes && Sum > 0.0 && H.Loot.V[i] > 0.0) Out.Loot.V[i] += Stats.Rate[i] * ShakeSeconds * FMath::Sqrt(FMath::Max(0.0, Out.Mul));
	}
	return Out;
}

FSatPurse FSatRules::TypicalHaul(const FSatRun& Run, const FSatStats& Stats)
{
	FSatPurse P;
	const int32 N = FMath::RoundToInt32(Stats[ESatStat::Line]);
	const double Things = N * SatSwing::Chain(N, Stats[ESatStat::PerThing], 0.0) * SatSwing::GradeMul(ESatGrade::Full);
	const double Base = Value(Run, FMath::Max(0.0, Run.Decade() - 0.35)) * Things * FSatData::Sector(Run.Sector).LootMul * Stats[ESatStat::LootAll] * Stats[ESatStat::ChunkValue];
	for (int32 i = 0; i < SatNumRes; ++i) P.V[i] = Base * 0.6 * Stats[LootStat[i]];
	return P;
}

// ---------------------------------------------------------------- workshop

FSatPurse FSatRules::UpgradeCost(const FSatRun& Run, ESatUpgrade U, int32 Levels)
{
	const FSatUpgradeDef& D = FSatData::Upgrade(U);
	return D.Cost * Series(D.Growth, Run.Level(U), Levels);
}

int32 FSatRules::UpgradeAffordable(const FSatRun& Run, ESatUpgrade U, int32 Limit)
{
	const FSatUpgradeDef& D = FSatData::Upgrade(U);
	return Affordable(Run.Purse, D.Cost, D.Growth, Run.Level(U), FMath::Min(Limit, D.Max - Run.Level(U)));
}

bool FSatRules::UpgradeUnlocked(const FSatRun& Run, ESatUpgrade U)
{
	const FSatUpgradeDef& D = FSatData::Upgrade(U);
	if (Run.Level(U) > 0) return true;
	if (Run.BestMass < UnlockMass(D.Unlock) * 0.9999) return false;
	for (int32 i = 0; i < SatNumRes; ++i) if (D.Cost.V[i] > 0 && Run.Earned.V[i] <= 0) return false;
	return true;
}

bool FSatRules::BuyUpgrade(FSatRun& Run, ESatUpgrade U, int32 Levels)
{
	const FSatUpgradeDef& D = FSatData::Upgrade(U);
	if (Levels <= 0 || Run.Level(U) + Levels > D.Max || !UpgradeUnlocked(Run, U)) return false;
	const FSatPurse Cost = UpgradeCost(Run, U, Levels);
	if (!Run.Purse.Covers(Cost)) return false;
	Run.Purse.Pay(Cost);
	Run.Upgrades[(int32)U] += (uint16)Levels;
	return true;
}

// ---------------------------------------------------------------- machines

bool FSatRules::MachineUnlocked(const FSatRun& Run, const FSatMeta& Meta, ESatMachine M)
{
	if (Run.Level(M) > 0) return true;
	if (M == ESatMachine::Autocaster && Meta.HasPerk(30)) return true;
	const FSatMachineDef& D = FSatData::Machine(M);
	if (Run.BestMass < UnlockMass(D.Unlock) * 0.9999) return false;
	for (int32 i = 0; i < SatNumRes; ++i) if (D.Cost.V[i] > 0 && Run.Earned.V[i] <= 0) return false;
	return true;
}

FSatPurse FSatRules::MachineCost(const FSatRun& Run, ESatMachine M, int32 Levels)
{
	const FSatMachineDef& D = FSatData::Machine(M);
	return D.Cost * Series(D.Growth, Run.Level(M), Levels);
}

int32 FSatRules::MachineAffordable(const FSatRun& Run, ESatMachine M, int32 Limit)
{
	const FSatMachineDef& D = FSatData::Machine(M);
	return Affordable(Run.Purse, D.Cost, D.Growth, Run.Level(M), Limit);
}

bool FSatRules::BuyMachineLevels(FSatRun& Run, ESatMachine M, int32 Levels)
{
	if (M == ESatMachine::Lighthouse || Levels <= 0 || Run.Level(M) <= 0) return false;
	const FSatPurse Cost = MachineCost(Run, M, Levels);
	if (!Run.Purse.Covers(Cost)) return false;
	Run.Purse.Pay(Cost);
	Run.Machines[(int32)M] += (uint16)Levels;
	return true;
}

double FSatRules::MachineOutput(ESatMachine M, int32 Level)
{
	if (Level <= 0) return 0.0;
	if (M == ESatMachine::Press) return (1.0 + 0.12 * (Level - 1)) * Steps(Level, 1.25);
	return (1.0 + 0.06 * (Level - 1)) * Steps(Level, 1.1);
}

FSatPurse FSatRules::PlaceCost(const FSatRun& Run, ESatMachine M)
{
	const int32 Copies = Run.CountPlaced(M);
	const FSatMachineDef& D = FSatData::Machine(M);
	if (Run.Level(M) == 0) return D.Cost;
	if (Copies == 0) return FSatPurse();
	return D.Cost * FMath::Pow(13.0, (double)Copies);
}

bool FSatRules::CanPlace(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, ESatMachine M, FString* Why)
{
	auto No = [Why](const TCHAR* T) { if (Why) *Why = T; return false; };
	if (M == ESatMachine::Lighthouse) return No(TEXT("There is only one lighthouse"));
	if (!MachineUnlocked(Run, Meta, M)) return No(TEXT("Your planet is too small for this one"));
	if (UsedPlots(Run) >= Plots(Run, Stats)) return No(TEXT("No free plot. Grow, or light Elbow Room"));
	if (!Run.Purse.Covers(PlaceCost(Run, M))) return No(TEXT("Not enough"));
	return true;
}

bool FSatRules::SpotFree(const FSatRun& Run, ESatMachine M, const FVector& Dir, int32 IgnoreId, double Radius)
{
	const double Mine = FSatData::Machine(M).Radius;
	for (const FSatPlaced& O : Run.Placed)
	{
		if (O.Id == IgnoreId) continue;
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, FVector(O.Dir).GetSafeNormal()), -1.0, 1.0));
		if (Angle * Radius < Mine + FSatData::Machine(O.Machine()).Radius + 0.3) return false;
	}
	return true;
}

int32 FSatRules::Place(FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, ESatMachine M, const FVector& Dir, float Yaw)
{
	if (!CanPlace(Run, Meta, Stats, M) || !SpotFree(Run, M, Dir, 0, PlanetRadius(Run.Mass))) return 0;
	Run.Purse.Pay(PlaceCost(Run, M));
	if (Run.Level(M) == 0) Run.Machines[(int32)M] = Meta.HasPerk(16) ? 5 : 1;
	FSatPlaced P;
	P.Id = Run.NextId++;
	P.Type = (uint8)M;
	P.Dir = Dir.GetSafeNormal();
	P.Yaw = Yaw;
	Run.Placed.Add(P);
	return P.Id;
}

bool FSatRules::Scrap(FSatRun& Run, int32 Id)
{
	const int32 i = Run.Placed.IndexOfByPredicate([Id](const FSatPlaced& P) { return P.Id == Id; });
	if (i == INDEX_NONE || Run.Placed[i].Machine() == ESatMachine::Lighthouse) return false;
	const ESatMachine M = Run.Placed[i].Machine();
	Run.Placed.RemoveAt(i);
	Run.Purse.Add(PlaceCost(Run, M));   // exactly what putting it back would cost
	return true;
}

// ---------------------------------------------------------------- star chart and nebula

bool FSatRules::ChartOpen(const FSatRun& Run, const FSatMeta& Meta) { return Meta.Novas > 0 || Run.BestMass >= ChartMass || Run.Chart != 0; }

bool FSatRules::StarReachable(const FSatRun& Run, int32 Node)
{
	const FSatNodeDef& N = FSatData::Star(Node);
	if (N.Parents.Num() == 0) return true;
	for (int32 P : N.Parents) if (Run.HasStar(P)) return true;
	return false;
}

double FSatRules::ChartStretch(const FSatRun& Run)
{
	const double End = FMath::LogX(10.0, WhopperNeeds(Run)) - 3.0;
	return FMath::Max(1.0, End / 10.7);
}

double FSatRules::Value(const FSatRun& Run, double Tier)
{
	// Prices grow tenfold with every tenfold of mass. The Sack makes up for a third of that, stars, moons, machines and longer lines for most of the rest;
	// what the Nebula adds on the later trips is why things pay less there.
	const FSatSectorDef& S = FSatData::Sector(Run.Sector);
	return S.LootBase * FMath::Pow(S.LootGrow, Tier);
}

FSatPurse FSatRules::StarCost(const FSatRun& Run, const FSatStats& Stats, int32 Node)
{
	const FSatNodeDef& N = FSatData::Star(Node);
	const double Extra = SatScale::Income(N.Tier * ChartStretch(Run)) / SatScale::Income(N.Tier);
	return N.Cost * (Extra * Stats[ESatStat::ChartCost]);
}

bool FSatRules::BuyStar(FSatRun& Run, const FSatStats& Stats, int32 Node)
{
	if (Node < 0 || Node >= SatNumChart || Run.HasStar(Node) || !StarReachable(Run, Node)) return false;
	const FSatPurse Cost = StarCost(Run, Stats, Node);
	if (!Run.Purse.Covers(Cost)) return false;
	Run.Purse.Pay(Cost);
	Run.Chart |= 1ull << Node;
	return true;
}

FSatPurse FSatRules::BrightenCost(const FSatRun& Run, const FSatStats& Stats, int32 Con)
{
	const FSatConstellationDef& D = FSatData::Constellation(Con);
	const double V = SatScale::Income(10.6 * ChartStretch(Run) + 1.5 * Run.Bright(Con)) * Stats[ESatStat::ChartCost];
	return FSatPurse::Of(D.A, V * 2.6, D.B, V * 1.6);
}

bool FSatRules::Brighten(FSatRun& Run, const FSatStats& Stats, int32 Con)
{
	if (Con < 0 || Con >= SatNumConstellations || !Run.Complete(Con)) return false;
	const FSatPurse Cost = BrightenCost(Run, Stats, Con);
	if (!Run.Purse.Covers(Cost)) return false;
	Run.Purse.Pay(Cost);
	++Run.Brightness[Con];
	return true;
}

bool FSatRules::PerkReachable(const FSatMeta& Meta, int32 Node)
{
	const FSatNodeDef& N = FSatData::Perk(Node);
	if (N.Parents.Num() == 0) return true;
	for (int32 P : N.Parents) if (Meta.HasPerk(P)) return true;
	return false;
}

bool FSatRules::BuyPerk(FSatMeta& Meta, int32 Node)
{
	if (Node < 0 || Node >= SatNumNebula || Meta.HasPerk(Node) || !PerkReachable(Meta, Node)) return false;
	const double Cost = FSatData::Perk(Node).Dust;
	if (Meta.Stardust < Cost) return false;
	Meta.Stardust -= Cost;
	Meta.Nebula |= 1ull << Node;
	return true;
}

FSatPurse FSatRules::LureCost(const FSatRun& Run, const FSatStats& Stats, ESatLure L)
{
	const FSatLureDef& D = FSatData::Lure(L);
	return FSatPurse::Of(D.Pay, TypicalHaul(Run, Stats)[D.Pay] * D.Hauls);
}

float FSatRules::LureSeconds(const FSatStats& Stats, ESatLure L) { return FSatData::Lure(L).Seconds * (float)Stats[ESatStat::LureTime]; }

// ---------------------------------------------------------------- moons

int32 FSatRules::Berths(const FSatStats& Stats) { return (int32)(Stats[ESatStat::MoonSlots] + 0.5); }

double FSatRules::MoonPower(const FSatMoon& Moon, const FSatStats& Stats)
{
	static const double Base[SatNumClasses] = { 0.08, 0.45, 0.22, 0.18, 0.40, 0.45 };   // mass speeds up everything else, so rocks count for less
	const double Variant = Moon.Variant == (uint8)ESatVariant::Golden ? 2.0 : Moon.Variant == (uint8)ESatVariant::Cosmic ? 4.0 : 1.0;
	// the more was tied together, the stronger
	const double Size = 0.25 + 0.034 * FMath::Min<int32>(Moon.Things, 40);
	return 1.0 + Base[(int32)FSatData::Species(Moon.Species).Class] * (1.0 + 0.05 * Moon.Tier) * Size * Variant * Stats[ESatStat::MoonPower];
}

FString FSatRules::MoonText(const FSatMoon& Moon, const FSatStats& Stats)
{
	static const TCHAR* What[SatNumClasses] = { TEXT("mass from hauls"), TEXT("Ice and Crystal"), TEXT("swing power"), TEXT("all loot"), TEXT("all machines"), TEXT("golden luck and frenzy") };
	return FString::Printf(TEXT("+%s %s"), *SatFormat::Percent(MoonPower(Moon, Stats) - 1.0), What[(int32)FSatData::Species(Moon.Species).Class]);
}

// ---------------------------------------------------------------- contracts

FSatContract FSatRules::NewContract(const FSatRun& Run, const FSatStats& Stats, int32 Players, FRandomStream& Rng)
{
	FSatContract C;
	const int32 Holds = FMath::RoundToInt32(Stats[ESatStat::Line]);
	TArray<ESatContractKind, TInlineAllocator<20>> Pool = { ESatContractKind::CatchAny, ESatContractKind::CatchClass, ESatContractKind::CatchClass, ESatContractKind::Full, ESatContractKind::Full, ESatContractKind::OneHaul, ESatContractKind::GainMass, ESatContractKind::Streak, ESatContractKind::Giants, ESatContractKind::Bombs };
	if (Stats.Has(ESatFlag::Crits)) Pool.Add(ESatContractKind::Criticals);
	if (Run.CountPlaced(ESatMachine::Crusher) > 0) { Pool.Add(ESatContractKind::Crusher); Pool.Add(ESatContractKind::Crusher); }
	if (Players >= 2) { Pool.Add(ESatContractKind::Conkers); Pool.Add(ESatContractKind::Conkers); }
	if (Stats[ESatStat::Luck] > 0.011) Pool.Add(ESatContractKind::Golden);
	for (const FSatContract& Old : Run.Contracts) Pool.Remove((ESatContractKind)Old.Kind);
	if (Pool.Num() == 0) Pool.Add(ESatContractKind::CatchAny);
	const ESatContractKind Kind = Pool[Rng.RandRange(0, Pool.Num() - 1)];
	C.Kind = (uint8)Kind;
	const float Crew = 1.f + 0.6f * (Players - 1);
	auto Tens = [](float V) { return FMath::Max(5.f, FMath::RoundToFloat(V / 5.f) * 5.f); };
	switch (Kind)
	{
	case ESatContractKind::CatchClass:
	{
		// only ask for things that actually turn up here
		TArray<int32, TInlineAllocator<8>> Classes;
		for (int32 c = 0; c < SatNumClasses; ++c)
			if (FSatData::Sector(Run.Sector).Weights[c] >= 0.45f && (c == (int32)ESatClass::Rock || Run.Earned[FSatData::Class((ESatClass)c).Main] > 0)) Classes.Add(c);
		C.Param = (uint8)(Classes.Num() ? Classes[Rng.RandRange(0, Classes.Num() - 1)] : 0);
		C.Need = Tens(Rng.FRandRange(2.0f, 3.2f) * Holds * Crew);
		C.PaySeconds = 60.f;
		break;
	}
	case ESatContractKind::Full: C.Need = FMath::RoundToFloat(Rng.FRandRange(4.f, 7.f) * Crew); C.PaySeconds = 60.f; break;
	case ESatContractKind::Criticals: C.Need = Tens(Rng.FRandRange(10.f, 25.f) * Crew); C.PaySeconds = 60.f; break;
	case ESatContractKind::Crusher: C.Need = FMath::RoundToFloat(Rng.FRandRange(3.f, 5.f) * Crew); C.PaySeconds = 65.f; break;
	case ESatContractKind::OneHaul: C.Need = (float)FMath::Min(SatSwing::Most - 4, FMath::CeilToInt32(Holds * Rng.FRandRange(1.25f, 1.6f))); C.PaySeconds = 60.f; break;
	case ESatContractKind::Conkers: C.Need = FMath::RoundToFloat(Rng.FRandRange(2.f, 4.f)); C.PaySeconds = 80.f; C.Pearls = 2; break;
	case ESatContractKind::Golden: C.Need = 1.f; C.PaySeconds = 80.f; C.Pearls = 2; break;
	case ESatContractKind::GainMass: C.Need = (float)FMath::RoundToInt32(Rng.FRandRange(3.f, 8.f)) * 10.f; C.PaySeconds = 60.f; break;
	case ESatContractKind::Streak: C.Need = FMath::RoundToFloat(Rng.FRandRange(6.f, 12.f)); C.PaySeconds = 60.f; break;
	case ESatContractKind::Giants: C.Need = Players >= 3 ? 3.f : 2.f; C.PaySeconds = 70.f; break;
	case ESatContractKind::Bombs: C.Need = FMath::RoundToFloat(Rng.FRandRange(3.f, 6.f) * Crew); C.PaySeconds = 60.f; break;
	default: C.Need = Tens(Rng.FRandRange(6.f, 9.f) * Holds * Crew); C.PaySeconds = 50.f; break;
	}
	TArray<int32, TInlineAllocator<8>> Pays;
	for (int32 i = 0; i < SatNumRes; ++i) if (Run.Earned.V[i] > 0) Pays.Add(i);
	C.PayRes = (uint8)(Pays.Num() ? Pays[Rng.RandRange(0, Pays.Num() - 1)] : 0);
	return C;
}

FString FSatRules::ContractText(const FSatContract& C)
{
	const int32 N = FMath::RoundToInt32(C.Need);
	switch ((ESatContractKind)C.Kind)
	{
	case ESatContractKind::CatchClass:
	{
		static const TCHAR* const What[SatNumClasses] = { TEXT("rocks"), TEXT("lumps of ice"), TEXT("pieces of metal"), TEXT("crystals"), TEXT("living things"), TEXT("weird things") };
		return FString::Printf(TEXT("Bring down %d %s"), N, What[FMath::Min<int32>(C.Param, SatNumClasses - 1)]);
	}
	case ESatContractKind::Full: return FString::Printf(TEXT("Slam %d full lines"), N);
	case ESatContractKind::Criticals: return FString::Printf(TEXT("Land %d critical hits"), N);
	case ESatContractKind::Crusher: return FString::Printf(TEXT("Slam %d hauls into a Crusher Bowl"), N);
	case ESatContractKind::OneHaul: return FString::Printf(TEXT("Slam %d things at once"), N);
	case ESatContractKind::Conkers: return FString::Printf(TEXT("Crash two hauls together %d times"), N);
	case ESatContractKind::Golden: return TEXT("Bring down something golden");
	case ESatContractKind::GainMass: return FString::Printf(TEXT("Grow the planet by %d%%"), N);
	case ESatContractKind::Streak: return FString::Printf(TEXT("Reach a streak of %d"), N);
	case ESatContractKind::Giants: return FString::Printf(TEXT("Break %d giants"), N);
	case ESatContractKind::Bombs: return FString::Printf(TEXT("Set off %d explosions"), N);
	default: return FString::Printf(TEXT("Bring down %d things"), N);
	}
}

FSatPurse FSatRules::ContractPay(const FSatRun& Run, const FSatStats& Stats, const FSatContract& C)
{
	const ESatRes R = (ESatRes)FMath::Min<int32>(C.PayRes, SatNumRes - 1);
	const double Hauls = C.PaySeconds / 9.0;
	return FSatPurse::Of(R, (TypicalHaul(Run, Stats)[R] * Hauls * 0.5 + Stats.Rate[(int32)R] * C.PaySeconds) * Stats[ESatStat::ContractPay]);
}

// ---------------------------------------------------------------- whopper and supernova

double FSatRules::WhopperHeft(const FSatRun& Run, int32 Players)
{
	const FSatSectorDef& S = FSatData::Sector(Run.Sector);
	const double Tier = FMath::LogX(10.0, S.WhopperMass / 100.0) - 1.1;
	return Heft(Run, Tier) / CrewHeft(Run) * S.WhopperToughness * (0.55 + 0.45 * Players);
}

double FSatRules::NovaDust(const FSatRun& Run, const FSatMeta& Meta, const FSatStats& Stats, bool bWhopper)
{
	const double L = FMath::LogX(10.0, FMath::Max(Run.Mass, 1.0));
	if (L < 11.0) return 0.0;
	double D = 6.0 * FMath::Pow(1.32, L - 10.0) * Stats[ESatStat::Stardust];
	if (bWhopper)
	{
		D *= 2.0;
		if (Meta.WhopperCount(Run.Sector) == 0) D += FSatData::Sector(Run.Sector).Dust;
	}
	return FMath::FloorToDouble(D);
}

double FSatRules::PayNova(const FSatRun& Run, FSatMeta& Meta, const FSatStats& Stats, bool bWhopper)
{
	const double Dust = NovaDust(Run, Meta, Stats, bWhopper);
	Meta.Stardust += Dust;
	Meta.StardustEarned += Dust;
	++Meta.Novas;
	if (bWhopper && Meta.Whoppers.IsValidIndex(Run.Sector))
	{
		if (Meta.Whoppers[Run.Sector] < 255) ++Meta.Whoppers[Run.Sector];
		if (Run.Sector == SatNumSectors - 1) Meta.Finished = 1;
	}
	return Dust;
}

double FSatRules::Supernova(FSatRun& Run, FSatMeta& Meta, const FSatStats& Stats, int32 NextSector, bool bWhopper)
{
	const double Dust = PayNova(Run, Meta, Stats, bWhopper);
	BeginRun(Run, Meta, NextSector);
	return Dust;
}

void FSatRules::BeginRun(FSatRun& Run, const FSatMeta& Meta, int32 Sector)
{
	const uint8 Crew = Run.Crew;
	Run.Reset((uint8)FMath::Clamp(Sector, 0, SatNumSectors - 1));
	Run.Crew = Crew;
	double StartLog = FSatData::StatBase(ESatStat::StartMass);
	for (int32 i = 0; i < SatNumNebula; ++i)
		if (Meta.HasPerk(i))
			for (const FSatEffect& E : FSatData::Perk(i).Effects) if (E.Stat == ESatStat::StartMass) StartLog += E.Add;
	Run.Mass = Run.BestMass = FMath::Pow(10.0, StartLog);
	if (Meta.HasPerk(0))
	{
		Run.Upgrades[(int32)ESatUpgrade::Rod] = 8;
		Run.Purse[ESatRes::Ore] = Run.Earned[ESatRes::Ore] = 400.0;
		Run.Machines[(int32)ESatMachine::Drill] = Meta.HasPerk(16) ? 5 : 1;
	}
	// a heavy start also brings some money for that size
	if (StartLog > 3.5)
	{
		const double V = SatScale::Income(StartLog - 3.0) * 6.0;
		for (int32 i = 0; i < SatNumRes; ++i) { Run.Purse.V[i] += V; Run.Earned.V[i] += V; }
	}
	const int32 Known = Meta.HasPerk(20) ? 3 : Meta.HasPerk(19) ? 1 : 0;
	for (int32 c = 0; c < SatNumConstellations; ++c) for (int32 i = 0; i < Known; ++i) Run.Chart |= 1ull << (c * 8 + i);
	// and a rod to match: nobody should stand there knocking on things that do not move
	if (StartLog > 3.5)
	{
		uint16& Rod = Run.Upgrades[(int32)ESatUpgrade::Rod];
		const double Need = Heft(Run, Run.Decade()) * 0.5;
		FSatStats S;
		for (Compute(Run, Meta, S); Rod < 500 && S[ESatStat::Power] < Need; Compute(Run, Meta, S)) ++Rod;
	}
}

FSatPurse FSatRules::OfflineGains(FSatRun& Run, const FSatStats& Stats, double Seconds, double& OutMass)
{
	const double Share = FMath::Min(1.0, Stats[ESatStat::Offline]);
	const double T = FMath::Clamp(Seconds, 0.0, Share >= 1.0 ? 86400.0 : 28800.0) * Share;
	FSatPurse P;
	for (int32 i = 0; i < SatNumRes; ++i) P.V[i] = Stats.Rate[i] * T;
	// the press may add at most one order of magnitude while nobody is looking
	OutMass = FMath::Min(Stats.MassRate * T, Run.Mass * 9.0);
	Run.Purse.Add(P);
	Run.Earned.Add(P);
	Run.Mass += OutMass;
	Run.BestMass = FMath::Max(Run.BestMass, Run.Mass);
	return P;
}
