// What is on the screen while you play.
#include "UI/SatUi.h"

#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "Core/SatSwing.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Net/SatOnline.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"

using namespace SatInk;

namespace
{
	FLinearColor GradeColour(ESatGrade Gr)
	{
		switch (Gr)
		{
		case ESatGrade::Torn: return Hex(0xFF7A5C);
		case ESatGrade::Full: return Gold;
		case ESatGrade::Over: return Hex(0xFF9A3D);
		case ESatGrade::Mad: return Hex(0xFF5FA8);
		default: return Hex(0xCFE3EA);
		}
	}
	/** How many knocks something takes, as a colour */
	FLinearColor HitsColour(int32 N) { return N <= 1 ? Hex(0x8FE59B) : N <= 3 ? Cream : N <= 8 ? Gold : N <= 20 ? Warn : Hex(0xFF7A5C); }
	FString Dist(double Metres) { return FString::Printf(TEXT("%d m"), FMath::RoundToInt32(Metres)); }
	struct FEventLook { const TCHAR* Icon; const TCHAR* Name; uint32 Colour; };
	FEventLook EventLook(ESatEvent E)
	{
		switch (E)
		{
		case ESatEvent::Migration: return { TEXT("fx_critter"), TEXT("Migration"), 0x7CCB5B };
		case ESatEvent::Junk: return { TEXT("warning"), TEXT("Junk field"), 0xB9C0D9 };
		case ESatEvent::Golden: return { TEXT("fx_golden"), TEXT("Golden shoals"), 0xF0B429 };
		case ESatEvent::Comet: return { TEXT("fx_speed"), TEXT("Comet rush"), 0x7FD6F2 };
		default: return { TEXT("fx_shower"), TEXT("Meteor shower"), 0xF08A3C };
		}
	}
}

void SSatRoot::Hud(FSatCanvas& U)
{
	const bool bPanel = Panel != ESatPanel::None;
	HudWorld(U);
	if (!bPanel && !bAway)
	{
		HudLine(U);
		HudAim(U);
	}
	// the plates at the sides make room for a panel
	const float Side = bPanel && Panel != ESatPanel::Menu ? 1.f - FMath::Clamp(PanelIn * 1.6f, 0.f, 1.f) : 1.f;
	if (Side > 0.01f) { U.Alpha = Side; HudPlanet(U); HudContracts(U); U.Alpha = 1.f; }
	HudFeed(U);
	if (!bPanel) { HudWhopper(U); HudTop(U); HudKeys(U); if (!bAway) { HudBuy(U); HudCard(U); HudHints(U); } }
	HudBanner(U);
}

// ---------------------------------------------------------------- top left: the planet and what we own

void SSatRoot::HudPlanet(FSatCanvas& U)
{
	const double Mass = U.Roll(SatId(TEXT("mass")), G->Run.Mass, 7.f);
	const TArray<FSatRankDef>& Ranks = FSatData::Ranks();
	const int32 Rank = FSatData::RankOf(G->Run.Mass);
	const bool bLast = Rank + 1 >= Ranks.Num();
	const FSatSectorDef& Sector = FSatData::Sector(G->Run.Sector);
	const double Needs = FSatRules::WhopperNeeds(G->Run);
	const bool bGoal = G->Run.Tier() >= 1;
	const FSatRect R(26.f, 22.f, 388.f, bGoal ? 170.f : 132.f);
	U.Plate(R, 16.f, 0.76f);

	// a small planet that fills up towards the next rank
	const FVector2f O(R.X + 48.f, R.Y + 48.f);
	const float Kick = U.Pulse(SatId(TEXT("massp")), G->Run.Mass);
	const FLinearColor Mid = FLinearColor::FromSRGBColor(Sector.Palette.Mid), High = FLinearColor::FromSRGBColor(Sector.Palette.High);
	U.Disc(O, 31.f + 3.f * Kick, Mix(Mid, Night, 0.55f));
	U.Disc(O, 27.f + 3.f * Kick, Mid);
	U.Disc(O + FVector2f(-6.f, -7.f), 15.f + 1.5f * Kick, Mix(Mid, High, 0.7f));
	U.Arc(O, 37.f, -58.f, 122.f, Fade(Brass, 0.9f), 2.6f);
	U.Disc(O + FVector2f(FMath::Sin(Clock * 0.5f), -FMath::Cos(Clock * 0.5f)) * 37.f, 4.f, Cream);

	const float Tx = R.X + 98.f;
	const float Mw = U.Text(SatFormat::Mass(Mass), Tx, R.Y + 36.f, ESatFont::Head, 36.f, Mix(Cream, Gold, Kick));
	if (G->LiveMassRate > 0.0) U.Text(TEXT("+") + SatFormat::Mass(G->LiveMassRate) + TEXT("/s"), Tx + Mw + 14.f, R.Y + 39.f, ESatFont::Semi, 17.f, Hex(0xA9C4CE));
	U.Fit(FString::Printf(TEXT("Heavier than %s"), Ranks[Rank].Name), Tx, R.Y + 68.f, 276.f, ESatFont::Italic, 20.f, Sand);

	auto Goal = [&](float Y, double From, double To, const FString& Name, const FString& Amount, const FLinearColor& Fill, float Thick)
	{
		const double K = FMath::LogX(10.0, FMath::Max(Mass, 1.0) / From) / FMath::Max(1e-6, FMath::LogX(10.0, To / From));
		U.Bar(FSatRect(R.X + 18.f, Y, R.W - 36.f, Thick), (float)K, Fill, Hex(0x000000, 0.45f));
		const float Aw = U.Width(Amount, ESatFont::Semi, 15.f);
		U.Fit(Name, R.X + 18.f, Y + Thick + 12.f, R.W - 50.f - Aw, ESatFont::Medium, 15.f, Hex(0xBFD0D6));
		U.Text(Amount, R.R() - 18.f, Y + Thick + 12.f, ESatFont::Semi, 15.f, Hex(0xBFD0D6), 2);
	};
	if (!bLast) Goal(R.Y + 90.f, Ranks[Rank].Mass, Ranks[Rank + 1].Mass, FString::Printf(TEXT("Next: %s"), Ranks[Rank + 1].Name), SatFormat::Mass(Ranks[Rank + 1].Mass), Gold, 9.f);
	if (bGoal)
	{
		const bool bReady = FSatRules::WhopperReady(G->Run);
		Goal(R.Y + 131.f, 1000.0, Needs, bReady ? FString::Printf(TEXT("%s can be called"), Sector.WhopperName) : FString::Printf(TEXT("Call %s at"), Sector.WhopperName), SatFormat::Mass(Needs), bReady ? Mix(Coral, Gold, 0.5f + 0.5f * FMath::Sin(Clock * 4.f)) : Coral, 6.f);
	}

	// resources, as soon as the first of a kind was picked up
	int32 N = 0;
	for (int32 i = 0; i < SatNumRes; ++i) if (G->Run.Earned.V[i] > 0.0) ++N;
	if (N == 0) return;
	const float Row = 37.f;
	const FSatRect Q(R.X, R.B() + 10.f, 236.f, N * Row + 14.f);
	U.Plate(Q, 14.f, 0.72f);
	float Y = Q.Y + 7.f + Row * 0.5f;
	for (int32 i = 0; i < SatNumRes; ++i)
	{
		if (G->Run.Earned.V[i] <= 0.0) continue;
		const FSatResDef& D = FSatData::Res((ESatRes)i);
		const FLinearColor Col = FLinearColor::FromSRGBColor(D.Colour);
		const double V = U.Roll(SatId(TEXT("res"), i), G->Run.Purse.V[i], 11.f);
		const float P = U.Pulse(SatId(TEXT("resp"), i), G->Run.Purse.V[i]) * (G->LiveRate.V[i] > 0.0 ? 0.35f : 1.f);
		U.Icon(D.Id, Q.X + 27.f, Y, 27.f + 5.f * P, Col);
		U.Text(SatFormat::Number(V), Q.X + 50.f, Y, ESatFont::Bold, 25.f + 1.5f * P, Mix(Cream, Col, P * 0.8f));
		if (G->LiveRate.V[i] > 0.0) U.Text(SatFormat::Rate(G->LiveRate.V[i]), Q.R() - 14.f, Y + 1.f, ESatFont::Semi, 16.f, G->Now() < G->OverdriveEnd ? Gold : Hex(0x9FBAC4), 2);
		Y += Row;
	}
}

// ---------------------------------------------------------------- top middle: frenzy, streak, what is going on in the sky

void SSatRoot::HudTop(FSatCanvas& U)
{
	TopEnd = 74.f;
	if (Sky && Sky->Whopper.Phase != ESatWhop::None) return;
	const double Now = G->Now();
	const float Cx = U.Size.X * 0.5f;
	float Y = 24.f;

	// the bar that every hit fills
	const bool bMad = G->Frenzy();
	const float Seen = U.Warm(SatId(TEXT("fever")), bMad || G->Meta.TotalHauls >= 2, 5.f);
	if (Seen > 0.02f)
	{
		U.Alpha = Seen;
		const float Full = (float)FMath::Max(1.0, G->Stats[ESatStat::FrenzyTime]);
		const float Left = (float)FMath::Clamp((G->FrenzyEnd - Now) / Full, 0.0, 1.0);
		const float V = (float)U.Roll(SatId(TEXT("feverv")), bMad ? Left : FMath::Clamp(G->Fever, 0.f, 1.f), bMad ? 30.f : 10.f);
		const float Kick = bMad ? 0.5f + 0.5f * FMath::Sin(Clock * 11.f) : U.Pulse(SatId(TEXT("feverp")), FMath::FloorToDouble(G->Fever * 40.0));
		const float W = 430.f, H = bMad ? 26.f : 15.f;
		const FSatRect R(Cx - W * 0.5f, Y + (bMad ? 4.f : 9.f), W, H);
		U.Box(R.Inset(-5.f), Hex(0x0E1C29, 0.78f), (H + 10.f) * 0.5f, bMad ? Mix(Gold, White, Kick * 0.6f) : Hex(0x9FC3CF, 0.18f), bMad ? 2.6f : 1.4f);
		U.Bar(R, V, bMad ? Mix(Gold, Hex(0xFF7A3D), Kick) : Mix(Mix(Hex(0x5FD0E8), Gold, V), White, Kick * 0.35f), Hex(0x000000, 0.45f));
		U.Disc(FVector2f(R.X - 4.f, R.Cy()), 20.f + 3.f * Kick, bMad ? Gold : Hex(0x21404F), Night, 2.f);
		U.Icon(TEXT("fx_critter"), R.X - 4.f, R.Cy(), 27.f, bMad ? Night : Mix(Cream, Gold, V));
		if (bMad)
		{
			// dark letters on the full part of the bar, bright ones where it has run dry
			const FString T = FString::Printf(TEXT("Feeding frenzy   everything x2   %d"), FMath::CeilToInt32(FMath::Max(0.0, G->FrenzyEnd - Now)));
			const float Edge = R.W * V;
			U.PushClip(FSatRect(R.X, R.Y, Edge, R.H)); U.Text(T, Cx + 8.f, R.Cy() - 0.5f, ESatFont::Extra, 19.f, Night, 1); U.PopClip();
			U.PushClip(FSatRect(R.X + Edge, R.Y, R.W - Edge, R.H)); U.Text(T, Cx + 8.f, R.Cy() - 0.5f, ESatFont::Extra, 19.f, Gold, 1); U.PopClip();
		}
		else if (V > 0.78f) U.Text(TEXT("Frenzy soon"), Cx, R.Cy() - 0.5f, ESatFont::Extra, 14.f, Night, 1);
		Y += 52.f;
		U.Alpha = 1.f;
	}

	struct FChip { FString Icon, Text; FLinearColor Colour; float Left; double Beat; };
	TArray<FChip, TInlineAllocator<4>> Chips;
	if (G->Streak >= 2.f) Chips.Add({ TEXT("fx_streak"), FString::Printf(TEXT("Streak %d   +%d%%"), FMath::FloorToInt32(G->Streak), FMath::RoundToInt32(G->Streak * 2.f)), Coral, (float)FMath::Clamp((G->StreakEnd - Now) / 25.0, 0.0, 1.0), G->Streak });
	if (G->Event)
	{
		const FEventLook E = EventLook((ESatEvent)G->Event);
		Chips.Add({ E.Icon, Now < G->EventStart ? FString::Printf(TEXT("%s coming"), E.Name) : FString::Printf(TEXT("%s %s"), E.Name, *SatFormat::Time(FMath::Max(0.0, G->EventEnd - Now))), Hex(E.Colour), (float)FMath::Clamp((G->EventEnd - Now) / FMath::Max(1.0, G->EventEnd - G->EventStart), 0.0, 1.0), 0.0 });
	}
	if (G->Run.Lure) Chips.Add({ TEXT("tab_lures"), FString::Printf(TEXT("%s %s"), FSatData::Lure((ESatLure)G->Run.Lure).Name, *SatFormat::Time(G->Run.LureLeft)), Sea, FMath::Clamp(G->Run.LureLeft / FMath::Max(1.f, FSatRules::LureSeconds(G->Stats, (ESatLure)G->Run.Lure)), 0.f, 1.f), 0.0 });
	if (Now < G->OverdriveEnd) Chips.Add({ TEXT("fx_time"), FString::Printf(TEXT("Overdrive %s"), *SatFormat::Time(G->OverdriveEnd - Now)), Gold, (float)FMath::Clamp((G->OverdriveEnd - Now) / 12.0, 0.0, 1.0), 0.0 });
	if (!Chips.Num()) return;
	const float H = 40.f, Gap = 12.f;
	TopEnd = Y + H;
	float Total = -Gap;
	for (const FChip& X : Chips) Total += U.Width(X.Text, ESatFont::Bold, 19.f) + 66.f + Gap;
	float X0 = Cx - Total * 0.5f;
	for (const FChip& X : Chips)
	{
		const float W = U.Width(X.Text, ESatFont::Bold, 19.f) + 66.f;
		const float P = X.Beat > 0.0 ? U.Pulse(SatId(TEXT("streakp")), X.Beat) : 0.f;
		const FSatRect R(X0, Y, W, H);
		U.Plate(R, 20.f, 0.76f);
		U.Icon(X.Icon, R.X + 24.f, R.Cy() - 1.f, 24.f + 8.f * P, X.Colour);
		U.Text(X.Text, R.X + 44.f, R.Cy() - 1.f, ESatFont::Bold, 19.f, Mix(Cream, X.Colour, P));
		U.Bar(FSatRect(R.X + 18.f, R.B() - 6.f, W - 36.f, 3.f), X.Left, X.Colour, Hex(0x000000, 0.4f));
		X0 += W + Gap;
	}
}

// ---------------------------------------------------------------- top right: contracts and crew

void SSatRoot::HudContracts(FSatCanvas& U)
{
	const float W = 322.f, X = U.Size.X - 26.f - W;
	float Y = 22.f;
	for (const FSatContract& K : G->Run.Contracts)
	{
		const FSatRect R(X, Y, W, 64.f);
		U.Plate(R, 13.f, 0.72f);
		const float Done = FMath::Clamp(K.Have / FMath::Max(K.Need, 0.01f), 0.f, 1.f);
		const float P = U.Pulse(SatId(TEXT("con"), K.Serial), K.Have);
		static const TCHAR* const Icons[(int32)ESatContractKind::Num] = { TEXT("up_hook"), TEXT(""), TEXT("up_line"), TEXT("fx_softspot"), TEXT("m_crusher"), TEXT("fx_value"), TEXT("fx_team"), TEXT("fx_golden"), TEXT("mass"), TEXT("fx_streak"), TEXT("fx_whopper"), TEXT("warning") };
		const FSatClassDef& Cl = FSatData::Class((ESatClass)FMath::Min<int32>(K.Param, SatNumClasses - 1));
		const bool bClass = K.Kind == (uint8)ESatContractKind::CatchClass;
		U.Icon(bClass ? FString(Cl.Id) : FString(Icons[FMath::Min<int32>(K.Kind, (int32)ESatContractKind::Num - 1)]), R.X + 27.f, R.Y + 25.f, 28.f + 5.f * P, bClass ? FLinearColor::FromSRGBColor(Cl.Colour) : Sand);
		U.Fit(FSatRules::ContractText(K), R.X + 50.f, R.Y + 19.f, W - 64.f, ESatFont::Semi, 18.f, Cream);
		// what it pays
		const FSatPurse Pay = FSatRules::ContractPay(G->Run, G->Stats, K);
		const FSatResDef& Res = FSatData::Res((ESatRes)FMath::Min<int32>(K.PayRes, SatNumRes - 1));
		float Rx = R.R() - 14.f;
		const FString Pe = FString::FromInt(K.Pearls);
		Rx -= U.Text(Pe, Rx, R.Y + 40.f, ESatFont::Bold, 16.f, Cream, 2);
		U.Icon(TEXT("pearl"), Rx - 11.f, R.Y + 40.f, 16.f, Hex(0xE9DDF5));
		Rx -= 28.f;
		Rx -= U.Text(SatFormat::Number(Pay.V[FMath::Min<int32>(K.PayRes, SatNumRes - 1)]), Rx, R.Y + 40.f, ESatFont::Bold, 16.f, Cream, 2);
		U.Icon(Res.Id, Rx - 11.f, R.Y + 40.f, 16.f, FLinearColor::FromSRGBColor(Res.Colour));
		const FString Count = K.Kind == (uint8)ESatContractKind::GainMass ? FString::Printf(TEXT("%d / %d%%"), FMath::FloorToInt32(K.Have), FMath::RoundToInt32(K.Need)) : FString::Printf(TEXT("%d / %d"), FMath::FloorToInt32(K.Have + 0.01f), FMath::RoundToInt32(K.Need));
		U.Text(Count, R.X + 50.f, R.Y + 40.f, ESatFont::Semi, 16.f, Hex(0xBFD0D6));
		U.Bar(FSatRect(R.X + 14.f, R.B() - 10.f, W - 28.f, 4.f), Done, Sea, Hex(0x000000, 0.4f));
		Y += R.H + 8.f;
	}
	// friends
	if (G->Crew() > 1)
	{
		Y += 4.f;
		for (int32 s = 0; s < SatMaxPlayers; ++s)
		{
			const ASatPlayerState* P = G->PlayerInSlot(s);
			if (!P || P == Me) continue;
			const FLinearColor Col = FLinearColor::FromSRGBColor(P->Colour());
			const FSatRect R(U.Size.X - 26.f - 232.f, Y, 232.f, 38.f);
			U.Plate(R, 19.f, 0.66f);
			U.Disc(FVector2f(R.X + 20.f, R.Cy()), 13.f, Col);
			U.Icon(FSatData::Trade(P->TradeKind()).Id, R.X + 20.f, R.Cy(), 18.f, Night);
			U.Fit(P->GetPlayerName(), R.X + 42.f, R.Cy(), 128.f, ESatFont::Semi, 19.f, Cream);
			const double Left = P->AbilityReady - G->Now();
			if (P->AbilityOn(G->Now())) U.Icon(TEXT("fx_quality"), R.R() - 22.f, R.Cy(), 20.f, Gold, Clock * 90.f);
			else if (Left > 0.0) U.Text(SatFormat::Time(Left), R.R() - 14.f, R.Cy(), ESatFont::Semi, 16.f, Hex(0x9FBAC4), 2);
			else U.Icon(TEXT("check"), R.R() - 22.f, R.Cy(), 17.f, Hex(0x8FD694));
			Y += 44.f;
		}
	}
}

// ---------------------------------------------------------------- bottom right: ability and shops

int32 SSatRoot::AffordableUpgrades() const
{
	int32 N = 0;
	for (int32 i = 0; i < SatNumUpgrades; ++i) if (FSatRules::UpgradeUnlocked(G->Run, (ESatUpgrade)i) && FSatRules::UpgradeAffordable(G->Run, (ESatUpgrade)i, 1) > 0) ++N;
	return N;
}

int32 SSatRoot::AffordableStars() const
{
	if (!G->Stats.Has(ESatFlag::Chart)) return 0;
	int32 N = 0;
	for (int32 i = 0; i < SatNumChart; ++i) if (!G->Run.HasStar(i) && FSatRules::StarReachable(G->Run, i) && G->Run.Purse.Covers(FSatRules::StarCost(G->Run, G->Stats, i))) ++N;
	return N;
}

int32 SSatRoot::AffordableMachines() const
{
	if (!G->Stats.Has(ESatFlag::Build)) return 0;
	int32 N = 0;
	for (int32 i = 1; i < SatNumMachines; ++i)
	{
		const ESatMachine M = (ESatMachine)i;
		if (!FSatRules::MachineUnlocked(G->Run, G->Meta, M)) continue;
		const bool bPlace = FSatRules::UsedPlots(G->Run) < FSatRules::Plots(G->Run, G->Stats) && G->Run.Purse.Covers(FSatRules::PlaceCost(G->Run, M));
		const bool bLevel = G->Run.Level(M) > 0 && G->Run.CountPlaced(M) > 0 && FSatRules::MachineAffordable(G->Run, M, 1) > 0;
		if (bPlace || bLevel) ++N;
	}
	return N;
}

void SSatRoot::HudKeys(FSatCanvas& U)
{
	BadgeLeft -= Dt;
	if (BadgeLeft <= 0.f) { BadgeLeft = 0.25f; BadgeUp = AffordableUpgrades(); BadgeStar = AffordableStars(); BadgeMach = AffordableMachines(); }
	const float Y = U.Size.Y - 78.f;
	float X = U.Size.X - 76.f;

	// the ability of this trade
	if (Me)
	{
		const FSatTradeDef& T = FSatData::Trade(Me->TradeKind());
		const double Now = G->Now(), Left = Me->AbilityReady - Now;
		const double Full = FMath::Max(1.0, T.Cooldown * G->Stats[ESatStat::Cooldown]);
		const bool bOn = Me->AbilityOn(Now), bReady = Left <= 0.0;
		const FLinearColor Col = FLinearColor::FromSRGBColor(Me->Colour());
		const FVector2f O(X, Y - 6.f);
		const float Pop = U.Pulse(SatId(TEXT("ability")), bReady ? 1.0 : 0.0);
		U.Disc(O, 41.f, Hex(0x0E1C29, 0.8f), Hex(0x9FC3CF, 0.2f), 1.5f);
		U.Disc(O, 34.f + 5.f * Pop, bReady || bOn ? Col : Mix(Col, Night, 0.72f));
		U.Icon(T.Id, O.X, O.Y, 42.f, bReady || bOn ? Night : Fade(Cream, 0.55f));
		if (bOn) U.Arc(O, 38.f, 0.f, 360.f * (float)((Me->AbilityEnd - Now) / FMath::Max(0.1f, T.Duration)), Gold, 5.f);
		else if (!bReady) { U.Arc(O, 38.f, 0.f, 360.f * (float)(1.0 - Left / Full), Col, 5.f); U.Text(FString::Printf(TEXT("%d"), FMath::CeilToInt32(Left)), O.X, O.Y, ESatFont::Extra, 28.f, Cream, 1, 2.f); }
		else U.Arc(O, 38.f, 0.f, 359.f, Mix(Col, White, 0.35f + 0.25f * FMath::Sin(Clock * 3.f)), 4.f);
		U.Key(KeyText(ESatKey::Ability), O.X, O.Y + 50.f, 15.f);
		U.Text(T.Ability, O.X, O.Y - 56.f, ESatFont::Semi, 16.f, bReady ? Cream : Fade(Cream, 0.6f), 1, 1.f);
	}
	X -= 92.f;
	// the boomerang, once there is one
	if (Pn && G->Stats.Has(ESatFlag::Boomerang))
	{
		const FVector2f O(X, Y);
		const bool bReady = Pn->BoomWait <= 0.f && !Pn->bBoomOut;
		const float Pop = U.Pulse(SatId(TEXT("boom")), bReady ? 1.0 : 0.0);
		U.Disc(O, 31.f, Hex(0x0E1C29, 0.8f), Hex(0x9FC3CF, 0.2f), 1.5f);
		U.Icon(TEXT("fx_boomerang"), O.X, O.Y, 34.f + 8.f * Pop, bReady ? Cream : Fade(Cream, 0.35f), Pn->bBoomOut ? Clock * 720.f : 0.f);
		U.Arc(O, 28.f, 0.f, bReady ? 359.f : 360.f * FMath::Clamp(1.f - Pn->BoomWait / ASatPawn::BoomRest, 0.f, 1.f), bReady ? Gold : Hex(0x9FC3CF, 0.7f), 3.5f);
		U.Key(KeyText(ESatKey::Cut), O.X, O.Y + 39.f, 15.f);
		X -= 78.f;
	}
	auto Tile = [&](const TCHAR* Icon, const FString& Key, int32 Badge, bool bOpen, const FLinearColor& Col)
	{
		const FSatRect R = FSatRect::Mid(X, Y - 4.f, 58.f, 58.f);
		U.Box(R, Hex(0x0E1C29, bOpen ? 0.8f : 0.45f), 15.f, Hex(0x9FC3CF, 0.18f), 1.4f);
		U.Icon(bOpen ? Icon : TEXT("lock"), R.Cx(), R.Cy(), bOpen ? 34.f : 22.f, bOpen ? Mix(Cream, Col, Badge > 0 ? 0.75f : 0.f) : Fade(Cream, 0.35f));
		if (!Key.IsEmpty()) U.Key(Key, R.Cx(), R.B() + 14.f, 15.f);
		if (Badge > 0)
		{
			const float B = 1.f + 0.06f * FMath::Sin(Clock * 5.f);
			U.Disc(FVector2f(R.R() - 4.f, R.Y + 4.f), 13.f * B, Coral, Night, 2.f);
			U.Text(FString::FromInt(Badge), R.R() - 4.f, R.Y + 4.f, ESatFont::Extra, 17.f, White, 1);
		}
		X -= 72.f;
	};
	// with a gamepad everything is behind one button
	const bool bPad = C && C->UsingPad();
	Tile(TEXT("tab_chart"), bPad ? FString() : KeyText(ESatKey::Chart), BadgeStar, G->Stats.Has(ESatFlag::Chart), Gold);
	Tile(TEXT("tab_build"), bPad ? FString() : KeyText(ESatKey::Build), BadgeMach, G->Stats.Has(ESatFlag::Build), Gold);
	Tile(TEXT("tab_workshop"), KeyText(ESatKey::Workshop), 0, true, Gold);
	RightEdge = X + 30.f;
}

// ---------------------------------------------------------------- bottom middle: the shop you never have to open

void SSatRoot::HudBuy(FSatCanvas& U)
{
	if (!C || !Pn || Pn->Tool != ESatTool::Rod) return;
	if (Sky && (Sky->Whopper.Phase == ESatWhop::Heave || Sky->Whopper.Phase == ESatWhop::Falling)) return;
	const float In = U.Warm(SatId(TEXT("buystrip")), G->Meta.TotalHauls > 0 || G->Run.Hauls > 0, 5.f);
	if (In < 0.02f) return;
	const float Gap = 8.f, H = 80.f;
	const float W = FMath::Clamp((U.Size.X - 880.f) / SatNumUpgrades - Gap, 84.f, 112.f);
	const float All = SatNumUpgrades * (W + Gap) - Gap;
	float X = FMath::Min(U.Size.X * 0.5f - All * 0.5f, RightEdge - 16.f - All);
	const float Y = U.Size.Y - 22.f - H + (1.f - In) * 120.f;
	const bool bPad = C->UsingPad();
	for (int32 i = 0; i < SatNumUpgrades; ++i, X += W + Gap)
	{
		const ESatUpgrade K = (ESatUpgrade)i;
		const FSatUpgradeDef& D = FSatData::Upgrade(K);
		const bool bOpen = FSatRules::UpgradeUnlocked(G->Run, K);
		const int32 Level = G->Run.Level(K);
		const float Shake = (float)FMath::Clamp(1.0 - (G->Now() - C->Refused[i]) * 3.2, 0.0, 1.0);
		const float Pop = U.Pulse(SatId(TEXT("buyp"), i), Level);
		const FSatRect R(X + FMath::Sin(Clock * 60.f) * 5.f * Shake, Y - 7.f * Pop, W, H);
		if (!bOpen)
		{
			// what is still to come
			U.Box(R.Inset(2.f), Hex(0x0E1C29, 0.34f), 13.f, Hex(0x9FC3CF, 0.12f), 1.2f);
			U.Icon(TEXT("lock"), R.Cx(), R.Cy() - 9.f, 20.f, Fade(Cream, 0.28f));
			const double Need = FSatRules::UnlockMass(D.Unlock);
			U.Fit(G->Run.BestMass < Need * 0.9999 ? SatFormat::Mass(Need) : FString(TEXT("not yet")), R.Cx(), R.Cy() + 17.f, W - 10.f, ESatFont::Semi, 14.f, Fade(Cream, 0.34f), 1);
			continue;
		}
		const bool bMax = Level >= D.Max;
		const FSatPurse Price = FSatRules::UpgradeCost(G->Run, K, 1);
		int32 Res = 0;
		for (int32 r = 0; r < SatNumRes; ++r) if (Price.V[r] > Price.V[Res]) Res = r;
		const FSatResDef& Rd = FSatData::Res((ESatRes)Res);
		const FLinearColor Col = FLinearColor::FromSRGBColor(Rd.Colour);
		const bool bCan = !bMax && G->Run.Purse.Covers(Price);
		const float Part = bMax ? 0.f : (float)FMath::Clamp(G->Run.Purse.V[Res] / FMath::Max(Price.V[Res], 1e-9), 0.0, 1.0);
		const float Lit = U.Warm(SatId(TEXT("buyl"), i), bCan, 12.f);
		const float Beat = bCan ? 0.5f + 0.5f * FMath::Sin(Clock * 5.f - i * 0.7f) : 0.f;
		U.Box(R, Mix(Mix(Hex(0x0E1C29, 0.80f), Hex(0x2B4A3A, 0.92f), Lit), Bad, Shake * 0.5f), 14.f, bPad && C->BuyPick == i ? White : Mix(Hex(0x9FC3CF, 0.20f), Mix(Gold, White, Beat * 0.35f), Lit), bPad && C->BuyPick == i ? 3.f : 1.4f + 1.2f * Lit);
		if (!bCan && Part > 0.01f) { U.PushClip(FSatRect(R.X, R.Y, R.W * Part, R.H)); U.Box(R.Inset(2.f), Fade(Col, 0.22f), 12.f); U.PopClip(); }
		if (Pop > 0.02f) U.Box(R.Inset(-6.f * Pop), Fade(Gold, 0.55f * Pop), 18.f);
		U.Icon(FString(TEXT("up_")) + D.Id, R.X + 25.f, R.Y + 31.f, 32.f + 8.f * Pop, Mix(Fade(Cream, 0.62f), White, Lit));
		U.Fit(D.Name, R.X + 46.f, R.Y + 23.f, W - 52.f, ESatFont::Semi, 15.f, Mix(Hex(0xA9C4CE), Cream, Lit));
		U.Text(FString::FromInt(Level), R.X + 46.f, R.Y + 42.f, ESatFont::Extra, 22.f + 5.f * Pop, Cream);
		if (bMax) U.Text(TEXT("Full"), R.Cx(), R.B() - 16.f, ESatFont::Bold, 16.f, Hex(0x8FD694), 1);
		else
		{
			const FString T = SatFormat::Number(Price.V[Res]);
			const float Tw = U.Width(T, ESatFont::Bold, 17.f) + 21.f;
			U.Icon(Rd.Id, R.Cx() - Tw * 0.5f + 8.f, R.B() - 16.f, 17.f, Col);
			U.Text(T, R.Cx() - Tw * 0.5f + 21.f, R.B() - 16.f, ESatFont::Bold, 17.f, bCan ? White : Fade(Cream, 0.72f));
		}
		// the key sits on the corner, above the name: neither may cover the other, whatever the key is called
		const FString KeyName = bPad ? FString() : KeyText((ESatKey)((int32)ESatKey::Buy1 + i));
		if (!bPad) U.Key(KeyName, R.R() + 1.f - FMath::Max(24.5f, U.Width(KeyName, ESatFont::Bold, 14.f) + 13.3f) * 0.5f, R.Y + 1.f, 14.f, !bCan);
		else if (C->BuyPick == i) U.Icon(TEXT("arrow_up"), R.R() - 14.f, R.Y + 10.f, 16.f, White);
	}
}

// ---------------------------------------------------------------- bottom left: news and chat

void SSatRoot::HudFeed(FSatCanvas& U)
{
	float Y = U.Size.Y - 34.f;
	if (bChat)
	{
		const FSatRect R(26.f, Y - 24.f, 500.f, 44.f);
		TextField(U, SatId(TEXT("chat")), R, ChatText, TEXT("Say something"), 140, true);
		Y -= 56.f;
	}
	for (int32 i = Feed.Num() - 1; i >= 0; --i)
	{
		const FFeed& F = Feed[i];
		const float A = FMath::Clamp(F.Age * 7.f, 0.f, 1.f) * FMath::Clamp((F.Life - F.Age) * 1.6f, 0.f, 1.f);
		U.Alpha = A;
		const float Slide = (1.f - FMath::Clamp(F.Age * 6.f, 0.f, 1.f)) * -26.f;
		const float Px = 19.f;
		const float Nw = F.Name.IsEmpty() ? 0.f : U.Width(F.Name, ESatFont::Bold, Px) + 9.f;
		const float Iw = F.Icon.IsEmpty() ? 0.f : 27.f;
		const float Max = 470.f;
		if (!F.Name.IsEmpty())
		{
			const float Tw = FMath::Min(Max - Nw, U.Width(F.Text, ESatFont::Medium, Px) + 1.f);
			const float H = U.Wrap(F.Text, FSatRect(0, 0, Tw, 0), ESatFont::Medium, Px, Cream, 0, 1.22f, false);
			const FSatRect R(26.f + Slide, Y - H - 5.f, Nw + Tw + 26.f, H + 12.f);
			U.Plate(R, 11.f, 0.66f);
			U.Text(F.Name, R.X + 13.f, R.Y + 6.f + Px * 0.61f, ESatFont::Bold, Px, F.Colour);
			U.Wrap(F.Text, FSatRect(R.X + 13.f + Nw, R.Y + 6.f, Tw, H), ESatFont::Medium, Px, Cream, 0, 1.22f);
			Y -= R.H + 6.f;
		}
		else
		{
			const float Tw = FMath::Min(Max, U.Width(F.Text, ESatFont::Semi, 18.f));
			const FSatRect R(26.f + Slide, Y - 16.f, Iw + Tw + 26.f, 32.f);
			U.Plate(R, 16.f, 0.56f);
			if (Iw > 0.f) U.Icon(F.Icon, R.X + 21.f, R.Cy(), 20.f, F.Colour);
			U.Fit(F.Text, R.X + 12.f + Iw, R.Cy(), Max, ESatFont::Semi, 18.f, Mix(Cream, F.Colour, 0.25f));
			Y -= 37.f;
		}
		U.Alpha = 1.f;
		if (Y < U.Size.Y * 0.52f) break;
	}
}

// ---------------------------------------------------------------- things out there: names, pings, gold, rising numbers

void SSatRoot::HudWorld(FSatCanvas& U)
{
	const double Now = G->Now();
	FVector Eye;
	FRotator Rot;
	C->GetPlayerViewPoint(Eye, Rot);
	const double R0 = G->Radius() * SatM;
	auto Hidden = [&](const FVector& P)
	{
		// behind the planet
		const FVector D = P - Eye;
		const double L = D.Size();
		const double T = FMath::Clamp(-(Eye | (D / L)), 0.0, L);
		return T > 0.0 && T < L * 0.98 && (Eye + D / L * T).SizeSquared() < R0 * R0 * 0.94;
	};

	// friends
	for (int32 s = 0; s < SatMaxPlayers; ++s)
	{
		const ASatPlayerState* P = G->PlayerInSlot(s);
		const ASatPawn* O = P ? P->GetPawn<ASatPawn>() : nullptr;
		if (!O || O == Pn) continue;
		const FVector At = O->HeadCm() + O->Dir * 75.0;
		FVector2f S;
		float Deg = 0.f;
		const bool bIn = Edge(U, At, 70.f, S, Deg);
		const FLinearColor Col = FLinearColor::FromSRGBColor(P->Colour());
		const double D = FVector::Dist(At, Eye) / SatM;
		if (bIn && !Hidden(At))
		{
			const float Px = FMath::Clamp(26.f - (float)D * 0.16f, 16.f, 23.f);
			U.Text(P->GetPlayerName(), S.X, S.Y, ESatFont::Bold, Px, Mix(Col, White, 0.35f), 1, 2.f);
			if (O->Move.Flags & SatFlag::Flat) U.Text(TEXT("flat"), S.X, S.Y + 20.f, ESatFont::Semi, 15.f, Cream, 1, 1.5f);
		}
		else
		{
			U.Alpha = 0.8f;
			U.Disc(S, 12.f, Col, Night, 2.f);
			U.Text(P->GetPlayerName().Left(1).ToUpper(), S.X, S.Y, ESatFont::Extra, 16.f, Night, 1);
			U.Alpha = 1.f;
		}
	}

	// pings
	for (const FSatPing& K : G->Pings)
	{
		const float Age = (float)(Now - K.Time);
		FVector At = K.Dir * (G->Ground(K.Dir) + 0.6) * SatM;
		FString What;
		if (K.Body && Sky) { if (const FSatBody* B = Sky->Find(K.Body)) { At = B->View; What = Sky->NameOf(*B); } else continue; }
		FVector2f S;
		float Deg = 0.f;
		const bool bIn = Edge(U, At, 60.f, S, Deg);
		const FLinearColor Col = FLinearColor::FromSRGBColor(ASatPlayerState::SlotColour(K.Slot));
		U.Alpha = FMath::Clamp((6.f - Age) * 1.5f, 0.f, 1.f);
		const float W = FMath::Fmod(Age * 1.2f, 1.f);
		U.Arc(S, 14.f + 26.f * W, 0.f, 360.f, Fade(Col, 1.f - W), 3.f);
		U.Disc(S, 11.f, Col, Night, 2.f);
		U.Icon(TEXT("eye"), S.X, S.Y, 15.f, Night);
		if (bIn && !What.IsEmpty()) U.Text(What, S.X, S.Y + 27.f, ESatFont::Bold, 18.f, Mix(Col, White, 0.5f), 1, 2.f);
		U.Alpha = 1.f;
	}

	// golden and cosmic catches, wherever they are; out of view only the closest three get an arrow
	if (Sky && Panel == ESatPanel::None)
	{
		struct FFar { double Turn; int32 Id; FVector2f At; float Deg; FLinearColor Col; };
		TArray<FFar, TInlineAllocator<48>> Off;
		for (const FSatBody& B : Sky->Bodies.Items)
		{
			if (!B.Variant || B.State != ESatBodyState::Free || B.Is(SatBody::Meteor | SatBody::Debris) || B.Shown < 0.5f || (Pn && B.Id == Pn->LockId)) continue;
			FVector2f S;
			float Deg = 0.f;
			const bool bIn = Edge(U, B.View, 58.f, S, Deg);
			const FLinearColor Col = Sky->ColourOf(B);
			if (bIn && Hidden(B.View)) continue;
			if (bIn) { FVector2f Rim; const float Px = ScreenOf(U, B.View + Rot.RotateVector(FVector(0, 1, 0)) * B.Radius * SatM, Rim) ? (Rim - S).Size() : 20.f; U.Icon(TEXT("fx_golden"), S.X, S.Y - Px - 20.f + 3.f * FMath::Sin(Clock * 4.f), 24.f, Col); }
			else Off.Add({ SatMath::Angle(Rot.Vector(), (B.View - Eye).GetSafeNormal()) - (B.Variant == (uint8)ESatVariant::Cosmic ? 1.0 : 0.0), B.Id, S, Deg, Col });
		}
		Off.Sort([](const FFar& A, const FFar& B) { return A.Turn < B.Turn; });
		for (int32 i = 0; i < Off.Num(); ++i)
		{
			const FFar& F = Off[i];
			const float A = U.Warm(SatId(TEXT("gold"), F.Id & 255), i < 3, 7.f);
			if (A < 0.03f) continue;
			U.Alpha = A * (0.6f + 0.25f * FMath::Sin(Clock * 5.f));
			U.Icon(TEXT("arrow_up"), F.At.X, F.At.Y, 34.f, F.Col, F.Deg);
			const FVector2f In = (FVector2f(U.Size.X * 0.5f, U.Size.Y * 0.5f) - F.At).GetSafeNormal();
			U.Icon(TEXT("fx_golden"), F.At.X + In.X * 30.f, F.At.Y + In.Y * 30.f, 22.f, F.Col);
			U.Alpha = 1.f;
		}
	}

	// what has been hit but still holds, and giants from the moment they turn up
	if (Sky && Pn && Me && Panel == ESatPanel::None)
	{
		int32 Shown = 0;
		for (const FSatBody& B : Sky->Bodies.Items)
		{
			if (B.State != ESatBodyState::Free || B.Hp <= 0.f || B.Is(SatBody::Anchor | SatBody::Meteor) || B.Shown < 0.5f || Shown >= 14) continue;
			const bool bGiant = B.Is(SatBody::Giant);
			if (B.Hp > 0.995f && !bGiant) continue;
			if (((B.View - Eye).GetSafeNormal() | Rot.Vector()) < 0.35 || Hidden(B.View)) continue;
			FVector2f S, Rim;
			if (!ScreenOf(U, B.View, S) || !ScreenOf(U, B.View + Rot.RotateVector(FVector(0, 0, 1)) * B.Radius * SatM, Rim)) continue;
			if (S.X < 0.f || S.Y < 0.f || S.X > U.Size.X || S.Y > U.Size.Y) continue;
			++Shown;
			const float Rad = FMath::Clamp((Rim - S).Size(), 12.f, 240.f), W = bGiant ? 150.f : FMath::Clamp(Rad * 1.7f, 40.f, 90.f);
			const float By = FMath::Max(S.Y - Rad - 18.f, 100.f);
			const float V = (float)U.Roll(SatId(TEXT("hp"), B.Id & 1023), B.Hp, 16.f);
			if (bGiant)
			{
				U.Text(Sky->NameOf(B), S.X, By - 20.f, ESatFont::SlabBold, 23.f, Coral, 1, 2.f);
				U.Bar(FSatRect(S.X - W * 0.5f, By - 5.f, W, 10.f), V, Coral, Hex(0x000000, 0.6f));
			}
			else U.Bar(FSatRect(S.X - W * 0.5f, By - 3.f, W, 6.f), V, HitsColour(FMath::CeilToInt32(B.Hp / FMath::Max(1e-6, Sky->DamageOf(B, Me->Slot, 1.f, 1)))), Hex(0x000000, 0.55f));
		}
	}

	// the Whopper itself
	if (Sky && Panel == ESatPanel::None && (Sky->Whopper.Phase == ESatWhop::Coming || Sky->Whopper.Phase == ESatWhop::Fight || Sky->Whopper.Phase == ESatWhop::Heave))
	{
		const FVector At = Sky->WhopperAt(Now) * SatM;
		const double Miss = FMath::RadiansToDegrees(SatMath::Angle(Rot.Vector(), (At - Eye).GetSafeNormal()));
		const float A = U.Warm(SatId(TEXT("whopat")), Miss > 34.0, 9.f);
		FVector2f S;
		float Deg = 0.f;
		if (A > 0.02f && !Edge(U, At, 0.f, S, Deg))
		{
			U.Alpha = A;
			const FVector2f In = (FVector2f(U.Size.X * 0.5f, U.Size.Y * 0.5f) - S).GetSafeNormal();
			const float Beat = 1.f + 0.08f * FMath::Sin(Clock * 6.f);
			U.Icon(TEXT("arrow_up"), S.X, S.Y, 46.f * Beat, Coral, Deg);
			const FVector2f O = S + In * 56.f;
			U.Disc(O, 31.f, Hex(0x1B1A2B, 0.92f), Coral, 2.6f);
			U.Picture(FString(TEXT("whopper_")) + FSatData::Sector(G->Run.Sector).WhopperId, FSatRect::Mid(O.X, O.Y, 52.f, 52.f));
			U.Alpha = 1.f;
		}
	}

	// mooring posts of the Whopper
	if (Sky && Sky->Whopper.Phase == ESatWhop::Fight)
		for (const FSatBody& B : Sky->Bodies.Items)
		{
			if (!B.Is(SatBody::Anchor) || B.Hp <= 0.f) continue;
			FVector2f S;
			float Deg = 0.f;
			const bool bIn = Edge(U, B.View, 58.f, S, Deg);
			if (bIn) { U.Icon(TEXT("fx_softspot"), S.X, S.Y, 34.f, Fade(Gold, 0.9f), Clock * 40.f); U.Arc(S, 24.f, 0.f, 360.f * B.Hp, Coral, 5.f); }
		}

	// numbers that rise from landings and pickups
	if (G->Fx)
		for (const FSatPop& P : G->Fx->Pops())
		{
			FVector2f S;
			if (!ScreenOf(U, P.At, S) || Hidden(P.At)) continue;
			const float K = P.Age / FMath::Max(P.Life, 0.1f);
			const float In = FMath::Clamp(P.Age * 9.f, 0.f, 1.f);
			U.Alpha = FMath::Clamp((1.f - K) * 3.f, 0.f, 1.f);
			const float Px = 25.f * P.Size * (0.6f + 0.4f * In + 0.25f * FMath::Sin(In * UE_PI));
			const float Tw = U.Width(P.Text, ESatFont::Extra, Px);
			const float Iw = P.Icon >= 0 ? Px * 1.15f : 0.f;
			const float X = S.X - (Tw + Iw) * 0.5f, Y = S.Y - 46.f * K - P.Row * 27.f * P.Size;
			if (P.Icon >= 0) U.Icon(P.Icon >= SatNumRes ? FString(TEXT("mass")) : FString(FSatData::Res((ESatRes)P.Icon).Id), X + Iw * 0.4f, Y, Px, P.Colour);
			U.Text(P.Text, X + Iw, Y, ESatFont::Extra, Px, P.Colour, 0, 2.f);
			U.Alpha = 1.f;
		}
}

// ---------------------------------------------------------------- the middle: aiming

void SSatRoot::HudAim(FSatCanvas& U)
{
	if (!Pn || !Me) return;
	const FVector2f O(U.Size.X * 0.5f, U.Size.Y * 0.5f);
	const FSatStats& S = Me->Stats();

	// building
	if (Pn->Tool != ESatTool::Rod)
	{
		const bool bOk = Pn->bPlaceOk;
		const FLinearColor Col = bOk ? Hex(0x8FD694) : Bad;
		U.Arc(O, 11.f, 0.f, 360.f, Fade(Col, 0.9f), 2.5f);
		const FSatMachineDef& D = FSatData::Machine(Pn->PlaceKind);
		const float W = 470.f, H = 104.f;
		const FSatRect R = FSatRect::Mid(O.X, U.Size.Y * 0.72f, W, H);
		U.Plate(R, 16.f, 0.8f);
		U.Picture(FString(TEXT("machine_")) + D.Id, FSatRect(R.X + 10.f, R.Y + 8.f, 88.f, 88.f));
		U.Text(Pn->Tool == ESatTool::Carry ? FString::Printf(TEXT("Moving the %s"), D.Name) : FString::Printf(TEXT("Place a %s"), D.Name), R.X + 108.f, R.Y + 25.f, ESatFont::SlabBold, 23.f, Cream);
		FString Say = bOk ? FString(D.Neighbours) : Pn->PlaceWhy;
		if (bOk && Pn->PlaceBonus > 1.01f) Say = FString::Printf(TEXT("Good neighbours here: output %s"), *SatFormat::Mult(Pn->PlaceBonus));
		if (bOk && Pn->PlaceBonus < 0.99f) Say = FString::Printf(TEXT("Bad neighbours here: output %s"), *SatFormat::Mult(Pn->PlaceBonus));
		U.Fit(Say, R.X + 108.f, R.Y + 51.f, W - 122.f, ESatFont::Medium, 18.f, !bOk ? Hex(0xFF8A73) : Pn->PlaceBonus > 1.01f ? Hex(0x8FD694) : Pn->PlaceBonus < 0.99f ? Warn : Hex(0xBFD0D6));
		float X = R.X + 108.f;
		auto Hint = [&](const FString& K, const TCHAR* T) { const float Kw = FMath::Max(26.f, U.Width(K, ESatFont::Bold, 14.f) + 14.f); U.Key(K, X + Kw * 0.5f, R.Y + 80.f, 14.f); X += Kw + 7.f; X += U.Text(T, X, R.Y + 80.f, ESatFont::Semi, 16.f, Sand) + 16.f; };
		Hint(KeyText(ESatKey::Reel), TEXT("Put it here"));
		Hint(C->UsingPad() ? TEXT("RB") : TEXT("Wheel"), TEXT("Turn"));
		Hint(KeyText(ESatKey::Cut), TEXT("Cancel"));
		return;
	}
	const bool bSwing = Pn->Fish == ASatPawn::EFish::Swing;
	const FSatBody* B = !bSwing && Pn->LockId && Sky ? Sky->Find(Pn->LockId) : nullptr;
	const float K = U.Warm(SatId(TEXT("lock")), B != nullptr, 18.f);
	// how often it would have to be hit with nothing on the hook
	const double Hurt = B ? Sky->DamageOf(*B, Me->Slot, 1.f, 1) : 1.0;
	const int32 Hits = B ? (int32)FMath::Min(9999.0, FMath::CeilToDouble(B->Hp / FMath::Max(Hurt, 1e-6) - 1e-3)) : 0;
	const FLinearColor Dot = B ? (Pn->bLockFar ? Hex(0x9FB4C0) : B->Is(SatBody::Anchor) ? Gold : HitsColour(Hits)) : Cream;
	U.Disc(O, 3.6f, Hex(0x000000, 0.45f));
	U.Disc(O, 2.6f, Dot);
	if (!bSwing) U.Arc(O, 13.f - 3.f * K, 0.f, 360.f, Fade(Dot, 0.35f + 0.4f * K), 2.f);
	if (Pn->Fish == ASatPawn::EFish::Flying) U.Arc(O, 20.f, Clock * 540.f, Clock * 540.f + 110.f, Fade(Cream, 0.8f), 3.f);
	if (const float Up = U.Warm(SatId(TEXT("moonahead")), Pn->MoonAhead > 0 && !B, 14.f); Up > 0.03f)
	{
		U.Alpha = Up;
		U.Icon(TEXT("fx_zip"), O.X, O.Y - 38.f, 34.f, Gold);
		U.Text(TEXT("Up onto this moon"), O.X, O.Y + 38.f, ESatFont::Bold, 17.f, Cream, 1, 1.6f);
		U.Alpha = 1.f;
	}

	if (B)
	{
		FVector2f P, Rim;
		FVector Eye;
		FRotator Rot;
		C->GetPlayerViewPoint(Eye, Rot);
		if (ScreenOf(U, B->View, P) && ScreenOf(U, B->View + Rot.RotateVector(FVector(0, 1, 0)) * B->Radius * SatM, Rim))
		{
			const float Rad = FMath::Clamp((Rim - P).Size() + 10.f, 20.f, U.Size.Y * 0.36f);
			const float L = FMath::Clamp(Rad * 0.42f, 10.f, 38.f), Q = Rad * (1.12f - 0.12f * K);
			for (int32 i = 0; i < 4; ++i)
			{
				const float Sx = i & 1 ? 1.f : -1.f, Sy = i & 2 ? 1.f : -1.f;
				const FVector2f A = P + FVector2f(Sx * Q, Sy * Q);
				U.Path({ A - FVector2f(Sx * L, 0.f), A, A - FVector2f(0.f, Sy * L) }, Fade(Dot, 0.95f), 3.2f);
			}
			const bool bGiant = B->Is(SatBody::Giant);
			const float Ty = FMath::Max(P.Y - Q - (bGiant ? 66.f : 40.f), 130.f);
			if (!bGiant) U.Text(Sky->NameOf(*B), P.X, Ty, ESatFont::SlabBold, 24.f, B->Variant ? Sky->ColourOf(*B) : Cream, 1, 2.f);
			FString Info;
			FLinearColor Ic = Dot;
			const ESatKind Kind = Sky->KindOf(*B);
			if (Pn->bLockFar) { Info = FString::Printf(TEXT("Out of reach: %s away, your line is %s"), *Dist((FVector::Dist(Pn->HeadCm(), B->View) - B->Radius * SatM) / SatM), *Dist(Pn->LineReach())); Ic = Hex(0xC9D6DC); }
			else if (B->Is(SatBody::Meteor)) Info = TEXT("Quick!");
			else if (B->Is(SatBody::Anchor)) { Info = Hits > 60 ? TEXT("Tough. A full line and a better Rod would help") : TEXT("Swing into it, again and again. Speed counts"); Ic = Gold; }
			else if (Hits > 20) Info = FString::Printf(TEXT("Too tough: %s hits. More Rod"), *SatFormat::Number(Hits));
			else if (Hits > 1) Info = FString::Printf(TEXT("%d hits, fewer with a full line"), Hits);
			else if (Kind == ESatKind::Bomb) Info = TEXT("Goes off. Stand clear, or do not");
			else if (Kind == ESatKind::Splinters) Info = TEXT("Bursts into splinters, takes no room");
			else if (Kind == ESatKind::Shatters) Info = TEXT("Shatters: the whole haul is worth more");
			if (!Info.IsEmpty()) U.Text(Info, P.X, Ty + 24.f, ESatFont::Bold, 17.f, Ic, 1, 1.6f);
		}
	}

	// something to use nearby
	if (const ASatMachines* Yard = G->Machines)
	{
		FString Prompt;
		const bool bBusy = bSwing || (Sky && (Sky->Whopper.Phase == ESatWhop::Heave || Sky->Whopper.Phase == ESatWhop::Falling));
		if (bBusy || Pn->On) {}
		else if (Yard->NearSheep(Pn->Dir, 2.6) >= 0) Prompt = TEXT("Pat the sheep");
		else if (const int32 Id = Yard->Near(Pn->Dir, 2.0))
			if (const FSatPlaced* M = G->Run.Placed.FindByPredicate([Id](const FSatPlaced& X) { return X.Id == Id; }); M && !M->HeldBy)
				Prompt = M->Machine() == ESatMachine::Lighthouse ? FString(TEXT("Open the workshop")) : FString::Printf(TEXT("Move the %s"), FSatData::Machine(M->Machine()).Name);
		const float A = U.Warm(SatId(TEXT("use")), !Prompt.IsEmpty(), 12.f);
		static FString Shown;
		if (!Prompt.IsEmpty()) Shown = Prompt;
		if (A > 0.03f && !B)
		{
			U.Alpha = A;
			const float Kw = FMath::Max(30.f, U.Width(KeyText(ESatKey::Use), ESatFont::Bold, 17.f) + 16.f), Tw = U.Width(Shown, ESatFont::Semi, 20.f);
			const FSatRect R = FSatRect::Mid(O.X, U.Size.Y * 0.64f, Kw + Tw + 40.f, 42.f);
			U.Plate(R, 21.f, 0.72f);
			U.Key(KeyText(ESatKey::Use), R.X + 14.f + Kw * 0.5f, R.Cy() - 1.f, 17.f);
			U.Text(Shown, R.X + 24.f + Kw, R.Cy(), ESatFont::Semi, 20.f, Cream);
			U.Alpha = 1.f;
		}
	}
	// jet fuel
	if (S.Has(ESatFlag::JetBoots) && Pn->JetFuel < 0.995f)
	{
		const FSatRect R = FSatRect::Mid(O.X, O.Y + 128.f, 110.f, 7.f);
		U.Bar(R, Pn->JetFuel, Mix(Coral, Hex(0x5FD0E8), Pn->JetFuel), Hex(0x000000, 0.45f));
		U.Icon(TEXT("fx_jet"), R.X - 15.f, R.Cy(), 18.f, Cream);
	}
}

// ---------------------------------------------------------------- the middle: what hangs on the line

void SSatRoot::HudLine(FSatCanvas& U)
{
	if (!Pn || !Me || !Sky) return;
	const FVector2f O(U.Size.X * 0.5f, U.Size.Y * 0.5f);
	const double Now = G->Now();
	const bool bOn = Pn->Fish == ASatPawn::EFish::Swing;
	const float Snap = FMath::Clamp(1.f - (float)(Now - Pn->LastSnap) * 1.6f, 0.f, 1.f);
	const float Danger = FMath::Max(bOn ? Pn->Strain * Pn->Strain : 0.f, Snap);
	if (Danger > 0.02f || G->Frenzy())
	{
		// the edges of the screen go red before the line tears, and golden in a frenzy
		const FLinearColor Tone = Danger > 0.02f ? Hex(0xE23D3D, 0.6f * Danger) : Hex(0xF0B429, 0.15f + 0.05f * FMath::Sin(Clock * 6.f)), Off = Fade(Tone, 0.f);
		const float W = 190.f;
		U.Gradient(FSatRect(0, 0, U.Size.X, W), Tone, Off, true);
		U.Gradient(FSatRect(0, U.Size.Y - W, U.Size.X, W), Off, Tone, true);
		U.Gradient(FSatRect(0, 0, W, U.Size.Y), Tone, Off, false);
		U.Gradient(FSatRect(U.Size.X - W, 0, W, U.Size.Y), Off, Tone, false);
	}
	const float In = U.Warm(SatId(TEXT("ring")), bOn, 16.f);
	if (!bOn || In < 0.05f) return;

	const int32 Slot = Me->Slot, Holds = FMath::Max(1, Sky->LineOf(Slot)), N = Pn->Things, Mad = SatSwing::NeedMad(Holds), Over = SatSwing::NeedOver(Holds);
	const ESatGrade Gr = SatSwing::Grade(N, Holds);
	TArray<FSatBody*, TInlineAllocator<64>> Mine;
	Sky->Held(Slot, Mine);
	const float Got = U.Pulse(SatId(TEXT("ringp")), N + Pn->BankThings);
	const float Jolt = Pn->Strain * Pn->Strain * 9.f;
	const FVector2f Q = O + FVector2f(FMath::Sin(Clock * 71.f), FMath::Cos(Clock * 83.f)) * Jolt;
	const float Rad = (70.f + 5.f * Got) * (0.7f + 0.3f * In), Thick = 9.f;

	// one piece of the ring for everything the line holds: when it closes, the line is full
	const float Step = 360.f / Holds, Space = FMath::Clamp(Step * 0.16f, 0.9f, 6.f);
	U.Arc(Q, Rad, 0.f, 360.f, Hex(0x0A1620, 0.42f), Thick + 7.f);
	U.NextLayer();
	U.bFlat = true;
	for (int32 i = 0; i < Holds; ++i)
	{
		FLinearColor Col = Hex(0xCFE3EA, 0.20f);
		if (i < N) { Col = Mine.IsValidIndex(i) ? Sky->ColourOf(*Mine[i]) : Cream; if (i == N - 1) Col = Mix(Col, White, Got); }
		if (Gr >= ESatGrade::Full) Col = Mix(Col, GradeColour(Gr), 0.55f + 0.25f * FMath::Sin(Clock * 9.f - i * 0.5f));
		U.Arc(Q, Rad, i * Step + Space * 0.5f, (i + 1) * Step - Space * 0.5f, Col, Thick);
	}
	// a second one for greed
	if (N >= Holds)
	{
		const int32 More = FMath::Max(1, Mad - Holds);
		const float S2 = 360.f / More, G2 = FMath::Clamp(S2 * 0.1f, 1.f, 6.f);
		for (int32 i = 0; i < More; ++i)
		{
			const bool bHas = Holds + i < N;
			const FLinearColor Col = bHas ? GradeColour(Gr) : Fade(GradeColour(Holds + i + 1 >= Mad ? ESatGrade::Mad : ESatGrade::Over), Holds + i + 1 >= Over ? 0.42f : 0.2f);
			U.Arc(Q, Rad + 14.f, i * S2 + G2 * 0.5f, (i + 1) * S2 - G2 * 0.5f, Col, bHas ? 7.f : 4.f);
		}
	}
	U.bFlat = false;
	// how much of the line has already given way
	if (Pn->Strain > 0.01f)
	{
		U.Arc(Q, Rad + 29.f, 0.f, 360.f, Hex(0x0A1620, 0.5f), 9.f);
		U.Arc(Q, Rad + 29.f, 0.f, 360.f * FMath::Min(Pn->Strain, 0.999f), Mix(Warn, Bad, Pn->Strain), 6.f + 4.f * Pn->Strain);
	}

	// what all of it is worth, together
	const double Mul = SatSwing::Chain(N, Me->Stats()[ESatStat::PerThing], Pn->BankExtra) * SatSwing::GradeMul(Gr) * (G->Frenzy() ? 2.0 : 1.0) * (1.0 + 0.02 * G->Streak);
	const float X = Q.X + Rad + 44.f;
	if (N + Pn->BankThings > 0)
	{
		const double Shown = U.Roll(SatId(TEXT("ringm")), Mul, 14.f);
		U.Text(FString::Printf(TEXT("x%.1f"), Shown), X, Q.Y - 8.f, ESatFont::Extra, 38.f + 10.f * Got, Mix(GradeColour(Gr), White, Got * 0.6f), 0, 2.4f);
		U.Text(FString::Printf(TEXT("%d of %d"), N, Holds), X + 2.f, Q.Y + 24.f, ESatFont::Bold, 19.f, Cream, 0, 1.8f);
		if (Pn->BankThings > 0) U.Text(FString::Printf(TEXT("+%d burst"), Pn->BankThings), X + 2.f, Q.Y + 46.f, ESatFont::Bold, 16.f, Hex(0xBFE6F2), 0, 1.6f);
	}
	const float Pulse = 1.f + 0.05f * FMath::Sin(Clock * 14.f);
	if (Pn->Strain > 0.55f) U.Text(TEXT("It is tearing!"), Q.X, Q.Y + Rad + 56.f, ESatFont::Head, 28.f * Pulse, Hex(0xFF7A5C), 1, 2.f);
	else if (Gr >= ESatGrade::Full)
	{
		const int32 Next = Gr == ESatGrade::Full ? Over - N : Gr == ESatGrade::Over ? Mad - N : 0;
		U.Text(FString::Printf(TEXT("%s x%.2g"), SatSwing::GradeName(Gr), SatSwing::GradeMul(Gr)), Q.X, Q.Y + Rad + 54.f, ESatFont::Head, 24.f * Pulse, GradeColour(Gr), 1, 2.f);
		if (Next > 0) U.Text(FString::Printf(TEXT("%d more: %s"), Next, Gr == ESatGrade::Full ? TEXT("overloaded") : TEXT("ridiculous")), Q.X, Q.Y + Rad + 79.f, ESatFont::Bold, 16.f, Cream, 1, 1.6f);
	}
}

// ---------------------------------------------------------------- what just landed

void SSatRoot::HudCard(FSatCanvas& U)
{
	const float Bottom = U.Size.Y - 118.f;
	const ESatGrade Gr = (ESatGrade)FMath::Min<uint8>(Card.Grade, 4);
	const float Life = Card.Flags & FSatCatch::First || Gr >= ESatGrade::Over ? 4.2f : 3.0f;
	if (CardAge < Life && G->Run.Hauls > 0)
	{
		const float In = FMath::Clamp(CardAge * 5.f, 0.f, 1.f), Out = FMath::Clamp((Life - CardAge) * 4.f, 0.f, 1.f);
		const float K = FMath::InterpEaseOut(0.f, 1.f, In, 3.f);
		U.Alpha = K * Out;
		const float W = 540.f, H = 108.f;
		const FSatRect R(U.Size.X * 0.5f - W * 0.5f, Bottom - H + (1.f - K) * 60.f, W, H);
		const FSatSpeciesDef& D = FSatData::Species(Card.Species);
		const FLinearColor Qc = GradeColour(Gr);
		U.Shadow(R, 18.f, 16.f, 0.4f);
		U.Box(R, Hex(0x102230, 0.94f), 18.f, Card.Variant == 1 ? Gold : Card.Variant == 2 ? Violet : Qc, 2.4f);
		U.Disc(FVector2f(R.X + 56.f, R.Cy()), 45.f, Hex(0x21404F));
		U.Picture(FString(TEXT("sky_")) + D.Id, FSatRect::Mid(R.X + 56.f, R.Cy(), 88.f * (0.85f + 0.15f * K), 88.f * (0.85f + 0.15f * K)));
		if (Card.Flags & FSatCatch::First) { U.Box(FSatRect::Mid(R.X + 56.f, R.B() - 12.f, 52.f, 20.f), Coral, 10.f, Night, 2.f); U.Text(TEXT("New"), R.X + 56.f, R.B() - 12.5f, ESatFont::Extra, 15.f, White, 1); }

		// the multiplier: the reason to be greedy
		const float Punch = FMath::Max(0.f, 1.f - CardAge * 4.f);
		const FString Mt = FString::Printf(TEXT("x%.*f"), Card.Mul >= 100.f ? 0 : 1, FMath::Lerp(1.f, Card.Mul, FMath::Clamp(CardAge * 3.f, 0.f, 1.f)));
		const float Mw = U.Text(Mt, R.R() - 20.f, R.Y + 33.f, ESatFont::Extra, 42.f + 16.f * Punch, Mix(Qc, White, Punch), 2, 2.f);

		const float X = R.X + 114.f;
		FString Word = Card.Flags & FSatCatch::Moon ? FString(TEXT("Moon down")) : FString(SatSwing::GradeName(Gr));
		if (Card.Whip > 0.45f) Word += TEXT(", whipped");
		if (Card.Flags & FSatCatch::Bowl) Word += TEXT(", in the bowl");
		if (Card.Flags & FSatCatch::Together) Word += TEXT(", together");
		U.Fit(Word, X, R.Y + 24.f, R.R() - X - Mw - 40.f, ESatFont::Head, 23.f, Qc);
		// what it was made of
		float Kx = X;
		for (int32 i = 0; i < SatNumClasses; ++i)
		{
			if (!Card.Kinds[i]) continue;
			const FSatClassDef& Cl = FSatData::Class((ESatClass)i);
			U.Icon(Cl.Id, Kx + 10.f, R.Y + 53.f, 21.f, FLinearColor::FromSRGBColor(Cl.Colour));
			Kx += 24.f + U.Text(FString::FromInt(Card.Kinds[i]), Kx + 24.f, R.Y + 53.f, ESatFont::Bold, 19.f, Cream) + 14.f;
		}
		// what it was worth, counted up
		const float Count = 1.f - FMath::Pow(1.f - FMath::Clamp(CardAge * 1.5f, 0.f, 1.f), 3.f);
		U.Icon(TEXT("mass"), X + 10.f, R.Y + 83.f, 20.f, Sand);
		float Rx = X + 25.f + U.Text(TEXT("+") + SatFormat::Mass(Card.Gain * Count), X + 25.f, R.Y + 83.f, ESatFont::Bold, 21.f, Cream) + 16.f;
		TArray<TPair<double, int32>, TInlineAllocator<5>> Best;
		for (int32 i = 0; i < SatNumRes; ++i) if (Card.Loot.V[i] > 0.0) Best.Emplace(Card.Loot.V[i], i);
		Best.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
		for (int32 i = 0; i < FMath::Min(Best.Num(), 4); ++i)
		{
			const FString T = SatFormat::Number(Best[i].Key * Count);
			const float Need = 25.f + U.Width(T, ESatFont::Bold, 21.f);
			if (Rx + Need > R.R() - 14.f) break;
			U.Icon(FSatData::Res((ESatRes)Best[i].Value).Id, Rx + 10.f, R.Y + 83.f, 20.f, FLinearColor::FromSRGBColor(FSatData::Res((ESatRes)Best[i].Value).Colour));
			U.Text(T, Rx + 23.f, R.Y + 83.f, ESatFont::Bold, 21.f, Cream);
			Rx += Need + 12.f;
		}
		U.Alpha = 1.f;
	}

	// short remarks just for this player
	float Y = Bottom - 108.f - 32.f - 98.f * HintNow;
	for (int32 i = Notes.Num() - 1; i >= 0; --i)
	{
		const FNote& N = Notes[i];
		U.Alpha = FMath::Clamp(N.Age * 8.f, 0.f, 1.f) * FMath::Clamp((3.2f - N.Age) * 2.5f, 0.f, 1.f);
		const float Tw = U.Width(N.Text, ESatFont::Bold, 20.f);
		const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, Y, Tw + 64.f, 40.f);
		U.Plate(R, 20.f, 0.82f);
		U.Icon(N.Icon, R.X + 24.f, R.Cy(), 22.f, N.Colour);
		U.Text(N.Text, R.X + 44.f, R.Cy(), ESatFont::Bold, 20.f, Cream);
		U.Alpha = 1.f;
		Y -= 48.f;
	}
}

// ---------------------------------------------------------------- big news

void SSatRoot::HudBanner(FSatCanvas& U)
{
	if (!Banners.Num()) return;
	const FBanner& B = Banners[0];
	if (B.Age <= 0.f) return;
	const float In = FMath::Clamp(B.Age * 4.f, 0.f, 1.f), Out = FMath::Clamp((B.Life - B.Age) * 4.f, 0.f, 1.f);
	const float K = In < 1.f ? 1.f - FMath::Pow(1.f - In, 3.f) * FMath::Cos(In * 5.f) : 1.f;
	const bool bPic = !B.Thumb.IsEmpty();
	const float Hw = U.Width(B.Head, ESatFont::Head, 28.f);
	const float Sw = FMath::Min(620.f, U.Width(B.Sub, ESatFont::Slab, 19.f) + 1.f);
	const float Ic = bPic ? 104.f : 78.f;
	const float W = FMath::Max(400.f, FMath::Max(Hw, Sw) + Ic + 40.f);
	const float Sh = B.Sub.IsEmpty() ? 0.f : U.Wrap(B.Sub, FSatRect(0, 0, W - Ic - 32.f, 0), ESatFont::Slab, 19.f, Cream, 0, 1.2f, false);
	const float H = FMath::Max(bPic ? 104.f : 78.f, 50.f + Sh + 14.f);
	U.Alpha = FMath::Min(In * 2.f, Out);
	const bool bWhop = Sky && Sky->Whopper.Phase != ESatWhop::None && Panel == ESatPanel::None;
	const FSatRect R(U.Size.X * 0.5f - W * 0.5f, (bWhop ? 156.f : (float)U.Roll(SatId(TEXT("bannery")), Panel == ESatPanel::None ? TopEnd + 10.f : 84.f, 14.f)) - (1.f - K) * 90.f - (1.f - Out) * 30.f, W, H);
	U.Shadow(R, 18.f, 20.f, 0.45f);
	U.Box(R, Hex(0x102230, 0.96f), 18.f, B.Colour, 2.8f);
	if (bPic)
	{
		U.Disc(FVector2f(R.X + 54.f, R.Cy()), 43.f, Hex(0x21404F));
		U.Picture(B.Thumb, FSatRect::Mid(R.X + 54.f, R.Cy(), 86.f, 86.f));
	}
	else { U.Disc(FVector2f(R.X + 42.f, R.Cy()), 27.f, B.Colour); U.Icon(B.Icon, R.X + 42.f, R.Cy(), 33.f, Night); }
	const float X = R.X + Ic;
	const float Top = R.Cy() - (28.f + Sh) * 0.5f - 2.f;
	U.Text(B.Head, X, Top + 14.f, ESatFont::Head, 28.f, Mix(B.Colour, White, 0.25f));
	if (Sh > 0.f) U.Wrap(B.Sub, FSatRect(X, Top + 34.f, W - Ic - 24.f, Sh), ESatFont::Slab, 19.f, Cream, 0, 1.2f);
	U.Alpha = 1.f;
}

// ---------------------------------------------------------------- the big one

void SSatRoot::HudWhopper(FSatCanvas& U)
{
	if (!Sky || Sky->Whopper.Phase == ESatWhop::None) return;
	const FSatWhopper& W = Sky->Whopper;
	const FSatSectorDef& D = FSatData::Sector(G->Run.Sector);
	const double Now = G->Now();
	const FSatRect R(U.Size.X * 0.5f - 330.f, 20.f, 660.f, 118.f);
	U.Shadow(R, 20.f, 18.f, 0.4f);
	U.Box(R, Hex(0x1B1A2B, 0.92f), 20.f, Coral, 2.6f);
	U.Picture(FString(TEXT("whopper_")) + D.WhopperId, FSatRect(R.X + 12.f, R.Y + 10.f, 98.f, 98.f));
	U.Text(D.WhopperName, R.X + 122.f, R.Y + 30.f, ESatFont::Head, 30.f, Cream);
	const float X = R.X + 122.f, Bw = R.W - 144.f;
	switch (W.Phase)
	{
	case ESatWhop::Coming: U.Text(TEXT("It is coming. Get ready"), X, R.Y + 64.f, ESatFont::Slab, 21.f, Sand); break;
	case ESatWhop::Fight:
	{
		const double Left = FMath::Max(0.0, W.Ends - Now);
		U.Text(SatFormat::Time(Left), R.R() - 22.f, R.Y + 30.f, ESatFont::Head, 26.f, Left < 20.0 ? Mix(Bad, White, 0.3f + 0.3f * FMath::Sin(Clock * 9.f)) : Sand, 2);
		U.Text(FString::Printf(TEXT("Mooring posts left: %d of %d"), W.Left, W.Anchors), X, R.Y + 62.f, ESatFont::Bold, 20.f, Cream);
		for (int32 i = 0; i < W.Anchors; ++i) U.Icon(TEXT("fx_softspot"), R.R() - 32.f - i * 27.f, R.Y + 62.f, 22.f, i < W.Left ? Gold : Hex(0x4A5B6B));
		U.Bar(FSatRect(X, R.Y + 86.f, Bw, 12.f), W.Near, Coral, Hex(0x000000, 0.5f));
		break;
	}
	case ESatWhop::Heave:
	{
		U.Text(TEXT("All together now! Pull on the beat"), X, R.Y + 62.f, ESatFont::Bold, 20.f, Gold);
		U.Bar(FSatRect(X, R.Y + 84.f, Bw, 16.f), W.Heave, Gold, Hex(0x000000, 0.5f));
		// a ring that closes on the beat
		const FVector2f O(U.Size.X * 0.5f, U.Size.Y * 0.62f);
		const double Beat = 1.1;
		const float P = (float)(FMath::Fmod(Now - W.T0 + Beat * 100.0, Beat) / Beat);
		const float OnBeat = FMath::Min(P, 1.f - P) * (float)Beat < 0.18f ? 1.f : 0.f;
		U.Disc(O, 46.f, Hex(0x0E1C29, 0.75f), OnBeat > 0.f ? Gold : Hex(0x9FC3CF, 0.4f), 4.f);
		U.Arc(O, 46.f + 92.f * (1.f - P), 0.f, 360.f, Fade(Gold, 0.25f + 0.75f * P), 5.f);
		const float Hit = C->HeaveShown;
		U.Text(KeyText(ESatKey::Reel), O.X, O.Y, ESatFont::Extra, 28.f + 10.f * Hit, OnBeat > 0.f ? Gold : Cream, 1);
		if (Hit > 0.f) { U.Alpha = Hit; U.Text(C->bHeaveGood ? TEXT("Heave!") : TEXT("Off the beat"), O.X, O.Y - 92.f - 20.f * (1.f - Hit), ESatFont::Head, C->bHeaveGood ? 42.f : 26.f, C->bHeaveGood ? Gold : Hex(0xC9D6DC), 1, 2.f); U.Alpha = 1.f; }
		break;
	}
	case ESatWhop::Falling: U.Text(TEXT("Here it comes!"), X, R.Y + 66.f, ESatFont::Head, 24.f, Gold); break;
	case ESatWhop::Leaving: U.Text(TEXT("It got bored"), X, R.Y + 66.f, ESatFont::Slab, 21.f, Hex(0x9FB4C0)); break;
	default: break;
	}
}

// ---------------------------------------------------------------- the first minutes

void SSatRoot::HudHints(FSatCanvas& U)
{
	HintNow = 0.f;
	if (!USatSettings::Get()->bHints || !Pn || !Sky || Pn->Tool != ESatTool::Rod) return;
	FString Key, Text, Icon;
	const FSatMeta& M = G->Meta;
	const FSatRun& R = G->Run;
	const bool bPad = C && C->UsingPad();
	const FString Hold = KeyText(ESatKey::Reel);
	// the first Whopper of a player's life is explained, the others are not
	const bool bFight = Sky->Whopper.Phase == ESatWhop::Fight;
	const bool bOver = Pn->Gathering();
	if (Sky->Whopper.Phase != ESatWhop::None && (!bFight || M.WhopperCount(0) > 0) && !bOver) return;
	auto Buy = [&](ESatUpgrade K) { return FSatRules::UpgradeUnlocked(R, K) && FSatRules::UpgradeAffordable(R, K, 1) > 0; };
	auto BuyKeyOf = [&](ESatUpgrade K) { return bPad ? FString(TEXT("D-pad")) : KeyText((ESatKey)((int32)ESatKey::Buy1 + (int32)K)); };
	if (bOver) { Icon = TEXT("fx_jet"); Text = FString::Printf(TEXT("Everybody to %s"), FSatData::Sector(R.Sector).WhopperName); }
	else if (bFight)
	{
		Icon = TEXT("fx_softspot");
		if (Pn->Fish == ASatPawn::EFish::Swing && Pn->Things * 2 >= Sky->LineOf(Me ? Me->Slot : 0)) Text = TEXT("Now into the golden mooring posts, as hard as you can");
		else Text = TEXT("Swing a heavy haul into the golden mooring posts. Speed is what breaks them");
	}
	else if (Pn->On > 0 && G->Now() - Pn->RodeAt < 9.0) { Key = bPad ? FString(TEXT("A")) : KeyText(ESatKey::Jump); Text = TEXT("takes you back down. Your line reaches further while you are up here"); }
	else if (Pn->Fish == ASatPawn::EFish::Swing)
	{
		const int32 Holds = Sky->LineOf(Me ? Me->Slot : 0), N = Pn->Things;
		if (M.TotalHauls < 3 && N == 0) { Icon = TEXT("fx_pull"); Text = FString::Printf(TEXT("Keep holding %s and swing the hook into something"), *Hold); }
		else if (M.TotalHauls < 4 && N < Holds) { Icon = TEXT("fx_pull"); Text = TEXT("Keep holding and look around: whatever your haul hits comes along"); }
		else if (M.TotalFull < 2 && N >= Holds) { Icon = TEXT("star"); Text = TEXT("Full line! Let go, and it all comes down at once"); }
		else if (M.TotalFull < 6 && N >= Holds) { Icon = TEXT("fx_softspot"); Text = TEXT("Whip it into the ground for up to 30% more, or be greedy and keep going"); }
	}
	else if (M.TotalHauls < 2) { Icon = TEXT("mouse_left"); Text = Pn->LockId ? FString::Printf(TEXT("Hold %s to harpoon it, and keep holding"), *Hold) : FString(TEXT("Look up and find something that drifts by")); if (bPad) { Icon.Reset(); Key = TEXT("RT"); } }
	else if (M.Novas > 0 && R.Hauls < 5 && FSatRules::UpgradeAffordable(R, ESatUpgrade::Rod, 12) >= 12) { Key = BuyKeyOf(ESatUpgrade::Rod); Text = bPad ? TEXT("Left and right choose, hold up to buy. You have a fortune to spend") : TEXT("Hold it to spend your fortune on the Rod. The other numbers work the same way"); }
	else if (R.Level(ESatUpgrade::Rod) == 0 && M.Novas == 0 && Buy(ESatUpgrade::Rod)) { Key = BuyKeyOf(ESatUpgrade::Rod); Text = TEXT("buys a better Rod, right from here"); }
	else if (R.Level(ESatUpgrade::Line) == 0 && M.Novas == 0 && Buy(ESatUpgrade::Line)) { Key = BuyKeyOf(ESatUpgrade::Line); Text = TEXT("A longer Line holds more, and everything on it makes the rest worth more"); }
	else if (M.Novas == 0 && G->Stats.Has(ESatFlag::Build) && FSatRules::UsedPlots(R) == 0 && BadgeMach > 0) { Key = KeyText(ESatKey::Build); Text = TEXT("Your planet has room for a machine now. Build a Drill"); }
	else if (M.Novas == 0 && G->Stats.Has(ESatFlag::Chart) && R.Chart == 0 && BadgeStar > 0) { Key = KeyText(ESatKey::Chart); Text = TEXT("The star chart is open. Every star changes how you fish"); }
	else if (FSatRules::WhopperReady(R) && M.WhopperCount(R.Sector) == 0) { Key = KeyText(ESatKey::Workshop); Text = FString::Printf(TEXT("Call %s from the workshop when you feel strong enough"), FSatData::Sector(R.Sector).WhopperName); }
	else if (M.TotalHauls >= 6 && M.TotalHauls < 14 && M.Novas == 0) { Icon = TEXT("fx_zip"); Text = FString::Printf(TEXT("%s on the ground far away pulls you there"), *Hold); }
	const float A = HintNow = U.Warm(SatId(TEXT("hint")), !Text.IsEmpty(), 7.f);
	static FString ShownText, ShownKey, ShownIcon;
	if (!Text.IsEmpty()) { ShownText = Text; ShownKey = Key; ShownIcon = Icon; }
	if (A < 0.03f || ShownText.IsEmpty()) return;
	U.Alpha = A;
	const float Tw = U.Width(ShownText, ESatFont::Semi, 21.f);
	const float Kw = ShownKey.IsEmpty() ? 34.f : FMath::Max(34.f, U.Width(ShownKey, ESatFont::Bold, 18.f) + 18.f);
	const FSatRect B = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y - 290.f, Tw + Kw + 62.f, 52.f);
	U.Shadow(B, 26.f, 10.f, 0.3f);
	U.Box(B, Cream, 26.f, Ink, 2.4f);
	if (ShownKey.IsEmpty()) U.Icon(ShownIcon, B.X + 20.f + Kw * 0.5f, B.Cy(), 32.f, Coral);
	else U.Key(ShownKey, B.X + 20.f + Kw * 0.5f, B.Cy() - 1.f, 18.f, true);
	U.Text(ShownText, B.X + 34.f + Kw, B.Cy(), ESatFont::Semi, 21.f, Ink);
	U.Alpha = 1.f;
}

void SSatRoot::HudPerf(FSatCanvas& U)
{
	FString T = FString::Printf(TEXT("%.0f fps   worst %.1f ms"), FpsNow, FpsWorst);
	if (Me && C && C->GetNetMode() == NM_Client) T += FString::Printf(TEXT("   ping %.0f ms"), Me->GetPingInMilliseconds());
	U.Text(T, U.Size.X * 0.5f, U.Size.Y - 14.f, ESatFont::Semi, 15.f, Hex(0xBFD0D6), 1, 1.4f);
}
