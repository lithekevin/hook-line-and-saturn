#include "Core/SatData.h"

namespace
{
	using R = ESatRes;
	using C = ESatClass;
	using K = ESatKind;
	using S = ESatStat;

	constexpr uint64 Flag(ESatFlag X) { return 1ull << (int32)X; }
	FSatEffect Add(S Stat, double V) { return { Stat, V, 1.0 }; }
	FSatEffect Mul(S Stat, double V) { return { Stat, 0.0, V }; }

	/** A star's price: so many hauls' worth of loot at the tier where it is meant to be bought. */
	FSatPurse Price(double Tier, R A, double CatchesA, R B = R::Ore, double CatchesB = 0.0)
	{
		const double V = SatScale::Income(Tier);
		auto Round = [](double X) { const double P = FMath::Pow(10.0, FMath::FloorToDouble(FMath::LogX(10.0, FMath::Max(X, 1.0))) - 1.0); return FMath::RoundToDouble(X / P) * P; };
		return FSatPurse::Of(A, Round(V * CatchesA), B, Round(V * CatchesB));
	}
}

const FSatResDef& FSatData::Res(ESatRes Which)
{
	static const FSatResDef T[SatNumRes] = {
		{ TEXT("ore"), TEXT("Ore"), FColor(0xF0, 0x8A, 0x3C) },
		{ TEXT("ice"), TEXT("Ice"), FColor(0x7F, 0xD6, 0xF2) },
		{ TEXT("alloy"), TEXT("Alloy"), FColor(0xB9, 0xC0, 0xD9) },
		{ TEXT("crystal"), TEXT("Crystal"), FColor(0xE8, 0x5D, 0xB0) },
		{ TEXT("life"), TEXT("Life"), FColor(0x7C, 0xCB, 0x5B) },
	};
	return T[FMath::Clamp((int32)Which, 0, SatNumRes - 1)];
}

const FSatClassDef& FSatData::Class(ESatClass Which)
{
	static const FSatClassDef T[SatNumClasses] = {
		{ TEXT("class_rock"), TEXT("Rock"), FColor(0xF0, 0x8A, 0x3C), R::Ore },
		{ TEXT("class_ice"), TEXT("Ice"), FColor(0x7F, 0xD6, 0xF2), R::Ice },
		{ TEXT("class_metal"), TEXT("Metal"), FColor(0xB9, 0xC0, 0xD9), R::Alloy },
		{ TEXT("class_crystal"), TEXT("Crystal"), FColor(0xE8, 0x5D, 0xB0), R::Crystal },
		{ TEXT("class_life"), TEXT("Living"), FColor(0x7C, 0xCB, 0x5B), R::Life },
		{ TEXT("class_weird"), TEXT("Weird"), FColor(0xFF, 0xD2, 0x5E), R::Ore },
	};
	return T[FMath::Clamp((int32)Which, 0, SatNumClasses - 1)];
}

const FSatSpeciesDef& FSatData::Species(int32 i)
{
	static const FSatSpeciesDef T[SatNumSpecies] = {
		// id, name, class, band, kind, mass, heft, value, size, blurb
		{ TEXT("petrock"), TEXT("Pet Rock"), C::Rock, 0, K::Plain, 1.1f, 1.0f, 1.0f, 0.95f, TEXT("Somebody loved it once. It has not blinked since.") },
		{ TEXT("potato"), TEXT("Space Potato"), C::Rock, 1, K::Plain, 1.2f, 1.1f, 1.0f, 1.0f, TEXT("Not a potato. Tested twice.") },
		{ TEXT("snowman"), TEXT("Contact Binary"), C::Rock, 2, K::Plain, 1.2f, 1.1f, 1.05f, 1.0f, TEXT("Two rocks met very slowly and decided that was that.") },
		{ TEXT("moonlet"), TEXT("Stray Moon"), C::Rock, 3, K::Plain, 1.3f, 1.15f, 1.05f, 1.05f, TEXT("No collar. No planet has reported it missing.") },
		{ TEXT("rogue"), TEXT("Rogue Planet"), C::Rock, 4, K::Plain, 1.3f, 1.2f, 1.1f, 1.1f, TEXT("Left home over a disagreement about seasons.") },

		{ TEXT("hailstone"), TEXT("Hailstone, Large"), C::Ice, 0, K::Splinters, 0.9f, 0.85f, 1.0f, 1.0f, TEXT("The insurance does not cover this.") },
		{ TEXT("snowball"), TEXT("Dirty Snowball"), C::Ice, 1, K::Splinters, 0.9f, 0.9f, 1.15f, 0.9f, TEXT("A comet. Astronomers really do call it that.") },
		{ TEXT("iceberg"), TEXT("Lost Iceberg"), C::Ice, 2, K::Splinters, 1.0f, 0.95f, 1.1f, 1.05f, TEXT("The penguin would like to know who is in charge.") },
		{ TEXT("frostmoon"), TEXT("Frost Moon"), C::Ice, 3, K::Splinters, 1.0f, 1.0f, 1.1f, 1.0f, TEXT("There is an ocean under the ice, and something in it humming.") },
		{ TEXT("icegiant"), TEXT("Ice Giant, Small"), C::Ice, 4, K::Splinters, 1.1f, 1.05f, 1.15f, 1.15f, TEXT("Small for its kind. Do not mention it.") },

		{ TEXT("satellite"), TEXT("Dead Satellite"), C::Metal, 0, K::Magnetic, 0.6f, 0.8f, 1.1f, 1.15f, TEXT("Still broadcasting the shopping channel.") },
		{ TEXT("fridge"), TEXT("Fridge, Contents Unknown"), C::Metal, 0, K::Bomb, 0.9f, 1.0f, 1.25f, 0.9f, TEXT("Do not open it. We opened it.") },
		{ TEXT("roadster"), TEXT("Somebody's Convertible"), C::Metal, 0, K::Magnetic, 0.8f, 1.05f, 1.45f, 1.1f, TEXT("One careful owner. The mileage is upsetting.") },
		{ TEXT("booster"), TEXT("Spent Booster"), C::Metal, 1, K::Magnetic, 0.8f, 0.95f, 1.2f, 1.1f, TEXT("It did its bit. Nobody waved.") },
		{ TEXT("station"), TEXT("Derelict Station"), C::Metal, 2, K::Magnetic, 0.8f, 1.0f, 1.3f, 1.25f, TEXT("The lights are on. The kettle is warm. Hm.") },
		{ TEXT("ironmoon"), TEXT("Iron Moon"), C::Metal, 3, K::Magnetic, 1.4f, 1.3f, 1.2f, 1.0f, TEXT("Riveted. By whom is not a question we ask on a weekday.") },
		{ TEXT("dyson"), TEXT("Half a Dyson Sphere"), C::Metal, 4, K::Magnetic, 0.9f, 1.15f, 1.5f, 1.15f, TEXT("The other half is on back order.") },

		{ TEXT("geode"), TEXT("Geode"), C::Crystal, 0, K::Shatters, 0.8f, 0.9f, 1.3f, 0.95f, TEXT("Plain outside, showing off inside.") },
		{ TEXT("prism"), TEXT("Prism Cluster"), C::Crystal, 1, K::Shatters, 0.7f, 0.9f, 1.35f, 1.05f, TEXT("Points in every direction. Refuses to pick one.") },
		{ TEXT("diamond"), TEXT("Diamond in the Rough"), C::Crystal, 2, K::Shatters, 0.9f, 1.0f, 1.4f, 1.0f, TEXT("Large enough to be a problem for any ring.") },
		{ TEXT("glassmoon"), TEXT("Glass Moon"), C::Crystal, 3, K::Shatters, 0.8f, 1.0f, 1.4f, 1.0f, TEXT("Please land it gently. (Nobody ever does.)") },
		{ TEXT("gemplanet"), TEXT("Diamond Planet"), C::Crystal, 4, K::Shatters, 1.0f, 1.1f, 1.5f, 1.1f, TEXT("It is bad for the diamond market and very good for us.") },

		{ TEXT("jelly"), TEXT("Moon Jelly"), C::Life, 0, K::Swims, 0.5f, 0.85f, 1.3f, 1.05f, TEXT("No brain, no bones, no regrets.") },
		{ TEXT("manta"), TEXT("Void Manta"), C::Life, 1, K::Swims, 0.6f, 0.95f, 1.35f, 1.3f, TEXT("Flaps, although there is nothing to flap against.") },
		{ TEXT("whale"), TEXT("Star Whale"), C::Life, 2, K::Swims, 0.9f, 1.1f, 1.45f, 1.35f, TEXT("It is fine. They like the landing. They come back for it.") },
		{ TEXT("tardigrade"), TEXT("Colossal Tardigrade"), C::Life, 3, K::Swims, 0.9f, 1.15f, 1.45f, 1.1f, TEXT("Survives everything, including meeting you.") },
		{ TEXT("turtle"), TEXT("World Turtle"), C::Life, 4, K::Swims, 1.1f, 1.2f, 1.6f, 1.2f, TEXT("It is standing on another turtle. Do not look down.") },

		{ TEXT("boot"), TEXT("Old Boot"), C::Weird, 0, K::Odd, 0.4f, 0.6f, 0.9f, 0.95f, TEXT("Every angler catches one. Yours is size 46.") },
		{ TEXT("teapot"), TEXT("Russell's Teapot"), C::Weird, 0, K::Odd, 0.5f, 0.8f, 1.6f, 0.95f, TEXT("Proof, at last. It was between Earth and Mars all along.") },
		{ TEXT("piano"), TEXT("Grand Piano"), C::Weird, 1, K::Odd, 0.8f, 1.0f, 1.6f, 1.1f, TEXT("Lands in B flat.") },
		{ TEXT("duck"), TEXT("Rubber Duck"), C::Weird, 2, K::Odd, 0.6f, 0.9f, 1.6f, 1.05f, TEXT("The bath it came from has not been found.") },
		{ TEXT("slab"), TEXT("Suspicious Slab"), C::Weird, 3, K::Odd, 1.4f, 1.25f, 1.7f, 1.15f, TEXT("The sticky note says: 'do not worry about it'.") },
		{ TEXT("disco"), TEXT("Disco Planet"), C::Weird, 4, K::Odd, 1.0f, 1.1f, 1.9f, 1.1f, TEXT("Its orbit is 120 beats per minute.") },
	};
	return T[FMath::Clamp(i, 0, SatNumSpecies - 1)];
}

int32 FSatData::FindSpecies(const TCHAR* Id)
{
	for (int32 i = 0; i < SatNumSpecies; ++i) if (FCString::Stricmp(Species(i).Id, Id) == 0) return i;
	return INDEX_NONE;
}

const FSatMachineDef& FSatData::Machine(ESatMachine M)
{
	static const FSatMachineDef T[SatNumMachines] = {
		// id, name, makes, plain things per second at level 1, first level, growth, unlock (tenfolds of the first tonne), radius, height, desc, neighbours
		{ TEXT("lighthouse"), TEXT("Lighthouse"), -1, 0.0, FSatPurse(), 1.0, 0.f, 2.6f, 8.8f,
			TEXT("Home. Its lamp decides what drifts past."), TEXT("Lures are hung here.") },
		{ TEXT("drill"), TEXT("Drill"), (int32)R::Ore, 2.2, Price(0.30, R::Ore, 0.8), 1.40, 0.30f, 2.2f, 4.2f,
			TEXT("Digs up Ore. The planet says it tickles."), TEXT("+30% next to each Drill or Crusher Bowl") },
		{ TEXT("crusher"), TEXT("Crusher Bowl"), -1, 0.0, Price(0.75, R::Ore, 1.8, R::Alloy, 0.7), 1.9, 0.75f, 3.6f, 1.2f,
			TEXT("A target. Hauls that come down in it pay extra."), TEXT("Makes Drills next to it happy") },
		{ TEXT("scrapper"), TEXT("Scrap Magnet"), (int32)R::Alloy, 2.2, Price(1.1, R::Ore, 1.5, R::Alloy, 0.8), 1.40, 1.1f, 2.2f, 4.2f,
			TEXT("Pulls Alloy out of orbit and, once, out of a pocket."), TEXT("+40% next to each Drill") },
		{ TEXT("condenser"), TEXT("Dew Catcher"), (int32)R::Ice, 2.2, Price(1.8, R::Ore, 1.3, R::Ice, 0.8), 1.40, 1.8f, 2.2f, 4.6f,
			TEXT("Hangs out a sail and waits for Ice."), TEXT("+40% per Greenhouse, half next to a Kiln") },
		{ TEXT("greenhouse"), TEXT("Greenhouse"), (int32)R::Life, 2.2, Price(3.0, R::Ice, 1.2, R::Life, 0.8), 1.40, 3.0f, 2.3f, 3.2f,
			TEXT("Grows Life. Has no glass, for obvious reasons."), TEXT("+50% per Dew Catcher, half next to a Kiln or Press") },
		{ TEXT("kiln"), TEXT("Crystal Kiln"), (int32)R::Crystal, 2.2, Price(4.0, R::Alloy, 1.3, R::Crystal, 0.8), 1.40, 4.0f, 2.2f, 4.0f,
			TEXT("Bakes Crystal at 1,600 degrees. Also does pizza."), TEXT("+40% per Drill or Scrap Magnet") },
		{ TEXT("press"), TEXT("Gravity Press"), -1, 0.0, Price(5.2, R::Alloy, 1.6, R::Crystal, 1.0), 1.6, 5.2f, 2.2f, 4.4f,
			TEXT("Squeezes nothing until it weighs something. Adds Mass."), TEXT("+20% per different neighbour") },
		{ TEXT("autocaster"), TEXT("Autocaster"), -1, 0.0, Price(2.5, R::Alloy, 1.4, R::Life, 0.8), 1.6, 2.5f, 1.8f, 3.4f,
			TEXT("Shoots things out of the sky by itself, one after the other."), TEXT("Half as good within 20 m of another Autocaster") },
	};
	// the enum order differs from the unlock order above
	static const int32 Order[SatNumMachines] = { 0, 1, 2, 3, 4, 6, 5, 7, 8 };
	return T[Order[FMath::Clamp((int32)M, 0, SatNumMachines - 1)]];
}

const FSatUpgradeDef& FSatData::Upgrade(ESatUpgrade U)
{
	static const FSatUpgradeDef T[SatNumUpgrades] = {
		{ TEXT("rod"), TEXT("Rod"), FSatPurse::Of(R::Ore, 5), 1.25, 9999, 0.f, TEXT("+14% swing power. Every 25 levels: x1.5.") },
		{ TEXT("line"), TEXT("Line"), FSatPurse::Of(R::Ore, 14), 3.9, 14, 0.f, TEXT("Holds one more. More things, more worth.") },
		{ TEXT("hook"), TEXT("Hook"), FSatPurse::Of(R::Alloy, 25), 2.9, 20, 0.15f, TEXT("Hauls hit 7% wider, the harpoon flies faster.") },
		{ TEXT("magnet"), TEXT("Magnet"), FSatPurse::Of(R::Alloy, 90), 2.9, 20, 0.40f, TEXT("Metal hauls attract from further away.") },
		{ TEXT("boots"), TEXT("Boots"), FSatPurse::Of(R::Ore, 400), 5.0, 12, 0.60f, TEXT("Run 4% faster, jump 5% higher.") },
		{ TEXT("sack"), TEXT("Sack"), FSatPurse::Of(R::Crystal, 120), 2.1, 9999, 0.90f, TEXT("+10% of every resource, from hauls and machines.") },
		{ TEXT("ballast"), TEXT("Ballast"), FSatPurse::Of(R::Ice, 300), 2.6, 9999, 1.20f, TEXT("Every haul adds more mass: +4% of the base.") },
	};
	return T[FMath::Clamp((int32)U, 0, SatNumUpgrades - 1)];
}

// ---------------------------------------------------------------- star chart
const FSatConstellationDef& FSatData::Constellation(int32 i)
{
	static const FSatConstellationDef T[NumConstellations] = {
		{ TEXT("con_angler"), TEXT("The Angler"), TEXT("Tricks for the line."), FColor(0xE8, 0x53, 0x3F), FVector2D(-430, -250), R::Ore, R::Alloy, TEXT("Swing power x1.15"), { Mul(S::Power, 1.15) } },
		{ TEXT("con_forge"), TEXT("The Forge"), TEXT("Bigger bangs, and machines that work while you do not."), FColor(0xE9, 0xA8, 0x20), FVector2D(0, -330), R::Ore, R::Ice, TEXT("Machines x1.12"), { Mul(S::MachineAll, 1.12) } },
		{ TEXT("con_shepherd"), TEXT("The Shepherd"), TEXT("Keep a few moons. They bite."), FColor(0xB9, 0xC0, 0xF0), FVector2D(430, -250), R::Ice, R::Crystal, TEXT("Moon bonuses x1.1"), { Mul(S::MoonPower, 1.1) } },
		{ TEXT("con_magpie"), TEXT("The Magpie"), TEXT("Greed, and things that help with it."), FColor(0x7F, 0xC4, 0xD6), FVector2D(430, 250), R::Alloy, R::Life, TEXT("Chunks x1.1"), { Mul(S::ChunkValue, 1.1) } },
		{ TEXT("con_gardener"), TEXT("The Gardener"), TEXT("Frenzies, mass and sheep."), FColor(0x7C, 0xCB, 0x5B), FVector2D(0, 330), R::Life, R::Ice, TEXT("Mass from hauls x1.05, Life x1.2"), { Mul(S::MassGain, 1.05), Mul(S::LootLife, 1.2), Mul(S::MachLife, 1.2) } },
		{ TEXT("con_siren"), TEXT("The Siren"), TEXT("What drifts past, and what goes off."), FColor(0xE8, 0x5D, 0xB0), FVector2D(-430, 250), R::Crystal, R::Life, TEXT("Golden luck x1.05, loot x1.07"), { Mul(S::Luck, 1.05), Mul(S::LootAll, 1.07) } },
	};
	return T[FMath::Clamp(i, 0, NumConstellations - 1)];
}

namespace
{
	TArray<FSatNodeDef> MakeChart()
	{
		TArray<FSatNodeDef> Out;
		Out.SetNum(SatNumChart);

		// shapes: where the eight stars of each constellation sit, and which lines join them
		struct FShape { FVector2D P[8]; TArray<TPair<int32, int32>> Lines; };
		const FShape Shapes[6] = {
			// rod, line and hook
			{ { { -165, 120 }, { -150, 20 }, { -75, 55 }, { 10, -10 }, { 95, -110 }, { 125, -5 }, { 135, 90 }, { 65, 130 } },
				{ { 0, 1 }, { 0, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 } } },
			// hammer and spark
			{ { { 0, 150 }, { 0, 75 }, { 0, 0 }, { -85, 5 }, { 85, 5 }, { -120, -70 }, { 120, -70 }, { 0, -125 } },
				{ { 0, 1 }, { 1, 2 }, { 2, 3 }, { 2, 4 }, { 3, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 } } },
			// crook with a moon in it
			{ { { -95, 155 }, { -70, 75 }, { -45, 0 }, { -130, -15 }, { -25, -85 }, { 45, -135 }, { 120, -85 }, { 75, -5 } },
				{ { 0, 1 }, { 1, 2 }, { 2, 3 }, { 2, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 } } },
			// bird with something shiny
			{ { { -165, 65 }, { -70, 25 }, { -60, -110 }, { -5, 120 }, { 35, -10 }, { 95, -45 }, { 140, -5 }, { 165, 70 } },
				{ { 0, 1 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 } } },
			// flower
			{ { { 0, 160 }, { 0, 80 }, { -95, 60 }, { 95, 60 }, { 0, -20 }, { -80, -55 }, { 80, -55 }, { 0, -125 } },
				{ { 0, 1 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 4, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 } } },
			// tail, body and lantern
			{ { { -95, 105 }, { -165, 50 }, { -100, 170 }, { -25, 70 }, { 25, 10 }, { 30, -70 }, { 95, -105 }, { 140, -30 } },
				{ { 0, 1 }, { 0, 2 }, { 0, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 } } },
		};

		struct FStar { const TCHAR* Name; const TCHAR* Desc; const TCHAR* Icon; float Tier; TArray<FSatEffect> Fx; uint64 Flags; };
		const FStar Stars[SatNumChart] = {
			// The Angler: line, boomerang, skewer, whip
			{ TEXT("Longer Line"), TEXT("Every line holds 3 more things."), TEXT("up_line"), 0.55f, { Add(S::Line, 3) }, 0 },
			{ TEXT("Boomerang"), TEXT("Right mouse button: throw a boomerang. Whatever it meets sticks to your haul, or falls down if you have none."), TEXT("fx_speed"), 0.9f, {}, Flag(ESatFlag::Boomerang) },
			{ TEXT("Skewer"), TEXT("The harpoon goes on through what it hits: up to three things with one throw."), TEXT("up_hook"), 1.6f, { Add(S::Skewer, 2) }, 0 },
			{ TEXT("Crack the Whip"), TEXT("Fast swings are critical hits, three times as hard."), TEXT("fx_softspot"), 2.6f, {}, Flag(ESatFlag::Crits) },
			{ TEXT("Firm Grip"), TEXT("Swing power x2."), TEXT("fx_pull"), 4.0f, { Mul(S::Power, 2.0) }, 0 },
			{ TEXT("Knot of Last Resort"), TEXT("Once per haul, a line that is about to tear pulls itself together."), TEXT("fx_sweet"), 5.6f, {}, Flag(ESatFlag::SafeLine) },
			{ TEXT("Ship's Rope"), TEXT("Every line holds 6 more things."), TEXT("up_line"), 7.4f, { Add(S::Line, 6) }, 0 },
			{ TEXT("Bolas"), TEXT("Swing power x2, and a second hook circles your haul and hits whatever comes near."), TEXT("con_angler"), 9.4f, { Mul(S::Power, 2.0) }, Flag(ESatFlag::Bolas) },
			// The Forge: quake and machines
			{ TEXT("Oil Everything"), TEXT("Machines x1.5."), TEXT("tab_workshop"), 0.8f, { Mul(S::MachineAll, 1.5) }, 0 },
			{ TEXT("Quake"), TEXT("A full line shakes the planet: everything above the crater falls down too."), TEXT("fx_neighbour"), 1.8f, {}, Flag(ESatFlag::Quake) },
			{ TEXT("Elbow Room"), TEXT("+2 plots for machines."), TEXT("fx_plot"), 2.8f, { Add(S::Plots, 2) }, 0 },
			{ TEXT("Deep Drills"), TEXT("Drills x2.5."), TEXT("m_drill"), 4.2f, { Mul(S::MachOre, 2.5) }, 0 },
			{ TEXT("Assembly Line"), TEXT("Each different kind of machine on your planet gives all machines +8%."), TEXT("tab_build"), 4.6f, {}, Flag(ESatFlag::AssemblyLine) },
			{ TEXT("Good Neighbours"), TEXT("Neighbour bonuses are 60% stronger, and all machines x1.4."), TEXT("fx_neighbour"), 6.4f, { Mul(S::Neighbour, 1.6), Mul(S::MachineAll, 1.4) }, 0 },
			{ TEXT("More Elbow Room"), TEXT("+3 plots for machines."), TEXT("fx_plot"), 7.6f, { Add(S::Plots, 3) }, 0 },
			{ TEXT("Perpetual Motion"), TEXT("All machines gain +0.2% for every machine level you own."), TEXT("con_forge"), 9.6f, {}, Flag(ESatFlag::PerpetualMotion) },
			// The Shepherd: moons
			{ TEXT("Mooring Rope"), TEXT("Tie your whole haul into orbit instead of dropping it (Q). Moons give lasting bonuses and knock down whatever they meet. +1 berth."), TEXT("fx_moon"), 1.4f, { Add(S::MoonSlots, 1) }, Flag(ESatFlag::Moor) },
			{ TEXT("Second Berth"), TEXT("+1 moon berth."), TEXT("fx_moon"), 3.0f, { Add(S::MoonSlots, 1) }, 0 },
			{ TEXT("Bright Side"), TEXT("Moon bonuses are 50% stronger."), TEXT("tab_moons"), 4.4f, { Mul(S::MoonPower, 1.5) }, 0 },
			{ TEXT("Tidal Pull"), TEXT("+15% swing power for every moon."), TEXT("fx_pull"), 5.0f, {}, Flag(ESatFlag::TidalPull) },
			{ TEXT("Third Berth"), TEXT("+1 moon berth."), TEXT("fx_moon"), 6.6f, { Add(S::MoonSlots, 1) }, 0 },
			{ TEXT("Moon Walk"), TEXT("Harpoon a moon to zip up and swing from there. Reach +40%, and what you let go up there hits like a perfect whip."), TEXT("fx_zip"), 7.4f, {}, Flag(ESatFlag::MoonWalk) },
			{ TEXT("Compound Interest"), TEXT("Moons gain 12% of their worth every minute. Drop one to cash in."), TEXT("fx_interest"), 8.6f, {}, Flag(ESatFlag::Interest) },
			{ TEXT("Full House"), TEXT("While every berth is taken, all loot x2 and mass x1.25."), TEXT("con_shepherd"), 10.0f, {}, Flag(ESatFlag::FullHouse) },
			// The Magpie: greed
			{ TEXT("Pile It High"), TEXT("Every thing on the line makes all of them worth 13% more, instead of 10%."), TEXT("fx_value"), 0.9f, { Add(S::PerThing, 0.03) }, 0 },
			{ TEXT("Magpie Drones"), TEXT("Two little robot birds pick things out of the sky and drop them near you."), TEXT("fx_drone"), 1.9f, { Add(S::DroneRate, 0.25) }, Flag(ESatFlag::Drones) },
			{ TEXT("Jet Boots"), TEXT("Hold jump in the air to fly for a while. You run 10% faster."), TEXT("fx_jet"), 2.4f, { Mul(S::Run, 1.1) }, Flag(ESatFlag::JetBoots) },
			{ TEXT("Cherry on Top"), TEXT("The last thing you add to a haul is worth five."), TEXT("fx_golden"), 3.4f, {}, Flag(ESatFlag::Topper) },
			{ TEXT("Hot Streak"), TEXT("Streaks build twice as fast and reach 50% higher."), TEXT("fx_streak"), 5.4f, { Mul(S::StreakGain, 2.0), Mul(S::StreakMax, 1.5) }, 0 },
			{ TEXT("Shiny Things"), TEXT("Chunks are worth twice as much."), TEXT("fx_value"), 6.8f, { Mul(S::ChunkValue, 2.0) }, 0 },
			{ TEXT("A Mischief of Drones"), TEXT("Six drones instead of two."), TEXT("fx_drone"), 8.2f, { Mul(S::DroneRate, 3.0) }, 0 },
			{ TEXT("Everything Must Go"), TEXT("Every thing on the line makes all of them worth another 5% more. Chunks x1.5."), TEXT("con_magpie"), 9.8f, { Add(S::PerThing, 0.05), Mul(S::ChunkValue, 1.5) }, 0 },
			// The Gardener: frenzy, geyser, mass
			{ TEXT("Fish Food"), TEXT("The frenzy bar fills 40% faster."), TEXT("fx_critter"), 1.2f, { Mul(S::Fever, 1.4) }, 0 },
			{ TEXT("Geysers"), TEXT("A full line wakes a geyser: it blows a fresh shoal up into the sky right above the crater."), TEXT("fx_time"), 2.2f, {}, Flag(ESatFlag::Geyser) },
			{ TEXT("Topsoil"), TEXT("Hauls add 25% more mass."), TEXT("mass"), 3.6f, { Mul(S::MassGain, 1.25) }, 0 },
			{ TEXT("Moon Sheep"), TEXT("Sheep move in. Pat one (E) and it pays a little of everything."), TEXT("fx_critter"), 4.4f, {}, Flag(ESatFlag::Sheep) },
			{ TEXT("Second Helping"), TEXT("A feeding frenzy lasts 5 seconds longer."), TEXT("clock"), 5.8f, { Add(S::FrenzyTime, 5) }, 0 },
			{ TEXT("Photosynthesis"), TEXT("Each Greenhouse gives all machines +6%. Life x2, from hauls and machines."), TEXT("m_greenhouse"), 6.4f, { Mul(S::LootLife, 2.0), Mul(S::MachLife, 2.0) }, Flag(ESatFlag::Photosynthesis) },
			{ TEXT("Old Growth"), TEXT("+6% loot for every tenfold of Life gathered this run."), TEXT("class_life"), 8.0f, {}, Flag(ESatFlag::OldGrowth) },
			{ TEXT("Breathable"), TEXT("Helmets off. All loot x2, mass x1.25."), TEXT("home"), 10.0f, { Mul(S::LootAll, 2.0), Mul(S::MassGain, 1.25) }, 0 },
			// The Siren: what drifts past, and what goes off
			{ TEXT("Brighter Lamp"), TEXT("A third more things in the sky."), TEXT("m_lighthouse"), 1.3f, { Mul(S::Sky, 1.34) }, 0 },
			{ TEXT("Tackle Box"), TEXT("Hang lures on the lighthouse to choose what drifts past."), TEXT("tab_lures"), 2.5f, {}, Flag(ESatFlag::Lures) },
			{ TEXT("Glitter"), TEXT("Golden things appear twice as often."), TEXT("fx_luck"), 3.2f, { Mul(S::Luck, 2.0) }, 0 },
			{ TEXT("Chain Reaction"), TEXT("Explosions reach half as far again, and there are more things that explode."), TEXT("warning"), 2.8f, { Mul(S::Blast, 1.5) }, Flag(ESatFlag::ChainBlast) },
			{ TEXT("Static"), TEXT("Every eighth hit lets off lightning. It jumps through up to six things close by."), TEXT("fx_quality"), 4.8f, {}, Flag(ESatFlag::Lightning) },
			{ TEXT("Storm Chaser"), TEXT("Something happens in the sky 60% more often."), TEXT("fx_shower"), 6.2f, { Mul(S::Showers, 1.6) }, 0 },
			{ TEXT("Deep Water"), TEXT("Giants come twice as often, and so do things that weigh more than they should."), TEXT("fx_whopper"), 7.6f, { Add(S::BigOnes, 1.0) }, 0 },
			{ TEXT("Siren Song"), TEXT("Whole shoals can turn golden. Cosmic things are four times as likely."), TEXT("con_siren"), 9.8f, { Mul(S::Luck, 1.5) }, Flag(ESatFlag::GoldenShoals) },
		};

		for (int32 Con = 0; Con < 6; ++Con)
		{
			const FSatConstellationDef& D = FSatData::Constellation(Con);
			for (int32 i = 0; i < 8; ++i)
			{
				const FStar& In = Stars[Con * 8 + i];
				FSatNodeDef& N = Out[Con * 8 + i];
				N.Name = In.Name; N.Desc = In.Desc; N.Icon = In.Icon; N.Tier = In.Tier; N.Effects = In.Fx; N.Flags = In.Flags;
				N.Pos = D.Centre + Shapes[Con].P[i];
				N.Cost = Price(In.Tier, D.A, i == 7 ? 3.4 : 1.9, D.B, i == 7 ? 2.4 : 1.1);
			}
			for (const TPair<int32, int32>& L : Shapes[Con].Lines) Out[Con * 8 + L.Value].Parents.Add(Con * 8 + L.Key);
		}
		return Out;
	}

	TArray<FSatNodeDef> MakeNebula()
	{
		TArray<FSatNodeDef> Out;
		// a spiral: each arm is a theme, every perk needs one neighbour closer to the middle
		auto Perk = [&Out](const TCHAR* Name, const TCHAR* Desc, const TCHAR* Icon, double Dust, FVector2D Pos, TArray<int32> Parents, TArray<FSatEffect> Fx, uint64 Flags = 0)
		{
			FSatNodeDef N;
			N.Name = Name; N.Desc = Desc; N.Icon = Icon; N.Dust = Dust; N.Pos = Pos; N.Parents = MoveTemp(Parents); N.Effects = MoveTemp(Fx); N.Flags = Flags;
			Out.Add(MoveTemp(N));
		};
		Perk(TEXT("Fresh Start"), TEXT("Every run begins with a level 8 Rod, 400 Ore and a Drill."), TEXT("fx_supernova"), 3, { 0, 0 }, {}, {});                              // 0
		// arm 1: power
		Perk(TEXT("Muscle Memory"), TEXT("Swing power x3, forever."), TEXT("fx_pull"), 6, { -110, -70 }, { 0 }, { Mul(S::Power, 3) });                                               // 1
		Perk(TEXT("Sea Legs"), TEXT("Swing power x2 again, and lines hold 2 more things, forever."), TEXT("fx_pull"), 40, { -215, -105 }, { 1 }, { Mul(S::Power, 2), Add(S::Line, 2) });                                                   // 2
		Perk(TEXT("Old Salt"), TEXT("Swing power x2 again, and lines hold 3 more things, forever."), TEXT("fx_pull"), 220, { -330, -95 }, { 2 }, { Mul(S::Power, 2), Add(S::Line, 3) });                                                   // 3
		Perk(TEXT("Force of Nature"), TEXT("Swing power x3 again, forever."), TEXT("con_angler"), 1100, { -440, -45 }, { 3 }, { Mul(S::Power, 3) });                                      // 4
		// arm 2: loot
		Perk(TEXT("Eye for Value"), TEXT("All loot x3, forever."), TEXT("fx_value"), 6, { 110, -70 }, { 0 }, { Mul(S::LootAll, 3) });                                         // 5
		Perk(TEXT("Appraiser"), TEXT("All loot x2 again, forever."), TEXT("fx_value"), 40, { 215, -105 }, { 5 }, { Mul(S::LootAll, 2) });                                           // 6
		Perk(TEXT("Pawnbroker"), TEXT("All loot x2 again, forever."), TEXT("fx_value"), 220, { 330, -95 }, { 6 }, { Mul(S::LootAll, 2) });                                          // 7
		Perk(TEXT("Dragon"), TEXT("All loot x3 again, forever."), TEXT("con_magpie"), 1100, { 440, -45 }, { 7 }, { Mul(S::LootAll, 3) });                                         // 8
		// arm 3: mass
		Perk(TEXT("Dense Core"), TEXT("Hauls add 25% more mass, forever."), TEXT("mass"), 10, { 0, 120 }, { 0 }, { Mul(S::MassGain, 1.25) });                               // 9
		Perk(TEXT("Denser Core"), TEXT("Hauls add another 30% more mass, forever."), TEXT("mass"), 70, { -45, 215 }, { 9 }, { Mul(S::MassGain, 1.3) });                              // 10
		Perk(TEXT("Neutron Heart"), TEXT("Hauls add another 40% more mass, forever."), TEXT("mass"), 380, { -130, 285 }, { 10 }, { Mul(S::MassGain, 1.4) });                   // 11
		// starts
		Perk(TEXT("Heavier Pebble"), TEXT("Runs start at 100 tonnes."), TEXT("ore"), 8, { 75, 205 }, { 9 }, { Add(S::StartMass, 2) });                                        // 12
		Perk(TEXT("Boulder Start"), TEXT("Runs start 1,000 times heavier than that."), TEXT("class_rock"), 60, { 165, 265 }, { 12 }, { Add(S::StartMass, 3) });              // 13
		Perk(TEXT("Asteroid Start"), TEXT("And another 1,000 times."), TEXT("class_rock"), 320, { 275, 295 }, { 13 }, { Add(S::StartMass, 3) });                              // 14
		Perk(TEXT("Moonlet Start"), TEXT("And 1,000 times more. You skip the pebble years."), TEXT("fx_moon"), 1300, { 390, 275 }, { 14 }, { Add(S::StartMass, 3) });         // 15
		// machines
		Perk(TEXT("Blueprints"), TEXT("+2 plots, and machines start at level 5 when you first build them."), TEXT("tab_build"), 15, { -60, -165 }, { 1 }, { Add(S::Plots, 2) });  // 16
		Perk(TEXT("Apprentices"), TEXT("Machines x1.5, forever."), TEXT("tab_workshop"), 80, { -130, -245 }, { 16 }, { Mul(S::MachineAll, 1.5) });                               // 17
		Perk(TEXT("Foremen"), TEXT("Machines x2 again, forever."), TEXT("con_forge"), 420, { -230, -290 }, { 17 }, { Mul(S::MachineAll, 2) });                                      // 18
		// chart
		Perk(TEXT("Familiar Stars"), TEXT("The first star of every constellation is already lit."), TEXT("star"), 20, { 60, -165 }, { 5 }, {});                              // 19
		Perk(TEXT("Star Memory"), TEXT("The first three stars of every constellation are already lit."), TEXT("star"), 140, { 130, -245 }, { 19 }, {});                      // 20
		Perk(TEXT("Cartographer"), TEXT("Star chart costs half."), TEXT("tab_chart"), 360, { 230, -290 }, { 20 }, { Mul(S::ChartCost, 0.5) });                               // 21
		// moons
		Perk(TEXT("Spare Berth"), TEXT("+1 moon berth, and moons from the start."), TEXT("fx_moon"), 55, { -215, 60 }, { 1, 9 }, { Add(S::MoonSlots, 1) }, Flag(ESatFlag::Moor)); // 22
		Perk(TEXT("Harbour"), TEXT("+1 moon berth. Moon bonuses 50% stronger."), TEXT("tab_moons"), 280, { -335, 85 }, { 22 }, { Add(S::MoonSlots, 1), Mul(S::MoonPower, 1.5) }); // 23
		// luck
		Perk(TEXT("Lucky Stars"), TEXT("Golden luck x1.6, forever."), TEXT("fx_luck"), 25, { 215, 60 }, { 5, 9 }, { Mul(S::Luck, 1.6) });                                    // 24
		Perk(TEXT("Luckier Stars"), TEXT("Golden luck x2, forever."), TEXT("fx_luck"), 260, { 335, 85 }, { 24 }, { Mul(S::Luck, 2) });                                        // 25
		// comfort
		Perk(TEXT("Night Shift"), TEXT("Machines earn the full rate while you are away, for up to 24 hours."), TEXT("fx_offline"), 12, { -30, -290 }, { 16, 19 }, { Add(S::Offline, 0.5) }); // 26
		Perk(TEXT("Quick Hands"), TEXT("Trade abilities recharge 35% faster."), TEXT("fx_speed"), 30, { -330, 200 }, { 22, 10 }, { Mul(S::Cooldown, 0.65) });                // 27
		Perk(TEXT("Deckhand"), TEXT("A small robot holds your line: 4 more things fit on it, and it takes 40% longer to tear."), TEXT("fx_auto"), 75, { 330, 190 }, { 24, 13 }, { Add(S::Line, 4), Mul(S::Strain, 1.4) }, Flag(ESatFlag::Deckhand)); // 28
		Perk(TEXT("Crew Spirit"), TEXT("The bonus for slamming together with a friend is twice as large. Alone, frenzies last 2 seconds longer."), TEXT("fx_team"), 45, { 440, 170 }, { 28 }, { Add(S::TeamBonus, 0.25), Add(S::FrenzyTime, 2) });    // 29
		Perk(TEXT("Autocaster Licence"), TEXT("Autocasters unlock at once and work twice as hard."), TEXT("m_autocaster"), 90, { -330, -200 }, { 2, 17 }, { Mul(S::MachAuto, 2) }); // 30
		Perk(TEXT("Long Exposure"), TEXT("Supernovas leave 50% more Stardust."), TEXT("stardust"), 100, { 330, -200 }, { 6, 20 }, { Mul(S::Stardust, 1.5) });                // 31
		Perk(TEXT("Longer Exposure"), TEXT("Supernovas leave twice the Stardust."), TEXT("stardust"), 700, { 440, -190 }, { 31 }, { Mul(S::Stardust, 2) });                  // 32
		check(Out.Num() == SatNumNebula);
		return Out;
	}
}

const FSatNodeDef& FSatData::Star(int32 i)
{
	static const TArray<FSatNodeDef> T = MakeChart();
	return T[FMath::Clamp(i, 0, SatNumChart - 1)];
}

const FSatNodeDef& FSatData::Perk(int32 i)
{
	static const TArray<FSatNodeDef> T = MakeNebula();
	return T[FMath::Clamp(i, 0, SatNumNebula - 1)];
}

const FSatSectorDef& FSatData::Sector(int32 i)
{
	static FSatSectorDef T[SatNumSectors] = {      // not const: test runs try other values (-tune=)
		{ TEXT("orbit"), TEXT("Low Orbit"), TEXT("Where everything people ever launched ends up. Good beginner waters."),
			TEXT("A bit of everything."),
			{ 1.0f, 0.75f, 1.15f, 0.5f, 0.6f, 0.4f }, 1.2, 5.6, 1.2, 4.2, 1.0, 1.0, 1.0, 1.0,
			TEXT("halley"), TEXT("Halley's Comet"), TEXT("Comes by every 76 years. Not any more."), 2.2e14, 1.0, 15.f, 25,
			{ FColor(0x8C, 0x7F, 0x86), FColor(0xB3, 0x9C, 0x8A), FColor(0xDD, 0xC9, 0xA6), FColor(0x6B, 0x5B, 0x6B), FColor(0xF0, 0xA8, 0x5A),
				FColor(0x2E, 0x9A, 0xA6), FColor(0x6F, 0xB8, 0x5A), FColor(0x3F, 0x94, 0x55), FColor(0x6F, 0xC8, 0xD8), FColor(0xFF, 0xE9, 0xC4), FColor(0x4C, 0x62, 0x9A) } },
		{ TEXT("rust"), TEXT("The Rust Belt"), TEXT("Asteroids, scrap, and the ruins of three mining companies."),
			TEXT("Mostly rock and scrap, and every haul adds 30% more mass."),
			{ 1.6f, 0.35f, 1.5f, 0.5f, 0.3f, 0.35f }, 1.08, 6.0, 1.2, 4.9, 0.85, 1.3, 1.15, 0.9,
			TEXT("ceres"), TEXT("Ceres"), TEXT("Was a planet, then an asteroid, then a dwarf planet. Is now lunch."), 9.4e20, 1.0, 30.f, 60,
			{ FColor(0x7A, 0x3F, 0x33), FColor(0xA8, 0x59, 0x3B), FColor(0xD8, 0x8B, 0x4E), FColor(0x52, 0x2A, 0x2B), FColor(0xFF, 0xB8, 0x4A),
				FColor(0xC9, 0x7B, 0x2B), FColor(0xC2, 0xA0, 0x3E), FColor(0x9A, 0x7B, 0x2C), FColor(0xF2, 0xA0, 0x5A), FColor(0xFF, 0xD9, 0xA0), FColor(0x7A, 0x4E, 0x5A) } },
		{ TEXT("reef"), TEXT("Kuiper Reef"), TEXT("Cold, dark, and absolutely full of fish."),
			TEXT("Living things come more than twice as often, and pay double."),
			{ 0.5f, 1.35f, 0.4f, 0.5f, 1.6f, 0.45f }, 1.8, 5.5, 1.2, 4.3, 0.53, 1.2, 1.2, 1.05,
			TEXT("pluto"), TEXT("Pluto"), TEXT("It is a planet to us."), 1.3e22, 1.1, 32.f, 120,
			{ FColor(0x4A, 0x6E, 0x86), FColor(0x6F, 0xA0, 0xA8), FColor(0xCF, 0xE6, 0xDA), FColor(0x35, 0x4B, 0x6B), FColor(0xD9, 0x77, 0xC0),
				FColor(0x2A, 0x8F, 0xA0), FColor(0x4F, 0xB8, 0x9A), FColor(0x7A, 0x5F, 0xC0), FColor(0x7A, 0xE0, 0xD0), FColor(0xD6, 0xF0, 0xFF), FColor(0x4A, 0x58, 0xA0) } },
		{ TEXT("rapids"), TEXT("The Inner Rapids"), TEXT("Close to the sun. Everything is quick, bright and slightly on fire."),
			TEXT("Things drift 50% faster. Meteor showers twice as often."),
			{ 0.8f, 0.3f, 0.7f, 1.6f, 0.5f, 0.6f }, 7.0, 4.9, 0.85, 4.4, 0.36, 1.2, 1.35, 1.5,
			TEXT("mars"), TEXT("Mars"), TEXT("There is a rover on it. The rover is waving."), 6.4e23, 1.15, 44.f, 220,
			{ FColor(0x8A, 0x3A, 0x5A), FColor(0xC4, 0x55, 0x55), FColor(0xF2, 0xA6, 0x5E), FColor(0x5C, 0x25, 0x4A), FColor(0xFF, 0xD2, 0x5E),
				FColor(0xE8, 0x5D, 0x8A), FColor(0xE0, 0xA0, 0x48), FColor(0xD0, 0x5A, 0x78), FColor(0xFF, 0xA0, 0x90), FColor(0xFF, 0xF0, 0xC0), FColor(0x7A, 0x3E, 0x7A) } },
		{ TEXT("rings"), TEXT("The Rings"), TEXT("You can hear it from here. A low, patient hum."),
			TEXT("Everything pays half as much again. This is the last stop."),
			{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.7f }, 8.0, 5.0, 0.08, 5.0, 0.5, 1.25, 1.5, 1.0,
			TEXT("saturn"), TEXT("Saturn"), TEXT("Hook. Line. This."), 5.7e26, 1.3, 78.f, 1000,
			{ FColor(0x8A, 0x78, 0x66), FColor(0xC2, 0xA8, 0x80), FColor(0xF2, 0xE0, 0xB4), FColor(0x5E, 0x50, 0x58), FColor(0xE9, 0xA8, 0x20),
				FColor(0x3E, 0x7F, 0xB0), FColor(0x9A, 0xB8, 0x5E), FColor(0x5F, 0x94, 0x58), FColor(0xF6, 0xDC, 0xA8), FColor(0xFF, 0xF2, 0xD8), FColor(0x5A, 0x5C, 0x8C) } },
	};
	return T[FMath::Clamp(i, 0, SatNumSectors - 1)];
}

const FSatLureDef& FSatData::Lure(ESatLure L)
{
	static const FSatLureDef T[SatNumLures] = {
		{ TEXT("none"), TEXT("No lure"), TEXT("Take what comes."), -1, R::Ore, 0, 0 },
		{ TEXT("gravel"), TEXT("Bag of Gravel"), TEXT("Rock comes four times as often."), (int32)C::Rock, R::Ore, 3, 150 },
		{ TEXT("snowcone"), TEXT("Snow Cone"), TEXT("Ice comes four times as often."), (int32)C::Ice, R::Ice, 2, 150 },
		{ TEXT("horseshoe"), TEXT("Horseshoe"), TEXT("Metal comes four times as often."), (int32)C::Metal, R::Alloy, 2, 150 },
		{ TEXT("prism"), TEXT("Small Prism"), TEXT("Crystal comes four times as often."), (int32)C::Crystal, R::Crystal, 2, 150 },
		{ TEXT("plankton"), TEXT("Jar of Plankton"), TEXT("Living things come four times as often."), (int32)C::Life, R::Life, 2, 150 },
		{ TEXT("whistle"), TEXT("Whale Whistle"), TEXT("Big ones come three times as often. So do teapots."), (int32)C::Weird, R::Crystal, 4, 120 },
		{ TEXT("clover"), TEXT("Tin Clover"), TEXT("Golden catches come five times as often."), -1, R::Life, 6, 90 },
	};
	return T[FMath::Clamp((int32)L, 0, SatNumLures - 1)];
}

const TArray<FSatRankDef>& FSatData::Ranks()
{
	static const TArray<FSatRankDef> T = {
		{ 1.0e3, TEXT("a small car") }, { 6.0e3, TEXT("an elephant") }, { 4.0e4, TEXT("a loaded lorry") }, { 1.4e5, TEXT("a blue whale") },
		{ 4.2e5, TEXT("the Space Station") }, { 2.9e6, TEXT("a Moon rocket") }, { 1.01e7, TEXT("the Eiffel Tower") }, { 5.2e7, TEXT("the Titanic") },
		{ 3.3e8, TEXT("the Empire State Building") }, { 5.9e9, TEXT("the Great Pyramid") }, { 6.5e10, TEXT("the Three Gorges Dam") }, { 4.0e11, TEXT("everybody on Earth") },
		{ 1.0e13, TEXT("Comet 67P") }, { 1.6e14, TEXT("Mount Everest") }, { 1.5e15, TEXT("Deimos") }, { 1.07e16, TEXT("Phobos") }, { 5.3e17, TEXT("Epimetheus") },
		{ 5.6e18, TEXT("Hyperion") }, { 3.7e19, TEXT("Mimas") }, { 2.6e20, TEXT("Vesta") }, { 1.6e21, TEXT("Charon") }, { 1.3e22, TEXT("Pluto") },
		{ 7.3e22, TEXT("the Moon") }, { 3.3e23, TEXT("Mercury") }, { 6.4e23, TEXT("Mars") }, { 4.9e24, TEXT("Venus") }, { 6.0e24, TEXT("the Earth") },
		{ 8.7e25, TEXT("Uranus") }, { 1.0e26, TEXT("Neptune") }, { 5.7e26, TEXT("Saturn") }, { 1.9e27, TEXT("Jupiter") }, { 2.0e30, TEXT("the Sun") },
	};
	return T;
}

int32 FSatData::RankOf(double Mass)
{
	const TArray<FSatRankDef>& T = Ranks();
	int32 i = 0;
	while (i + 1 < T.Num() && Mass >= T[i + 1].Mass) ++i;
	return i;
}

const FSatHatDef& FSatData::Hat(int32 i)
{
	static const FSatHatDef T[SatNumHats] = {
		{ TEXT("bucket"), TEXT("Bucket Hat"), 0, TEXT("Regulation headgear.") },
		{ TEXT("cone"), TEXT("Traffic Cone"), 4, TEXT("Keep left.") },
		{ TEXT("party"), TEXT("Party Hat"), 4, TEXT("It is always somebody's birthday.") },
		{ TEXT("straw"), TEXT("Straw Hat"), 6, TEXT("For very sunny vacuums.") },
		{ TEXT("chef"), TEXT("Chef's Hat"), 6, TEXT("Tonight: hailstone soup.") },
		{ TEXT("propeller"), TEXT("Propeller Beanie"), 8, TEXT("Does not help you fly. We checked.") },
		{ TEXT("tophat"), TEXT("Top Hat"), 10, TEXT("For formal impacts.") },
		{ TEXT("viking"), TEXT("Horned Helmet"), 12, TEXT("Historically inaccurate in several ways.") },
		{ TEXT("pirate"), TEXT("Tricorne"), 14, TEXT("What be a planet but a slow ship?") },
		{ TEXT("ducky"), TEXT("Duck"), 16, TEXT("It is just sitting there.") },
		{ TEXT("teacosy"), TEXT("Teapot"), 18, TEXT("Nobody can prove you are not wearing it.") },
		{ TEXT("wizard"), TEXT("Wizard Hat"), 22, TEXT("Any sufficiently advanced hat.") },
		{ TEXT("crown"), TEXT("Crown"), 30, TEXT("Ruler of all you can walk around in a minute.") },
		{ TEXT("saturn"), TEXT("Small Saturn"), 0, TEXT("Land Saturn to earn it.") },
	};
	return T[FMath::Clamp(i, 0, SatNumHats - 1)];
}

const FSatTradeDef& FSatData::Trade(ESatTrade Which)
{
	static const FSatTradeDef T[SatNumTrades] = {
		{ TEXT("trade_angler"), TEXT("Angler"), TEXT("Swing power +60%, and your line holds 2 more things."),
			TEXT("Second Wind"), TEXT("For 8 s your line cannot tear and you swing three times as hard."), 60.f, 8.f },
		{ TEXT("trade_engineer"), TEXT("Engineer"), TEXT("Machines within 14 m of you run at double speed. You can stand on them."),
			TEXT("Overdrive"), TEXT("Every machine runs six times as fast for 12 s."), 75.f, 12.f },
		{ TEXT("trade_magpie"), TEXT("Magpie"), TEXT("Every haul of yours is magnetic. You run 20% faster, and your chunks are worth 30% more."),
			TEXT("Big Hoover"), TEXT("Everything light enough within 20 m of your aim flies onto your line."), 45.f, 1.5f },
		{ TEXT("trade_stargazer"), TEXT("Stargazer"), TEXT("Things you point at (middle mouse) pay 40% more. The frenzy bar fills 30% faster for the whole crew."),
			TEXT("Make a Wish"), TEXT("A golden shoal drifts past, close by."), 90.f, 1.f },
	};
	return T[FMath::Clamp((int32)Which, 0, SatNumTrades - 1)];
}

const FSatFeatDef& FSatData::Feat(int32 i)
{
	static const FSatFeatDef T[SatNumFeats] = {
		{ TEXT("Bite!"), TEXT("Bring down your first haul."), 1 },
		{ TEXT("Boot Camp"), TEXT("Bring down an Old Boot."), 1 },
		{ TEXT("Quality Control"), TEXT("Slam a full line."), 1 },
		{ TEXT("Load Bearing"), TEXT("Slam 50 full lines."), 3 },
		{ TEXT("Gold Fish"), TEXT("Bring down something golden."), 2 },
		{ TEXT("Taste the Rainbow"), TEXT("Bring down something Cosmic."), 4 },
		{ TEXT("Pancake"), TEXT("Get flattened."), 1 },
		{ TEXT("Crêpe Suzette"), TEXT("Get flattened 25 times between you."), 3 },
		{ TEXT("Conkers"), TEXT("Crash your haul into a friend's haul."), 1 },
		{ TEXT("Ridiculous"), TEXT("Slam a line with half as many things again as it can hold."), 4 },
		{ TEXT("Hole in One"), TEXT("Bring a haul down in a Crusher Bowl."), 1 },
		{ TEXT("Industrial Revolution"), TEXT("Have six machines on the planet."), 2 },
		{ TEXT("Moonlighting"), TEXT("Moor your first moon."), 2 },
		{ TEXT("Full Dance Card"), TEXT("Have three moons at once."), 3 },
		{ TEXT("Astronomer"), TEXT("Finish a constellation."), 2 },
		{ TEXT("Atlas"), TEXT("Light every star on the chart."), 5 },
		{ TEXT("On a Roll"), TEXT("Reach a streak of 20."), 2 },
		{ TEXT("Rush Hour"), TEXT("Bring down 1,000 things."), 1 },
		{ TEXT("Spring Clean"), TEXT("Bring down 20,000 things."), 4 },
		{ TEXT("Weather Report"), TEXT("Catch 10 meteors in one shower."), 2 },
		{ TEXT("Contractor"), TEXT("Finish 25 contracts."), 3 },
		{ TEXT("Big Game"), TEXT("Break a giant."), 2 },
		{ TEXT("Teapot Theology"), TEXT("Bring down Russell's Teapot."), 2 },
		{ TEXT("Collector"), TEXT("Fill in half of the Almanac."), 4 },
		{ TEXT("Completionist"), TEXT("Fill in all of the Almanac."), 10 },
		{ TEXT("Halley Bopped"), TEXT("Land Halley's Comet."), 5 },
		{ TEXT("Definition of a Planet"), TEXT("Land Pluto."), 8 },
		{ TEXT("Life on Mars"), TEXT("Land Mars."), 10 },
		{ TEXT("Hook, Line"), TEXT("Land Saturn."), 25 },
		{ TEXT("Good Shepherd"), TEXT("Pat 50 sheep."), 3 },
	};
	return T[FMath::Clamp(i, 0, SatNumFeats - 1)];
}

double FSatData::StatBase(ESatStat St)
{
	switch (St)
	{
	case ESatStat::Power: return 10.0;       // what one swing of ordinary speed knocks loose
	case ESatStat::Reach: return 52.0;       // metres
	case ESatStat::Strain: return 1.0;       // how slowly an overloaded line tears
	case ESatStat::CastSpeed: return 120.0;  // metres per second
	case ESatStat::HookSize: return 1.0;
	case ESatStat::CritPower: return 1.0;
	case ESatStat::Line: return 5.0;         // things on the line before it tears
	case ESatStat::PerThing: return 0.10;    // what every further thing adds to all of them
	case ESatStat::Skewer: return 1.0;       // things one throw goes through
	case ESatStat::Magnet: return 5.0;       // metres
	case ESatStat::Run: return 8.0;
	case ESatStat::Jump: return 7.0;
	case ESatStat::Plots: return 2.0;
	case ESatStat::CrusherBonus: return 1.5;
	case ESatStat::MoonSlots: return 0.0;
	case ESatStat::Sky: return 66.0;         // things in the sky for one player
	case ESatStat::Luck: return 0.007;       // chance of golden
	case ESatStat::BigOnes: return 1.0;
	case ESatStat::StreakMax: return 20.0;   // hauls
	case ESatStat::StreakGain: return 1.0;
	case ESatStat::TeamBonus: return 0.25;
	case ESatStat::DroneRate: return 0.0;    // things per second
	case ESatStat::Offline: return 0.5;
	case ESatStat::StartMass: return 3.0;    // log10 of kg
	case ESatStat::FrenzyTime: return 10.0;  // seconds
	default: return 1.0;
	}
}
