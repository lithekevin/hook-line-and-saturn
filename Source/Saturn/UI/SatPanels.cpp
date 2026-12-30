// The shop, the yard, the moons, the lures, the almanac and the crew.
#include "UI/SatUi.h"

#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Net/SatOnline.h"

using namespace SatInk;

namespace
{
	FLinearColor Srgb(const FColor& C) { return FLinearColor::FromSRGBColor(C); }
	/** Colours that were made for the night sky, darkened until they read well on paper */
	FLinearColor OnPaper(const FColor& C) { return Mix(Srgb(C), Ink, 0.30f); }
	FString Kilo(double Tenfolds) { return SatFormat::Mass(FMath::Pow(10.0, Tenfolds + 3.0)); }
	const TCHAR* KindText(ESatKind K)
	{
		switch (K)
		{
		case ESatKind::Magnetic: return TEXT("Magnetic: with metal on the line, light things nearby jump on by themselves");
		case ESatKind::Splinters: return TEXT("Bursts and takes no room. The splinters knock others loose");
		case ESatKind::Shatters: return TEXT("Shatters and takes no room. Everything else in the haul is worth a quarter more");
		case ESatKind::Swims: return TEXT("Comes in shoals and fills the frenzy bar five times as fast");
		case ESatKind::Odd: return TEXT("Rare. Worth three of anything else");
		case ESatKind::Bomb: return TEXT("Goes off when it is hit, and takes everything around it down");
		default: return TEXT("Sticks to your haul. Good, honest weight");
		}
	}
}

void SSatRoot::Wish(ESatAsk What, int32 A, int32 B)
{
	const TWeakObjectPtr<ASatPlayerController> P = Pc;
	Do([P, What, A, B]() { if (P.IsValid()) P->Ask(What, A, B); });
}

bool SSatRoot::PanelOpenYet(ESatPanel P, FString* Why) const
{
	const ASatGameState* S = Pc.IsValid() ? ASatGameState::Get(Pc.Get()) : nullptr;
	if (!S) return false;
	auto No = [Why](const TCHAR* T) { if (Why) *Why = T; return false; };
	switch (P)
	{
	case ESatPanel::Build: return S->Stats.Has(ESatFlag::Build) || No(TEXT("Grow to 2 tonnes and there will be room for machines."));
	case ESatPanel::Chart: return S->Stats.Has(ESatFlag::Chart) || No(TEXT("At 4 tonnes your planet is steady enough to look at the stars."));
	case ESatPanel::Moons: return S->Stats.Has(ESatFlag::Moor) || No(TEXT("Light Mooring Rope, the first star of The Shepherd, and you can keep whole hauls as moons."));
	case ESatPanel::Lures: return S->Stats.Has(ESatFlag::Lures) || No(TEXT("Light Tackle Box, in The Siren, to hang lures on the lighthouse."));
	case ESatPanel::Nebula: return S->Meta.Novas > 0 || FSatRules::NovaPossible(S->Run) || S->Meta.Stardust > 0.0 || No(TEXT("From 100 million tonnes on, a planet can go supernova. What is left makes the next one stronger, for ever."));
	default: return true;
	}
}

void SSatRoot::Purse(FSatCanvas& U, float Right, float Y, bool bDark)
{
	float X = Right;
	for (int32 i = SatNumRes - 1; i >= 0; --i)
	{
		if (G->Run.Earned.V[i] <= 0.0) continue;
		const FSatResDef& D = FSatData::Res((ESatRes)i);
		X -= U.Text(SatFormat::Number(U.Roll(SatId(TEXT("res"), i), G->Run.Purse.V[i], 11.f)), X, Y, ESatFont::Bold, 23.f, bDark ? Cream : Ink, 2);
		U.Icon(D.Id, X - 17.f, Y, 25.f, bDark ? Srgb(D.Colour) : OnPaper(D.Colour));
		if (U.Zone(SatId(TEXT("purse"), i), FSatRect(X - 32.f, Y - 16.f, Right - X + 32.f, 32.f)) || U.Hot(SatId(TEXT("purse"), i))) Tip(D.Name, G->LiveRate.V[i] > 0.0 ? FString::Printf(TEXT("Machines make %s per second."), *SatFormat::Number(G->LiveRate.V[i])) : FString(TEXT("Nothing makes this by itself yet.")));
		X -= 50.f;
	}
}

void SSatRoot::Section(FSatCanvas& U, const FString& Text, float X, float Y, float W, const FString& Extra)
{
	const float Tw = U.Text(Text, X, Y, ESatFont::SlabBold, 22.f, Ink);
	const float Ew = Extra.IsEmpty() ? 0.f : U.Text(Extra, X + W, Y, ESatFont::Semi, 17.f, Soft, 2) + 12.f;
	U.Box(FSatRect(X + Tw + 14.f, Y - 1.f, W - Tw - 14.f - Ew, 2.f), Sand);
}

void SSatRoot::Locked(FSatCanvas& U, const FSatRect& R, const FString& Icon, const FString& Head, const FString& Body)
{
	const bool bDark = Panel == ESatPanel::Chart || Panel == ESatPanel::Nebula;
	const FVector2f O(R.Cx(), R.Cy() - 70.f);
	U.Disc(O, 82.f, bDark ? Slate : Paper, bDark ? Brass : Sand, 3.f);
	U.Icon(Icon, O.X, O.Y, 92.f, bDark ? Fade(Cream, 0.4f) : Fade(Ink, 0.35f));
	U.Disc(O + FVector2f(58.f, 56.f), 25.f, Coral, bDark ? Night : Cream, 3.f);
	U.Icon(TEXT("lock"), O.X + 58.f, O.Y + 56.f, 26.f, Cream);
	U.Text(Head, O.X, O.Y + 128.f, ESatFont::Head, 32.f, bDark ? Cream : Ink, 1);
	U.Wrap(Body, FSatRect(O.X - 260.f, O.Y + 156.f, 520.f, 100.f), ESatFont::Slab, 22.f, bDark ? Sand : Soft, 1, 1.3f);
}

int32 SSatRoot::AmountButtons(FSatCanvas& U, float Right, float Y)
{
	static const TCHAR* const N[3] = { TEXT("x1"), TEXT("x10"), TEXT("Max") };
	const float W = 62.f;
	const FSatRect All(Right - W * 3 - 6.f, Y - 18.f, W * 3 + 6.f, 36.f);
	U.Box(All, Paper, 18.f, Sand, 1.6f);
	for (int32 i = 0; i < 3; ++i)
	{
		const uint32 Id = SatId(TEXT("amount"), i);
		const FSatRect R(All.X + 3.f + W * i, All.Y + 3.f, W, All.H - 6.f);
		if (U.Zone(Id, R)) { BuyMode = i; U.Sound(TEXT("ui_click"), 0.4f); }
		const float K = U.Warm(HashCombine(Id, 3u), BuyMode == i, 18.f), H = U.Warm(Id, U.Hot(Id));
		U.Box(R, Mix(Fade(Sand, 0.7f * H), Ink, K), 15.f);
		U.Text(N[i], R.Cx(), R.Cy(), ESatFont::Bold, 18.f, Mix(Ink, Cream, K), 1);
	}
	return BuyMode;
}

// ---------------------------------------------------------------- the frame round every panel

void SSatRoot::Frame(FSatCanvas& U)
{
	static const TCHAR* const Names[(int32)ESatPanel::Num] = { TEXT("Workshop"), TEXT("Star chart"), TEXT("Build"), TEXT("Moons"), TEXT("Lures"), TEXT("Almanac"), TEXT("Nebula"), TEXT("Crew") };
	static const TCHAR* const Icons[(int32)ESatPanel::Num] = { TEXT("tab_workshop"), TEXT("tab_chart"), TEXT("tab_build"), TEXT("tab_moons"), TEXT("tab_lures"), TEXT("tab_almanac"), TEXT("tab_nebula"), TEXT("tab_crew") };
	const bool bSky = Panel == ESatPanel::Chart || Panel == ESatPanel::Nebula;
	const float K = FMath::InterpEaseOut(0.f, 1.f, PanelIn, 3.f);
	const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f + (1.f - K) * 36.f, FMath::Min(bSky ? 1600.f : 1320.f, U.Size.X - 50.f), FMath::Min(bSky ? 960.f : 860.f, U.Size.Y - 50.f));

	if (U.Zone(SatId(TEXT("outside")), FSatRect(0, 0, U.Size.X, U.Size.Y))) Do([this]() { Close(); });
	U.Zone(SatId(TEXT("inside")), R);
	U.Card(R, 24.f, bSky);

	// tabs
	const FSatRect T(R.X + 18.f, R.Y + 18.f, 124.f, R.H - 36.f);
	U.Box(T, bSky ? Deep : Ink, 16.f);
	const float Th = FMath::Min(98.f, (T.H - 12.f) / (float)ESatPanel::Num);
	for (int32 i = 0; i < (int32)ESatPanel::Num; ++i)
	{
		const uint32 Id = SatId(TEXT("tab"), i);
		const FSatRect Q(T.X + 6.f, T.Y + 6.f + Th * i, T.W - 12.f, Th - 6.f);
		const bool bOpen = PanelOpenYet((ESatPanel)i), bThis = (int32)Panel == i;
		if (U.Zone(Id, Q) && !bThis) Do([this, i]() { Open((ESatPanel)i); });
		const float H = U.Warm(Id, U.Hot(Id)), S = U.Warm(HashCombine(Id, 9u), bThis, 18.f);
		U.Box(Q, Mix(Fade(Slate, 0.65f * H), bSky ? Slate : Cream, S), 12.f);
		const FLinearColor Col = Mix(bOpen ? Mix(Sand, Cream, H) : Hex(0x6B8290), bSky ? Gold : Coral, S);
		U.Icon(bOpen ? Icons[i] : TEXT("lock"), Q.Cx(), Q.Y + Q.H * 0.40f, (bOpen ? 40.f : 26.f) + 3.f * H, Col);
		U.Text(Names[i], Q.Cx(), Q.B() - 17.f, ESatFont::Bold, 17.f, Mix(bOpen ? Cream : Hex(0x6B8290), bSky ? Cream : Ink, S), 1);
		const int32 Badge = i == 0 ? BadgeUp : i == 1 ? BadgeStar : i == 2 ? BadgeMach : 0;
		if (Badge > 0 && bOpen) { U.Disc(FVector2f(Q.R() - 17.f, Q.Y + 17.f), 12.f, Coral, bThis && !bSky ? Cream : Ink, 2.f); U.Text(FString::FromInt(Badge), Q.R() - 17.f, Q.Y + 17.f, ESatFont::Extra, 16.f, White, 1); }
	}
	BadgeLeft -= Dt;
	if (BadgeLeft <= 0.f) { BadgeLeft = 0.25f; BadgeUp = AffordableUpgrades(); BadgeStar = AffordableStars(); BadgeMach = AffordableMachines(); }

	// title and purse
	const float X = T.R() + 28.f;
	const float Hy = R.Y + 48.f;
	U.Text(Names[(int32)Panel], X, Hy, ESatFont::Head, 36.f, bSky ? Cream : Ink);
	if (U.Round(SatId(TEXT("close")), R.R() - 46.f, Hy, 19.f, TEXT("close"), bSky ? ESatButton::Dark : ESatButton::Paper, true, 19.f)) Do([this]() { Close(); });
	if (Panel == ESatPanel::Nebula)
	{
		const float W = U.Text(SatFormat::Number(U.Roll(SatId(TEXT("dust")), G->Meta.Stardust)), R.R() - 84.f, Hy, ESatFont::Bold, 27.f, Cream, 2);
		U.Icon(TEXT("stardust"), R.R() - 84.f - W - 22.f, Hy, 31.f, Violet);
	}
	else if (Panel == ESatPanel::Crew || Panel == ESatPanel::Almanac)
	{
		const float W = U.Text(FString::Printf(TEXT("%d Pearls"), G->Meta.Pearls), R.R() - 84.f, Hy, ESatFont::Bold, 24.f, Ink, 2);
		U.Icon(TEXT("pearl"), R.R() - 84.f - W - 20.f, Hy, 26.f, VioletDark);
	}
	else Purse(U, R.R() - 84.f, Hy, bSky);

	const FSatRect In(X, R.Y + 88.f, R.R() - 34.f - X, R.B() - 30.f - R.Y - 88.f);
	FString Why;
	if (!PanelOpenYet(Panel, &Why)) { Locked(U, In, Icons[(int32)Panel], TEXT("Not yet"), Why); return; }
	switch (Panel)
	{
	case ESatPanel::Workshop: PanelWorkshop(U, In); break;
	case ESatPanel::Chart: PanelChart(U, In); break;
	case ESatPanel::Build: PanelBuild(U, In); break;
	case ESatPanel::Moons: PanelMoons(U, In); break;
	case ESatPanel::Lures: PanelLures(U, In); break;
	case ESatPanel::Almanac: PanelAlmanac(U, In); break;
	case ESatPanel::Nebula: PanelNebula(U, In); break;
	case ESatPanel::Crew: PanelCrew(U, In); break;
	default: break;
	}
}

// ---------------------------------------------------------------- workshop

FString SSatRoot::UpgradeNow(ESatUpgrade U, int32 Level) const
{
	const FSatStats& S = Me ? Me->Stats() : G->Stats;
	const int32 Now = G->Run.Level(U);
	switch (U)
	{
	case ESatUpgrade::Rod: { auto F = [](int32 L) { return FMath::Pow(1.14, (double)L) * FMath::Pow(1.5, (double)(L / 25)); }; return TEXT("Power ") + SatFormat::Number(S[ESatStat::Power] * F(Level) / F(Now)); }
	case ESatUpgrade::Line: return FString::Printf(TEXT("Holds %.0f"), S[ESatStat::Line] + (Level - Now));
	case ESatUpgrade::Hook: return FString::Printf(TEXT("Size +%.0f%%"), 100.0 * (S[ESatStat::HookSize] * (1.0 + 0.07 * Level) / (1.0 + 0.07 * Now) - 1.0));
	case ESatUpgrade::Magnet: return FString::Printf(TEXT("Range %.1f m"), S[ESatStat::Magnet] + 0.8 * (Level - Now));
	case ESatUpgrade::Boots: return FString::Printf(TEXT("Runs %.1f m/s"), S[ESatStat::Run] * (1.0 + 0.04 * Level) / (1.0 + 0.04 * Now));
	case ESatUpgrade::Sack: return TEXT("Resources ") + SatFormat::Mult(FMath::Pow(1.10, (double)Level));
	default: return TEXT("Mass ") + SatFormat::Mult(1.0 + 0.04 * Level);
	}
}

void SSatRoot::PanelWorkshop(FSatCanvas& U, const FSatRect& R)
{
	const float Lw = 712.f, Gap = 28.f;
	AmountButtons(U, R.X + Lw, R.Y + 16.f);
	Section(U, TEXT("Your tackle"), R.X, R.Y + 16.f, Lw - 210.f, C && C->UsingPad() ? FString() : FString(TEXT("Also with keys 1 to 7 while you play")));

	const float Top = R.Y + 46.f, Pitch = (R.B() - Top) / SatNumUpgrades;
	for (int32 i = 0; i < SatNumUpgrades; ++i)
	{
		const ESatUpgrade Up = (ESatUpgrade)i;
		const FSatUpgradeDef& D = FSatData::Upgrade(Up);
		const FSatRect Q(R.X, Top + Pitch * i, Lw, Pitch - 9.f);
		const bool bOpen = FSatRules::UpgradeUnlocked(G->Run, Up);
		U.Box(Q, bOpen ? Paper : Fade(Paper, 0.55f), 14.f, Sand, 1.5f);
		const FVector2f O(Q.X + 46.f, Q.Cy());
		U.Disc(O, 31.f, bOpen ? Ink : Sand);
		U.Icon(FString(TEXT("up_")) + D.Id, O.X, O.Y, 38.f, bOpen ? Gold : Fade(Ink, 0.35f));
		const float X = Q.X + 92.f;
		if (!bOpen)
		{
			U.Text(D.Name, X, Q.Cy() - 13.f, ESatFont::SlabBold, 23.f, Fade(Ink, 0.5f));
			FString Need;
			if (G->Run.BestMass < FSatRules::UnlockMass(D.Unlock) * 0.9999) Need = FString::Printf(TEXT("From %s on"), *Kilo(D.Unlock));
			else for (int32 r = 0; r < SatNumRes; ++r) if (D.Cost.V[r] > 0 && G->Run.Earned.V[r] <= 0) Need = FString::Printf(TEXT("Find some %s first"), FSatData::Res((ESatRes)r).Name);
			U.Text(Need, X, Q.Cy() + 14.f, ESatFont::Medium, 18.f, Soft);
			U.Icon(TEXT("lock"), Q.R() - 40.f, Q.Cy(), 25.f, Fade(Ink, 0.35f));
			continue;
		}
		const int32 Lv = G->Run.Level(Up);
		const bool bMax = Lv >= D.Max;
		const int32 Can = FSatRules::UpgradeAffordable(G->Run, Up);
		const int32 N = bMax ? 0 : FMath::Min(D.Max - Lv, BuyMode == 0 ? 1 : BuyMode == 1 ? 10 : FMath::Max(1, Can));
		const float Nw = U.Text(D.Name, X, Q.Y + 21.f, ESatFont::SlabBold, 23.f, Ink);
		U.Text(FString::Printf(TEXT("level %d"), Lv), X + Nw + 11.f, Q.Y + 22.f, ESatFont::Bold, 17.f, Soft);
		U.Fit(D.Desc, X, Q.Y + 45.f, 350.f, ESatFont::Medium, 17.f, Soft);
		// what you have and what you get
		const float Fy = Q.B() - 17.f;
		float Fx = X + U.Text(UpgradeNow(Up, Lv), X, Fy, ESatFont::Bold, 18.f, Ink) + 9.f;
		if (!bMax)
		{
			U.Icon(TEXT("arrow_right"), Fx + 7.f, Fy, 15.f, Coral);
			FString Next = UpgradeNow(Up, Lv + N);
			int32 Cut = INDEX_NONE;
			// only the number changes, so only the number is repeated
			if (Next.FindChar(TEXT(' '), Cut)) Next = Next.Mid(Cut + 1);
			Fx += 20.f + U.Text(Next, Fx + 20.f, Fy, ESatFont::Bold, 18.f, CoralDark);
		}
		if (Up == ESatUpgrade::Rod)
		{
			const FSatRect B(X + 270.f, Fy - 4.f, 84.f, 8.f);
			U.Bar(B, (Lv % 25) / 25.f, Gold, Sand);
			if (U.Zone(SatId(TEXT("rodbar")), B.Inset(-4.f, -10.f)) || U.Hot(SatId(TEXT("rodbar")))) Tip(FString::Printf(TEXT("%d levels to go"), 25 - Lv % 25), TEXT("Every 25 levels of Rod multiply your swing power by 1.5."));
		}
		if (bMax) { U.Text(TEXT("Complete"), Q.R() - 24.f, Q.Cy(), ESatFont::Bold, 20.f, SeaDark, 2); continue; }
		const FSatPurse Cost = FSatRules::UpgradeCost(G->Run, Up, N);
		const bool bCan = G->Run.Purse.Covers(Cost);
		int32 Kinds = 0;
		float Frac = 1.f;
		for (int32 r = 0; r < SatNumRes; ++r) if (Cost.V[r] > 0) { ++Kinds; Frac = FMath::Min(Frac, (float)(G->Run.Purse.V[r] / Cost.V[r])); }
		U.Cost(Cost, Q.R() - 158.f, Q.Cy(), 21.f, &G->Run.Purse, false, 2);
		if (U.Button(SatId(TEXT("buy"), i), FSatRect(Q.R() - 142.f, Q.Cy() - 25.f, 128.f, 50.f), N == 1 ? FString(TEXT("Buy")) : FString::Printf(TEXT("Buy %d"), N), bCan ? ESatButton::Coral : ESatButton::Paper, bCan, FString(), 21.f, bCan ? -1.f : Frac)) Wish(ESatAsk::Upgrade, i, N);
	}

	// ---- right side: the big one, contracts
	const float X = R.X + Lw + Gap, W = R.R() - X;
	const FSatSectorDef& Se = FSatData::Sector(G->Run.Sector);
	const double Needs = FSatRules::WhopperNeeds(G->Run);
	const bool bReady = FSatRules::WhopperReady(G->Run);
	const FSatRect B(X, R.Y, W, 262.f);
	U.Box(B, Ink, 18.f);
	U.Icon(TEXT("fx_whopper"), B.X + 30.f, B.Y + 32.f, 32.f, Coral);
	U.Text(bReady ? TEXT("It is out there") : TEXT("The big one"), B.X + 54.f, B.Y + 32.f, ESatFont::SlabBold, 22.f, Cream);
	const bool bSeen = G->Meta.WhopperCount(G->Run.Sector) > 0;
	U.Picture(FString(TEXT("whopper_")) + Se.WhopperId, FSatRect(B.R() - 142.f, B.Y + 10.f, 132.f, 132.f), bReady || bSeen ? White : FLinearColor(0.02f, 0.05f, 0.08f, 0.9f));
	U.Fit(Se.WhopperName, B.X + 18.f, B.Y + 72.f, W - 166.f, ESatFont::Head, 27.f, Gold);
	U.Wrap(Se.WhopperBlurb, FSatRect(B.X + 18.f, B.Y + 92.f, W - 170.f, 60.f), ESatFont::Italic, 17.f, Sand, 0, 1.2f);
	const double Prog = FMath::LogX(10.0, FMath::Max(1.0, G->Run.Mass / 1000.0)) / FMath::LogX(10.0, Needs / 1000.0);
	U.Bar(FSatRect(B.X + 18.f, B.Y + 158.f, W - 36.f, 9.f), (float)Prog, Coral, Hex(0x000000, 0.5f));
	const bool bBusy = Sky && Sky->Whopper.Phase != ESatWhop::None;
	if (!bReady) U.Wrap(FString::Printf(TEXT("Grow to %s and you can call it."), *SatFormat::Mass(Needs)), FSatRect(B.X + 18.f, B.Y + 184.f, W - 36.f, 60.f), ESatFont::Semi, 19.f, Cream, 0, 1.25f);
	else if (U.Button(SatId(TEXT("whopper")), FSatRect(B.X + 18.f, B.Y + 188.f, W - 36.f, 56.f), bBusy ? FString(TEXT("It is here")) : FString::Printf(TEXT("Call %s"), Se.WhopperName), ESatButton::Coral, !bBusy, TEXT("fx_whopper"), 22.f)) { Wish(ESatAsk::Whopper); Do([this]() { Close(); }); }

	float Y = B.B() + 30.f;
	Section(U, TEXT("Contracts"), X, Y, W);
	Y += 24.f;
	if (!G->Stats.Has(ESatFlag::Contracts)) U.Wrap(TEXT("At 8 tonnes somebody will notice you and ask for things."), FSatRect(X, Y, W, 60.f), ESatFont::Slab, 18.f, Soft, 0, 1.25f);
	else if (!G->Run.Contracts.Num()) U.Text(TEXT("The next one is on its way."), X, Y + 14.f, ESatFont::Slab, 18.f, Soft);
	if (!G->Run.Contracts.Num()) Y += 56.f;
	for (const FSatContract& Ct : G->Run.Contracts)
	{
		const FSatRect Q(X, Y, W, 92.f);
		U.Box(Q, Paper, 13.f, Sand, 1.5f);
		U.Fit(FSatRules::ContractText(Ct), Q.X + 16.f, Q.Y + 24.f, W - 70.f, ESatFont::Bold, 19.f, Ink);
		const FSatPurse Pay = FSatRules::ContractPay(G->Run, G->Stats, Ct);
		const float Px = Q.X + 16.f + U.Cost(Pay, Q.X + 16.f, Q.Y + 51.f, 18.f, nullptr, false);
		U.Icon(TEXT("pearl"), Px + 22.f, Q.Y + 51.f, 19.f, VioletDark);
		U.Text(FString::FromInt(Ct.Pearls), Px + 35.f, Q.Y + 51.f, ESatFont::Bold, 18.f, Ink);
		U.Bar(FSatRect(Q.X + 16.f, Q.B() - 19.f, W - 32.f, 7.f), Ct.Have / FMath::Max(0.01f, Ct.Need), Sea, Sand);
		const uint32 Sw = SatId(TEXT("swap"), Ct.Serial);
		if (U.Round(Sw, Q.R() - 28.f, Q.Y + 27.f, 15.f, TEXT("refresh"), ESatButton::Dark, true, 17.f)) Wish(ESatAsk::Contract, Ct.Serial);
		if (U.Hot(Sw)) Tip(TEXT("Swap it"), TEXT("Tears this one up. A new one arrives in a moment."));
		Y += 100.f;
	}
	if (Y < R.B() - 60.f)
	{
		Y += 14.f;
		Section(U, TEXT("Right now"), X, Y, W);
		const FSatStats& St = Me ? Me->Stats() : G->Stats;
		struct FLine { const TCHAR* Name; FString Value; };
		const FLine Lines[] = { { TEXT("Loot from hauls"), SatFormat::Mult(St[ESatStat::LootAll] * St[ESatStat::ChunkValue]) }, { TEXT("Mass from hauls"), SatFormat::Mult(St[ESatStat::MassGain]) }, { TEXT("Machines"), SatFormat::Mult(St[ESatStat::MachineAll]) }, { TEXT("Golden things"), SatFormat::Percent(FMath::Min(1.0, St[ESatStat::Luck]), 1) } };
		Y += 26.f;
		for (const FLine& L : Lines)
		{
			if (Y > R.B() - 8.f) break;
			U.Text(L.Name, X, Y, ESatFont::Medium, 18.f, Soft);
			U.Text(L.Value, X + W, Y, ESatFont::Bold, 18.f, Ink, 2);
			Y += 25.f;
		}
	}
}

// ---------------------------------------------------------------- build

void SSatRoot::PanelBuild(FSatCanvas& U, const FSatRect& R)
{
	const int32 Used = FSatRules::UsedPlots(G->Run), Plots = FSatRules::Plots(G->Run, G->Stats);
	Section(U, FString::Printf(TEXT("Plots %d of %d"), Used, Plots), R.X, R.Y + 16.f, R.W - 210.f, Used >= Plots ? TEXT("Grow, or light Elbow Room on the chart, for more") : TEXT("Neighbours matter: look at the green line on each card"));
	AmountButtons(U, R.R(), R.Y + 16.f);
	static const ESatMachine Order[8] = { ESatMachine::Drill, ESatMachine::Crusher, ESatMachine::Scrapper, ESatMachine::Condenser, ESatMachine::Greenhouse, ESatMachine::Kiln, ESatMachine::Press, ESatMachine::Autocaster };
	const float Top = R.Y + 46.f, Pw = (R.W + 14.f) / 2.f, Ph = (R.B() - Top + 10.f) / 4.f;
	for (int32 i = 0; i < 8; ++i)
	{
		const ESatMachine M = Order[i];
		const FSatMachineDef& D = FSatData::Machine(M);
		const FSatRect Q(R.X + Pw * (i % 2), Top + Ph * (i / 2), Pw - 14.f, Ph - 10.f);
		const bool bOpen = FSatRules::MachineUnlocked(G->Run, G->Meta, M);
		const int32 Lv = G->Run.Level(M), Have = G->Run.CountPlaced(M);
		U.Box(Q, bOpen ? Paper : Fade(Paper, 0.55f), 16.f, Sand, 1.5f);
		const FSatRect Pic(Q.X + 10.f, Q.Y + 12.f, 112.f, 112.f);
		U.Box(Pic, bOpen ? Hex(0x2B4353) : Sand, 14.f);
		U.Picture(FString(TEXT("machine_")) + D.Id, Pic.Inset(2.f), bOpen ? White : FLinearColor(0.02f, 0.03f, 0.05f, 0.45f));
		const float X = Pic.R() + 16.f, W = Q.R() - 14.f - X;
		const float Nw = U.Text(D.Name, X, Q.Y + 25.f, ESatFont::SlabBold, 23.f, bOpen ? Ink : Fade(Ink, 0.5f));
		if (!bOpen)
		{
			FString Need;
			if (G->Run.BestMass < FSatRules::UnlockMass(D.Unlock) * 0.9999) Need = FString::Printf(TEXT("From %s on"), *Kilo(D.Unlock));
			else for (int32 r = 0; r < SatNumRes; ++r) if (D.Cost.V[r] > 0 && G->Run.Earned.V[r] <= 0) Need = FString::Printf(TEXT("Find some %s first"), FSatData::Res((ESatRes)r).Name);
			U.Text(Need, X, Q.Y + 54.f, ESatFont::Bold, 18.f, Soft);
			U.Wrap(D.Desc, FSatRect(X, Q.Y + 70.f, W, 60.f), ESatFont::Slab, 17.f, Fade(Soft, 0.8f), 0, 1.2f);
			U.Icon(TEXT("lock"), Q.R() - 32.f, Q.Y + 28.f, 23.f, Fade(Ink, 0.35f));
			continue;
		}
		if (Lv > 0) U.Text(FString::Printf(TEXT("level %d"), Lv), X + Nw + 10.f, Q.Y + 26.f, ESatFont::Bold, 17.f, Soft);
		if (Have > 0) U.Text(FString::Printf(TEXT("%d standing"), Have), Q.R() - 16.f, Q.Y + 26.f, ESatFont::Bold, 17.f, SeaDark, 2);
		U.Fit(D.Desc, X, Q.Y + 51.f, W, ESatFont::Slab, 17.f, Soft);
		// what it does now
		FString Out;
		const double Lo = FMath::Max(1.0, FSatRules::MachineOutput(M, FMath::Max(1, Lv)));
		if (D.Makes >= 0)
		{
			double Sum = 0.0;
			for (const FSatPlaced& P : G->Run.Placed) if (P.Machine() == M) Sum += FSatRules::MachineRate(G->Run, G->Stats, P);
			Out = Have > 0 ? FString::Printf(TEXT("%s %s"), FSatData::Res((ESatRes)D.Makes).Name, *SatFormat::Rate(Sum)) : FString::Printf(TEXT("Makes %s"), FSatData::Res((ESatRes)D.Makes).Name);
		}
		else if (M == ESatMachine::Crusher) Out = FString::Printf(TEXT("Loot %s for hauls in the bowl"), *SatFormat::Mult(G->Stats[ESatStat::CrusherBonus] + 0.04 * FMath::Max(0, Lv - 1)));
		else if (M == ESatMachine::Press) Out = Have > 0 ? FString::Printf(TEXT("Mass +%s every minute"), *SatFormat::Percent(G->Stats.MassRate * 60.0 / FMath::Max(G->Run.Mass, 1.0), 1)) : FString(TEXT("Adds a share of the planet's own mass"));
		else Out = FString::Printf(TEXT("Shoots by itself, output %s"), *SatFormat::Mult(Lo));
		U.Fit(Out, X, Q.Y + 77.f, W, ESatFont::Bold, 18.f, Ink);
		U.Fit(D.Neighbours, X, Q.Y + 100.f, W, ESatFont::Semi, 16.f, SeaDark);

		// buttons along the bottom
		const float By = Q.B() - 46.f;
		const FSatPurse Pc0 = FSatRules::PlaceCost(G->Run, M);
		const bool bRoom = Used < Plots, bPay = G->Run.Purse.Covers(Pc0);
		const uint32 Pid = SatId(TEXT("place"), i);
		if (U.Button(Pid, FSatRect(Q.X + 12.f, By, 108.f, 38.f), Have ? TEXT("One more") : TEXT("Place"), Have ? ESatButton::Sea : ESatButton::Coral, bRoom && bPay, FString(), 18.f)) { const TWeakObjectPtr<ASatPlayerController> P = Pc; Do([P, M]() { if (P.IsValid()) P->BeginBuild(M); }); }
		if (!bRoom && FSatRect(Q.X + 12.f, By, 108.f, 38.f).Has(Touch.Mouse)) Tip(TEXT("No free plot"), TEXT("Your planet needs to grow before another machine fits."));
		U.Cost(Pc0, Q.X + 130.f, By + 18.f, 17.f, &G->Run.Purse, false);
		if (Lv > 0)
		{
			const int32 Can = FSatRules::MachineAffordable(G->Run, M);
			const int32 N = BuyMode == 0 ? 1 : BuyMode == 1 ? 10 : FMath::Max(1, Can);
			const FSatPurse Cost = FSatRules::MachineCost(G->Run, M, N);
			const bool bCan = G->Run.Purse.Covers(Cost);
			float Frac = 1.f;
			for (int32 r = 0; r < SatNumRes; ++r) if (Cost.V[r] > 0) Frac = FMath::Min(Frac, (float)(G->Run.Purse.V[r] / Cost.V[r]));
			const FSatRect Bt(Q.R() - 124.f, By, 112.f, 38.f);
			const uint32 Id = SatId(TEXT("level"), i);
			if (U.Button(Id, Bt, N == 1 ? FString(TEXT("Level up")) : FString::Printf(TEXT("+%d levels"), N), bCan ? ESatButton::Coral : ESatButton::Paper, bCan, FString(), 18.f, bCan ? -1.f : Frac)) Wish(ESatAsk::Machine, (int32)M, N);
			U.Cost(Cost, Bt.X - 10.f, By + 18.f, 17.f, &G->Run.Purse, false, 2);
			if (Bt.Has(Touch.Mouse)) Tip(FString::Printf(TEXT("Level %d"), Lv + N), FString::Printf(TEXT("Output %s of what it is now. Levels count for every %s you own. Every 25 levels add 10%% on top."), *SatFormat::Mult(FSatRules::MachineOutput(M, Lv + N) / Lo), D.Name));
		}
	}
}

// ---------------------------------------------------------------- moons

void SSatRoot::PanelMoons(FSatCanvas& U, const FSatRect& R)
{
	const int32 Berths = FSatRules::Berths(G->Stats);
	Section(U, FString::Printf(TEXT("%d of %d berths taken"), G->Run.Moons.Num(), Berths), R.X, R.Y + 16.f, R.W, G->Stats.Has(ESatFlag::FullHouse) ? TEXT("Full House: loot x2 and mass x1.25 while every berth is taken") : TEXT("Different kinds of moon multiply each other"));

	// the little system, seen from above
	const FSatRect Q(R.X, R.Y + 48.f, 520.f, R.H - 48.f);
	U.Box(Q, Night, 20.f, Ink, 2.f);
	U.PushClip(Q.Inset(3.f));
	Stars(U, Q, 77u);
	const FVector2f O(Q.Cx(), Q.Cy());
	const FSatPalette& Pal = FSatData::Sector(G->Run.Sector).Palette;
	for (int32 i = 0; i < Berths; ++i)
	{
		const float Rad = 118.f + 40.f * i;
		U.Arc(O, Rad, 0.f, 360.f, Fade(Brass, 0.45f), 1.8f);
	}
	U.Disc(O, 74.f, Mix(Srgb(Pal.Mid), Night, 0.45f));
	U.Disc(O, 68.f, Srgb(Pal.Mid));
	U.Disc(O + FVector2f(-16.f, -18.f), 40.f, Mix(Srgb(Pal.Mid), Srgb(Pal.High), 0.6f));
	U.Disc(O + FVector2f(22.f, 20.f), 11.f, Srgb(Pal.Crater));
	U.Disc(O + FVector2f(-30.f, 28.f), 7.f, Srgb(Pal.Crater));
	int32 Shown = 0;
	for (int32 s = 0; s < 8 && Shown < Berths; ++s)
	{
		const FSatMoon* M = Sky ? Sky->MoonIn(s) : nullptr;
		if (!M) continue;
		const float Rad = 118.f + 40.f * Shown++;
		const float A = Clock * 24.f / Rad * 3.f + s * 1.7f;
		const FVector2f P = O + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Rad;
		U.Picture(FString(TEXT("sky_")) + FSatData::Species(M->Species).Id, FSatRect::Mid(P.X, P.Y, 66.f, 66.f));
	}
	U.PopClip();

	// the berths
	const float X = Q.R() + 26.f, W = R.R() - X;
	float Y = Q.Y;
	const float H = FMath::Min(132.f, (Q.H + 12.f) / FMath::Max(1, Berths) - 12.f);
	int32 Row = 0;
	for (int32 s = 0; s < 8 && Row < Berths; ++s)
	{
		const FSatMoon* M = Sky ? Sky->MoonIn(s) : nullptr;
		if (!M) continue;
		++Row;
		const FSatSpeciesDef& D = FSatData::Species(M->Species);
		const FSatRect B(X, Y, W, H);
		U.Box(B, Paper, 16.f, M->Variant == 1 ? Gold : M->Variant == 2 ? Violet : Sand, M->Variant ? 2.5f : 1.5f);
		U.Disc(FVector2f(B.X + 58.f, B.Cy()), 43.f, Hex(0x2B4353));
		U.Picture(FString(TEXT("sky_")) + D.Id, FSatRect::Mid(B.X + 58.f, B.Cy(), 84.f, 84.f));
		const float Tx = B.X + 118.f;
		U.Fit(M->Things > 1 ? FString::Printf(TEXT("%s and %d more"), *FSatRules::BodyName(M->Species, (ESatVariant)M->Variant, M->Tier), M->Things - 1) : FSatRules::BodyName(M->Species, (ESatVariant)M->Variant, M->Tier), Tx, B.Y + 27.f, W - 250.f, ESatFont::SlabBold, 22.f, Ink);
		U.Fit(FSatRules::MoonText(*M, G->Stats), Tx, B.Y + 54.f, W - 250.f, ESatFont::Bold, 19.f, SeaDark);
		if (G->Stats.Has(ESatFlag::Interest)) U.Text(FString::Printf(TEXT("Worth +%.0f%% by now"), M->Interest * 12.f), Tx, B.Y + 80.f, ESatFont::Semi, 17.f, Soft);
		else U.Text(FString(FSatData::Class(D.Class).Name) + TEXT(" moon"), Tx, B.Y + 80.f, ESatFont::Medium, 17.f, Soft);
		const uint32 Id = SatId(TEXT("drop"), s);
		if (U.Button(Id, FSatRect(B.R() - 118.f, B.Cy() - 22.f, 102.f, 44.f), TEXT("Drop"), ESatButton::Paper, true, TEXT("arrow_down"), 19.f)) Wish(ESatAsk::DropMoon, s);
		if (U.Hot(Id)) Tip(TEXT("Let it fall"), TEXT("It lands near you like any other haul and pays its loot. The bonus ends, the berth is free again."));
		Y += H + 12.f;
	}
	for (; Row < Berths; ++Row)
	{
		const FSatRect B(X, Y, W, H);
		U.Box(B, Fade(Paper, 0.45f), 16.f, Sand, 1.5f);
		U.Arc(FVector2f(B.X + 58.f, B.Cy()), 38.f, Clock * 20.f, Clock * 20.f + 300.f, Tan, 2.4f);
		U.Icon(TEXT("fx_moon"), B.X + 58.f, B.Cy(), 34.f, Tan);
		U.Text(TEXT("Free berth"), B.X + 118.f, B.Cy() - 15.f, ESatFont::SlabBold, 22.f, Soft);
		U.Text(FString::Printf(TEXT("Swing a haul together, then press %s"), *KeyText(ESatKey::Moor)), B.X + 118.f, B.Cy() + 13.f, ESatFont::Medium, 18.f, Soft);
		Y += H + 12.f;
	}
}

// ---------------------------------------------------------------- lures

void SSatRoot::PanelLures(FSatCanvas& U, const FSatRect& R)
{
	Section(U, TEXT("Hung on the lighthouse"), R.X, R.Y + 16.f, R.W, TEXT("One at a time. The same one again adds time"));
	const FSatRect N(R.X, R.Y + 46.f, R.W, 96.f);
	U.Box(N, Ink, 18.f);
	const float Lamp = 0.5f + 0.5f * FMath::Sin(Clock * 3.f);
	U.Disc(FVector2f(N.X + 54.f, N.Cy()), 34.f + 3.f * Lamp, G->Run.Lure ? Fade(Gold, 0.18f + 0.15f * Lamp) : Hex(0x35505E, 0.5f));
	U.Icon(TEXT("m_lighthouse"), N.X + 54.f, N.Cy(), 46.f, G->Run.Lure ? Gold : Fade(Cream, 0.5f));
	if (G->Run.Lure)
	{
		const ESatLure L = (ESatLure)G->Run.Lure;
		U.Text(FSatData::Lure(L).Name, N.X + 108.f, N.Y + 33.f, ESatFont::Head, 25.f, Cream);
		U.Text(FSatData::Lure(L).Desc, N.X + 108.f, N.Y + 63.f, ESatFont::Slab, 19.f, Sand);
		U.Text(SatFormat::Time(G->Run.LureLeft), N.R() - 26.f, N.Cy(), ESatFont::Head, 34.f, Gold, 2);
	}
	else
	{
		U.Text(TEXT("Nothing"), N.X + 108.f, N.Y + 33.f, ESatFont::Head, 25.f, Fade(Cream, 0.8f));
		U.Text(TEXT("You take what comes. That is fine too."), N.X + 108.f, N.Y + 63.f, ESatFont::Slab, 19.f, Sand);
	}
	const float Top = N.B() + 18.f, Pw = (R.W + 14.f) / 2.f, Ph = (R.B() - Top + 12.f) / 4.f;
	for (int32 i = 1; i < SatNumLures; ++i)
	{
		const ESatLure L = (ESatLure)i;
		const FSatLureDef& D = FSatData::Lure(L);
		const FSatRect Q(R.X + Pw * ((i - 1) % 2), Top + Ph * ((i - 1) / 2), Pw - 14.f, Ph - 12.f);
		const bool bThis = G->Run.Lure == i;
		U.Box(Q, Paper, 16.f, bThis ? Sea : Sand, bThis ? 3.f : 1.5f);
		const FString Icon = D.Class >= 0 ? FString(FSatData::Class((ESatClass)D.Class).Id) : FString(TEXT("fx_luck"));
		const FLinearColor Col = D.Class >= 0 ? Srgb(FSatData::Class((ESatClass)D.Class).Colour) : Gold;
		U.Disc(FVector2f(Q.X + 54.f, Q.Cy()), 36.f, Ink);
		U.Icon(Icon, Q.X + 54.f, Q.Cy(), 44.f, Col);
		const float X = Q.X + 106.f;
		U.Text(D.Name, X, Q.Y + 28.f, ESatFont::SlabBold, 23.f, Ink);
		U.Fit(D.Desc, X, Q.Y + 55.f, Q.R() - 14.f - X, ESatFont::Medium, 18.f, Soft);
		const FSatPurse Cost = FSatRules::LureCost(G->Run, G->Stats, L);
		U.Icon(TEXT("clock"), X + 9.f, Q.B() - 32.f, 19.f, Soft);
		const float Tw = U.Text(SatFormat::Time(FSatRules::LureSeconds(G->Stats, L)), X + 24.f, Q.B() - 32.f, ESatFont::Bold, 18.f, Soft);
		U.Cost(Cost, X + 42.f + Tw, Q.B() - 32.f, 19.f, &G->Run.Purse, false);
		if (U.Button(SatId(TEXT("lure"), i), FSatRect(Q.R() - 122.f, Q.B() - 54.f, 108.f, 42.f), bThis ? TEXT("Add time") : TEXT("Hang it"), ESatButton::Sea, G->Run.Purse.Covers(Cost), FString(), 19.f)) Wish(ESatAsk::Lure, i);
	}
}

// ---------------------------------------------------------------- almanac

void SSatRoot::PanelAlmanac(FSatCanvas& U, const FSatRect& R)
{
	static const TCHAR* const Tabs[3] = { TEXT("Things"), TEXT("Feats"), TEXT("Sectors") };
	for (int32 i = 0; i < 3; ++i)
	{
		const uint32 Id = SatId(TEXT("almtab"), i);
		const FSatRect Q(R.X + 118.f * i, R.Y, 110.f, 38.f);
		if (U.Zone(Id, Q)) { AlmanacTab = i; U.Sound(TEXT("ui_click"), 0.4f); }
		const float K = U.Warm(HashCombine(Id, 3u), AlmanacTab == i, 18.f), H = U.Warm(Id, U.Hot(Id));
		U.Box(Q, Mix(Mix(Paper, Sand, H), Ink, K), 19.f);
		U.Text(Tabs[i], Q.Cx(), Q.Cy(), ESatFont::Bold, 19.f, Mix(Ink, Cream, K), 1);
	}
	const FSatMeta& M = G->Meta;
	const float Top = R.Y + 56.f;

	if (AlmanacTab == 0)
	{
		int32 Found = 0;
		for (int32 i = 0; i < SatNumSpecies; ++i) if (M.CaughtTotal(i) > 0) ++Found;
		U.Text(FString::Printf(TEXT("%d of %d found.  All of it together: loot +%.0f%%"), Found, SatNumSpecies, (G->Stats.AllGains - 1.0) * 100.0), R.R(), R.Y + 19.f, ESatFont::Semi, 19.f, Soft, 2);
		const float Cell = FMath::Min(102.f, (R.B() - Top) / 6.f);
		int32 At[SatNumClasses] = {};
		for (int32 i = 0; i < SatNumSpecies; ++i)
		{
			const FSatSpeciesDef& D = FSatData::Species(i);
			const int32 Cl = (int32)D.Class;
			const FSatRect Q(R.X + 44.f + Cell * At[Cl]++, Top + Cell * Cl, Cell - 8.f, Cell - 8.f);
			const uint32 Id = SatId(TEXT("species"), i);
			const bool bKnown = M.CaughtTotal(i) > 0;
			if (U.Zone(Id, Q)) { AlmanacPick = i; U.Sound(TEXT("ui_click"), 0.4f); }
			if (U.Hot(Id)) AlmanacPick = i;
			const float H = U.Warm(Id, AlmanacPick == i);
			const bool bGold = M.CaughtCount(i, 1) > 0, bCos = M.CaughtCount(i, 2) > 0;
			U.Box(Q, Mix(bKnown ? Hex(0x2B4353) : Sand, bKnown ? Hex(0x3C6172) : Tan, H), 13.f, bCos ? Violet : bGold ? Gold : Mix(None, Ink, H), bCos || bGold ? 3.f : 2.f);
			U.Picture(FString(TEXT("sky_")) + D.Id, Q.Inset(5.f - 3.f * H), bKnown ? White : FLinearColor(0.10f, 0.10f, 0.12f, 0.42f));
			if (bKnown) U.Stars(M.Stars(i), 5, Q.Cx(), Q.B() - 9.f, 11.f, Gold, Hex(0x57707E), 1);
		}
		for (int32 c = 0; c < SatNumClasses; ++c) U.Icon(FSatData::Class((ESatClass)c).Id, R.X + 18.f, Top + Cell * (c + 0.46f), 31.f, OnPaper(FSatData::Class((ESatClass)c).Colour));

		// the page about one of them
		const float X = R.X + 44.f + Cell * 7.f + 16.f;
		const FSatRect P(X, Top, R.R() - X, R.B() - Top);
		U.Box(P, Paper, 18.f, Sand, 1.6f);
		// opens at the last thing that landed
		if (AlmanacPick < 0) { AlmanacPick = M.CaughtTotal(Card.Species) > 0 ? Card.Species : 0; for (int32 s = 0; s < SatNumSpecies && M.CaughtTotal(AlmanacPick) == 0; ++s) if (M.CaughtTotal(s) > 0) AlmanacPick = s; }
		const int32 i = FMath::Clamp(AlmanacPick, 0, SatNumSpecies - 1);
		const FSatSpeciesDef& D = FSatData::Species(i);
		const bool bKnown = M.CaughtTotal(i) > 0;
		const FVector2f O(P.Cx(), P.Y + 116.f);
		U.Disc(O, 94.f, Hex(0x2B4353), Ink, 3.f);
		U.Picture(FString(TEXT("sky_")) + D.Id, FSatRect::Mid(O.X, O.Y, 184.f, 184.f), bKnown ? White : FLinearColor(0.02f, 0.03f, 0.05f, 0.85f));
		U.Fit(bKnown ? D.Name : TEXT("Not caught yet"), O.X, P.Y + 236.f, P.W - 30.f, ESatFont::Head, 26.f, Ink, 1);
		const float Bh = U.Wrap(bKnown ? FString(D.Blurb) : FString::Printf(TEXT("Something made of %s. Turns up from %s on."), *FString(FSatData::Class(D.Class).Name).ToLower(), *Kilo(FMath::Max(0, D.Band * 5 - 1))), FSatRect(P.X + 20.f, P.Y + 256.f, P.W - 40.f, 90.f), ESatFont::Italic, 19.f, Soft, 1, 1.25f);
		float Y = P.Y + 280.f + Bh;
		if (bKnown)
		{
			U.Stars(M.Stars(i), 5, O.X, Y, 25.f, GoldDark, Sand, 1);
			Y += 34.f;
			const int32 St = M.Stars(i);
			auto Entry = [&](const FString& A, const FString& B, const FLinearColor& Col) { U.Text(A, P.X + 20.f, Y, ESatFont::Medium, 18.f, Soft); U.Fit(B, P.R() - 20.f, Y, P.W - 130.f, ESatFont::Bold, 18.f, Col, 2); Y += 27.f; };
			Entry(TEXT("Caught"), St < 5 ? FString::Printf(TEXT("%d, next star at %d"), M.CaughtTotal(i), FSatMeta::StarAt[St]) : FString::Printf(TEXT("%d"), M.CaughtTotal(i)), Ink);
			Entry(TEXT("Golden"), M.CaughtCount(i, 1) ? FString::Printf(TEXT("%d, loot +3%%"), M.CaughtCount(i, 1)) : FString(TEXT("not yet")), M.CaughtCount(i, 1) ? GoldDark : Faint);
			Entry(TEXT("Cosmic"), M.CaughtCount(i, 2) ? FString::Printf(TEXT("%d, loot +8%%"), M.CaughtCount(i, 2)) : FString(TEXT("not yet")), M.CaughtCount(i, 2) ? VioletDark : Faint);
			U.Wrap(KindText(D.Kind), FSatRect(P.X + 20.f, Y - 4.f, P.W - 40.f, 50.f), ESatFont::Bold, 18.f, SeaDark, 0, 1.2f);
		}
		return;
	}
	if (AlmanacTab == 1)
	{
		int32 Done = 0;
		for (int32 i = 0; i < SatNumFeats; ++i) Done += M.Feats >> i & 1u;
		U.Text(FString::Printf(TEXT("%d of %d done. Each one: loot +1%%, for ever"), Done, SatNumFeats), R.R(), R.Y + 19.f, ESatFont::Semi, 19.f, Soft, 2);
		const float Pw = (R.W + 12.f) / 3.f, Ph = (R.B() - Top + 8.f) / 10.f;
		for (int32 i = 0; i < SatNumFeats; ++i)
		{
			const FSatFeatDef& D = FSatData::Feat(i);
			const bool bDone = M.Feats >> i & 1u;
			const FSatRect Q(R.X + Pw * (i / 10), Top + Ph * (i % 10), Pw - 12.f, Ph - 8.f);
			U.Box(Q, bDone ? Ink : Paper, 12.f, bDone ? None : Sand, bDone ? 0.f : 1.4f);
			U.Icon(bDone ? TEXT("check") : TEXT("star_empty"), Q.X + 26.f, Q.Cy(), 24.f, bDone ? Gold : Tan);
			U.Fit(D.Name, Q.X + 50.f, Q.Y + Q.H * 0.32f, Pw - 116.f, ESatFont::SlabBold, 19.f, bDone ? Cream : Ink);
			U.Fit(D.Desc, Q.X + 50.f, Q.Y + Q.H * 0.70f, Pw - 116.f, ESatFont::Medium, 16.f, bDone ? Sand : Soft);
			U.Icon(TEXT("pearl"), Q.R() - 42.f, Q.Cy(), 19.f, bDone ? Hex(0xC9B0E8) : VioletDark);
			U.Text(FString::FromInt(D.Pearls), Q.R() - 14.f, Q.Cy(), ESatFont::Bold, 18.f, bDone ? Cream : Ink, 2);
		}
		return;
	}
	const float Ph = (R.B() - Top + 10.f) / SatNumSectors;
	U.Text(TEXT("Land the Whopper of one sector to open the next"), R.R(), R.Y + 19.f, ESatFont::Semi, 19.f, Soft, 2);
	for (int32 i = 0; i < SatNumSectors; ++i)
	{
		const FSatSectorDef& D = FSatData::Sector(i);
		const bool bOpen = M.SectorOpen(i), bHere = G->Run.Sector == i, bWon = M.WhopperCount(i) > 0;
		const FSatRect Q(R.X, Top + Ph * i, R.W, Ph - 10.f);
		U.Box(Q, bOpen ? Paper : Fade(Paper, 0.5f), 16.f, bHere ? Coral : Sand, bHere ? 3.f : 1.5f);
		U.Disc(FVector2f(Q.X + 64.f, Q.Cy()), Q.H * 0.42f, Srgb(D.Palette.Mid), Srgb(D.Palette.Low), 5.f);
		U.Text(FString::FromInt(i + 1), Q.X + 64.f, Q.Cy(), ESatFont::Head, 30.f, Cream, 1);
		const float X = Q.X + 132.f;
		const float Nw = U.Text(D.Name, X, Q.Y + 28.f, ESatFont::Head, 24.f, bOpen ? Ink : Fade(Ink, 0.5f));
		if (bHere) U.Text(TEXT("you are here"), X + Nw + 14.f, Q.Y + 29.f, ESatFont::Bold, 17.f, CoralDark);
		U.Fit(bOpen ? D.Blurb : TEXT("Nobody has told you about this place yet."), X, Q.Y + 57.f, R.W - 440.f, ESatFont::Italic, 18.f, Soft);
		if (bOpen) U.Fit(D.Rule, X, Q.Y + 84.f, R.W - 440.f, ESatFont::Bold, 18.f, SeaDark);
		const FSatRect P = FSatRect::Mid(Q.R() - 66.f, Q.Cy(), Q.H - 14.f, Q.H - 14.f);
		U.Disc(FVector2f(P.Cx(), P.Cy()), P.W * 0.48f, Hex(0x2B4353));
		U.Picture(FString(TEXT("whopper_")) + D.WhopperId, P, bWon ? White : FLinearColor(0.01f, 0.02f, 0.03f, 0.8f));
		U.Fit(bWon ? D.WhopperName : TEXT("?"), P.X - 18.f, Q.Cy() - 12.f, 150.f, ESatFont::SlabBold, 21.f, Ink, 2);
		U.Text(bWon ? FString::Printf(TEXT("landed %d %s"), M.WhopperCount(i), M.WhopperCount(i) == 1 ? TEXT("time") : TEXT("times")) : FString(TEXT("still out there")), P.X - 18.f, Q.Cy() + 14.f, ESatFont::Medium, 17.f, Soft, 2);
	}
}

// ---------------------------------------------------------------- crew

void SSatRoot::PanelCrew(FSatCanvas& U, const FSatRect& R)
{
	const float Lw = 640.f;
	Section(U, FString::Printf(TEXT("On this planet: %d of %d"), G->Crew(), SatMaxPlayers), R.X, R.Y + 16.f, Lw);
	float Y = R.Y + 42.f;
	for (int32 s = 0; s < SatMaxPlayers; ++s)
	{
		const ASatPlayerState* P = G->PlayerInSlot(s);
		const FSatRect Q(R.X, Y, Lw, 58.f);
		const FLinearColor Col = Srgb(ASatPlayerState::SlotColour(s));
		if (!P)
		{
			U.Box(Q, Fade(Paper, 0.45f), 14.f, Sand, 1.4f);
			U.Disc(FVector2f(Q.X + 32.f, Q.Cy()), 16.f, None, Tan, 2.f);
			U.Text(TEXT("Free seat"), Q.X + 62.f, Q.Cy(), ESatFont::Slab, 19.f, Faint);
			Y += 66.f;
			continue;
		}
		U.Box(Q, Paper, 14.f, P == Me ? Col : Sand, P == Me ? 2.6f : 1.4f);
		U.Disc(FVector2f(Q.X + 32.f, Q.Cy()), 21.f, Col, Ink, 2.f);
		U.Icon(FSatData::Trade(P->TradeKind()).Id, Q.X + 32.f, Q.Cy(), 27.f, Night);
		U.Fit(P->GetPlayerName(), Q.X + 64.f, Q.Y + 20.f, 200.f, ESatFont::SlabBold, 21.f, Ink);
		U.Text(FSatData::Trade(P->TradeKind()).Name, Q.X + 64.f, Q.Y + 42.f, ESatFont::Medium, 16.f, Soft);
		auto Stat = [&](float X, const TCHAR* Icon, int32 V, const TCHAR* Name) { U.Icon(Icon, X, Q.Cy(), 21.f, Soft); U.Text(SatFormat::Number(V), X + 16.f, Q.Cy(), ESatFont::Bold, 19.f, Ink); const FSatRect Z(X - 14.f, Q.Y, 78.f, Q.H); if (Z.Has(Touch.Mouse)) Tip(Name, TEXT("")); };
		Stat(Q.X + 296.f, TEXT("up_hook"), P->Catches, TEXT("Things brought down"));
		Stat(Q.X + 380.f, TEXT("up_line"), P->Fulls, TEXT("Full lines"));
		Stat(Q.X + 460.f, TEXT("crown"), P->Best, TEXT("Biggest haul"));
		if (Host() && P != Me)
		{
			const uint32 Id = SatId(TEXT("kick"), s);
			if (U.Round(Id, Q.R() - 32.f, Q.Cy(), 16.f, TEXT("exit"), ESatButton::Paper, true, 18.f)) Wish(ESatAsk::Kick, s);
			if (U.Hot(Id)) Tip(TEXT("Send home"), TEXT("Removes this player from your planet."));
		}
		else Stat(Q.X + 552.f, TEXT("warning"), P->Squashed, TEXT("Times flattened"));
		Y += 66.f;
	}

	// how friends get here
	if (const USatOnline* O = USatOnline::Get(C))
	{
		const FString Code = Host() ? O->JoinText() : G->JoinCode;
		const bool bCode = Code.Len() == 9 && !Code.Contains(TEXT("."));
		const FSatRect Q(R.X, Y + 4.f, Lw, 74.f);
		U.Box(Q, Ink, 16.f);
		if (!Code.IsEmpty())
		{
			U.Text(bCode ? TEXT("Join code for Steam") : Host() ? TEXT("Your address on the local network") : TEXT("Address of this planet"), Q.X + 20.f, Q.Y + 23.f, ESatFont::Medium, 17.f, Sand);
			U.Fit(Code, Q.X + 20.f, Q.Y + 49.f, 420.f, ESatFont::Extra, 27.f, Gold);
			if (U.Button(SatId(TEXT("copycode")), FSatRect(Q.R() - 136.f, Q.Y + 15.f, 120.f, 44.f), TEXT("Copy"), ESatButton::Sea, true, TEXT("copy"), 19.f)) { FPlatformApplicationMisc::ClipboardCopy(*Code); Toast(TEXT("Copied. Send it to your friends"), TEXT("copy"), Sea); }
		}
		else
		{
			U.Text(TEXT("You are alone here"), Q.X + 20.f, Q.Y + 25.f, ESatFont::SlabBold, 21.f, Cream);
			U.Text(TEXT("Open it and up to three friends can land"), Q.X + 20.f, Q.Y + 51.f, ESatFont::Medium, 17.f, Sand);
			USatOnline* On = USatOnline::Get(C);
			const bool bSteam = O->SteamReady();
			const uint32 A = SatId(TEXT("openlan")), B = SatId(TEXT("opensteam"));
			if (U.Button(A, FSatRect(Q.R() - 156.f, Q.Y + 15.f, 140.f, 44.f), TEXT("Network"), ESatButton::Sea, true, TEXT("lan"), 19.f)) Do([On]() { On->OpenNow(ESatLink::Direct); });
			if (U.Hot(A)) Tip(TEXT("Open on the network"), TEXT("Friends on the same network, or who know your address, can land."));
			if (bSteam && U.Button(B, FSatRect(Q.R() - 306.f, Q.Y + 15.f, 140.f, 44.f), TEXT("Steam"), ESatButton::Gold, true, TEXT("globe"), 19.f)) Do([On]() { On->OpenNow(ESatLink::Steam); });
			if (bSteam && U.Hot(B)) Tip(TEXT("Open over Steam"), TEXT("You get a code to send to friends anywhere. Steam will show that you are playing Spacewar."));
		}
		Y += 86.f;
	}

	Y += 26.f;
	Section(U, TEXT("Your trade"), R.X, Y, Lw, TEXT("Change it whenever you like"));
	Y += 24.f;
	const float Tw = (Lw + 12.f) / 2.f, Th = FMath::Max(112.f, (R.B() - Y + 10.f) / 2.f);
	for (int32 t = 0; t < SatNumTrades; ++t)
	{
		const FSatTradeDef& D = FSatData::Trade((ESatTrade)t);
		const FSatRect Q(R.X + Tw * (t % 2), Y + Th * (t / 2), Tw - 12.f, Th - 10.f);
		const uint32 Id = SatId(TEXT("trade"), t);
		const bool bMine = Me && Me->Trade == t;
		if (U.Zone(Id, Q) && !bMine) { Wish(ESatAsk::Trade, t); USatSettings::Get()->Trade = t; USatSettings::Get()->Store(); U.Sound(TEXT("ui_click"), 0.5f); }
		const float H = U.Warm(Id, U.Hot(Id));
		U.Box(Q, bMine ? Ink : Mix(Paper, Sand, H * 0.6f), 16.f, bMine ? Gold : Sand, bMine ? 3.f : 1.5f);
		U.Icon(D.Id, Q.X + 38.f, Q.Y + 38.f, 46.f, bMine ? Gold : Mix(Ink, Coral, H));
		U.Text(D.Name, Q.X + 72.f, Q.Y + 24.f, ESatFont::SlabBold, 22.f, bMine ? Cream : Ink);
		U.Text(D.Ability, Q.X + 72.f, Q.Y + 48.f, ESatFont::Bold, 17.f, bMine ? Gold : CoralDark);
		U.Wrap(D.Desc, FSatRect(Q.X + 18.f, Q.Y + 68.f, Q.W - 34.f, 60.f), ESatFont::Medium, 16.f, bMine ? Sand : Soft, 0, 1.2f);
		if (U.Hot(Id)) Tip(FString::Printf(TEXT("%s (%s)"), D.Ability, *KeyText(ESatKey::Ability)), FString::Printf(TEXT("%s Again after %.0f s."), D.AbilityDesc, D.Cooldown * G->Stats[ESatStat::Cooldown]));
	}

	// ---- hats
	const float X = R.X + Lw + 30.f, W = R.R() - X;
	Section(U, TEXT("Hats"), X, R.Y + 16.f, W, TEXT("Pearls come from contracts and feats"));
	const float Top = R.Y + 42.f;
	const int32 Cols = 3;
	const float Cw = (W + 10.f) / Cols, Ch = (R.B() - Top + 10.f) / 5.f;
	for (int32 h = 0; h < SatNumHats; ++h)
	{
		const FSatHatDef& D = FSatData::Hat(h);
		const FSatRect Q(X + Cw * (h % Cols), Top + Ch * (h / Cols), Cw - 10.f, Ch - 10.f);
		const uint32 Id = SatId(TEXT("hat"), h);
		const bool bOwn = G->Meta.Hats >> h & 1u, bOn = Me && Me->Hat == h, bCan = bOwn || (D.Pearls > 0 && G->Meta.Pearls >= D.Pearls);
		if (U.Zone(Id, Q, bCan) && !bOn) { Wish(ESatAsk::Hat, h); USatSettings::Get()->Hat = h; USatSettings::Get()->Store(); U.Sound(TEXT("ui_click"), 0.5f); }
		const float H = U.Warm(Id, Q.Has(Touch.Mouse));
		U.Box(Q, bOn ? Ink : Mix(Paper, Sand, H * 0.6f), 14.f, bOn ? Gold : Sand, bOn ? 3.f : 1.4f);
		const float Pic = FMath::Min(Q.W, Q.H - 26.f);
		U.Picture(FString(TEXT("hat_")) + D.Id, FSatRect::Mid(Q.Cx(), Q.Y + 5.f + Pic * 0.5f, Pic * (0.94f + 0.08f * H), Pic * (0.94f + 0.08f * H)), bOwn ? White : bCan ? Fade(White, 0.85f) : FLinearColor(0.12f, 0.12f, 0.14f, 0.5f));
		if (bOn) U.Text(TEXT("Wearing"), Q.Cx(), Q.B() - 16.f, ESatFont::Bold, 16.f, Gold, 1);
		else if (bOwn) U.Fit(D.Name, Q.Cx(), Q.B() - 16.f, Q.W - 12.f, ESatFont::Semi, 16.f, Ink, 1);
		else if (D.Pearls > 0) { const float Nw = U.Text(FString::FromInt(D.Pearls), Q.Cx() + 9.f, Q.B() - 16.f, ESatFont::Bold, 17.f, bCan ? Ink : Faint, 1); U.Icon(TEXT("pearl"), Q.Cx() - 5.f - Nw * 0.5f, Q.B() - 16.f, 16.f, bCan ? VioletDark : Faint); }
		else U.Icon(TEXT("lock"), Q.Cx(), Q.B() - 17.f, 17.f, Faint);
		if (Q.Has(Touch.Mouse)) Tip(D.Name, D.Blurb);
	}
}
