// Title screen, worlds, joining, settings, help, the escape menu, and what comes after a supernova.
#include "UI/SatUi.h"

#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "Core/SatSave.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "HAL/PlatformMisc.h"
#include "Misc/DateTime.h"
#include "Net/SatOnline.h"
#include "View/SatShot.h"

using namespace SatInk;

namespace
{
	const TCHAR* const PlanetNames[] = { TEXT("Dumpling"), TEXT("Gerald"), TEXT("Lentil"), TEXT("Crumb"), TEXT("Marble"), TEXT("Biscuit"), TEXT("Pickle"), TEXT("Button"), TEXT("Nugget"), TEXT("Turnip"), TEXT("Pebble"), TEXT("Olive"), TEXT("Truffle"), TEXT("Barnacle"), TEXT("Gumdrop"), TEXT("Meatball"), TEXT("Doorknob"), TEXT("Radish"), TEXT("Gravel"), TEXT("Small Fry") };
	FString RandomPlanet() { return PlanetNames[FMath::RandRange(0, (int32)UE_ARRAY_COUNT(PlanetNames) - 1)]; }
	FLinearColor Srgb(const FColor& C) { return FLinearColor::FromSRGBColor(C); }

	void Globe(FSatCanvas& U, const FVector2f& O, float R, int32 Sector)
	{
		const FSatPalette& P = FSatData::Sector(Sector).Palette;
		U.Disc(O, R, Mix(Srgb(P.Mid), Night, 0.42f));
		U.Disc(O, R * 0.93f, Srgb(P.Mid));
		U.Disc(O + FVector2f(-R * 0.22f, -R * 0.25f), R * 0.55f, Mix(Srgb(P.Mid), Srgb(P.High), 0.6f));
		U.Disc(O + FVector2f(R * 0.34f, R * 0.30f), R * 0.16f, Srgb(P.Crater));
		U.Disc(O + FVector2f(-R * 0.42f, R * 0.40f), R * 0.10f, Srgb(P.Crater));
	}
}

void SSatRoot::ReadSlots()
{
	bSlotsRead = true;
	for (int32 i = 0; i < SatSave::NumSlots; ++i)
	{
		FSlotInfo& S = Slots[i];
		S = FSlotInfo();
		FSatWorldFile F;
		if (!SatSave::Exists(i) || !SatSave::Load(i, F)) continue;
		S.bUsed = true;
		S.Name = F.Name; S.Sector = F.Run.Sector; S.Mass = F.Run.Mass; S.Seconds = F.Meta.Seconds; S.Novas = F.Meta.Novas; S.Stars = FMath::CountBits64(F.Run.Chart); S.Stamp = F.Stamp;
	}
}

// ---------------------------------------------------------------- title

void SSatRoot::Logo(FSatCanvas& U, float X, float Y, float Size)
{
	const float Bob = FMath::Sin(Clock * 0.9f) * 3.f;
	auto Word = [&](const FString& S, float Wx, float Wy, float Px, const FLinearColor& Face, const FLinearColor& Under)
	{
		U.Text(S, Wx + Px * 0.035f, Wy + Px * 0.085f, ESatFont::Title, Px, Under, 0, Px * 0.07f, Night);
		return U.Text(S, Wx, Wy, ESatFont::Title, Px, Face, 0, Px * 0.07f, Night);
	};
	const float W1 = Word(TEXT("HOOK, LINE"), X, Y + Bob, Size, Cream, Hex(0xB59B6E));
	const float Aw = Word(TEXT("&"), X, Y + Size * 1.08f + Bob, Size * 0.86f, Coral, CoralDark);
	const float Sx = X + Aw + Size * 0.22f;
	const float Sw = Word(TEXT("SATURN"), Sx, Y + Size * 1.08f + Bob, Size, Gold, GoldDark);
	// a line from the last letter, with something on it
	const FVector2f From(X + W1 + Size * 0.12f, Y - Size * 0.30f + Bob), To(Sx + Sw + Size * 0.42f, Y + Size * (1.26f + 0.05f * FMath::Sin(Clock * 1.3f)));
	TArray<FVector2f> P;
	for (int32 i = 0; i <= 18; ++i) { const float T = i / 18.f; P.Add(FMath::Lerp(From, To, T) + FVector2f(FMath::Sin(T * UE_PI) * Size * 0.32f, 0.f)); }
	U.Path(P, Night, Size * 0.075f);
	U.Path(P, Cream, Size * 0.032f);
	U.Icon(TEXT("up_hook"), To.X, To.Y + Size * 0.13f, Size * 0.42f, Cream, FMath::Sin(Clock * 1.3f) * 9.f);
}

void SSatRoot::Title(FSatCanvas& U)
{
	USatOnline* O = USatOnline::Get(C);
	const float X = 104.f;
	if (!bSlotsRead) ReadSlots();
	// ink runs in from the left so that words stay readable
	U.Gradient(FSatRect(0, 0, 900.f, U.Size.Y), Hex(0x070F18, 0.80f), Hex(0x070F18, 0.f), false);
	const bool bMain = Page == ESatPage::Main;
	const float K = FMath::InterpEaseOut(0.f, 1.f, PageIn, 3.f);
	const float Small = 330.f / (U.Width(TEXT("HOOK, LINE"), ESatFont::Title, 100.f) / 100.f + 0.5f);
	// a large interface on a small screen leaves less height: everything moves up and closer together
	const float Tight = FMath::Clamp((1040.f - U.Size.Y) / 160.f, 0.f, 1.f), Up = 96.f * Tight;
	Logo(U, X, bMain ? 168.f - Up * 0.6f : 312.f - Up, bMain ? 112.f : Small);
	if (bMain) U.Text(TEXT("A game about fishing for planets, for one to four"), X + 4.f, 392.f - Up * 0.8f, ESatFont::Italic, 27.f, Sand, 0, 1.4f);

	// the menu on the left
	struct FItem { const TCHAR* Name; const TCHAR* Icon; ESatPage To; };
	static const FItem Items[] = { { TEXT("Play"), TEXT("play"), ESatPage::Worlds }, { TEXT("Join friends"), TEXT("tab_crew"), ESatPage::Join }, { TEXT("Settings"), TEXT("settings"), ESatPage::Settings }, { TEXT("How to play"), TEXT("help"), ESatPage::Help }, { TEXT("Credits"), TEXT("info"), ESatPage::Credits } };
	float Y = 452.f - Up;           // the same on every page: a click must not land on something else
	for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Items); ++i)
	{
		const uint32 Id = SatId(TEXT("title"), i);
		const bool bThis = Page == Items[i].To || (Page == ESatPage::Host && Items[i].To == ESatPage::Worlds);
		const FSatRect R(X, Y, 316.f, 64.f - 4.f * Tight);
		if (U.Zone(Id, R)) { const ESatPage To = Items[i].To; Do([this, To]() { SetPage(To); }); U.Sound(TEXT("ui_click"), 0.5f); }
		const float H = U.Warm(Id, U.Hot(Id) || bThis);
		U.Box(FSatRect(R.X, R.Y + 5.f, R.W, R.H - 5.f), Mix(Hex(0x0A1620, 0.85f), i == 0 ? CoralDark : GoldDark, i == 0 ? 1.f : H), 15.f);
		U.Box(FSatRect(R.X, R.Y - 2.f * H, R.W, R.H - 5.f), Mix(i == 0 ? Coral : Hex(0x21404F, 0.94f), i == 0 ? Hex(0xF2705C) : Gold, H), 15.f);
		const FLinearColor Ink2 = i == 0 ? Cream : Mix(Cream, Night, H);
		U.Icon(Items[i].Icon, R.X + 36.f, R.Cy() - 2.f - 2.f * H, 31.f, Ink2);
		U.Text(Items[i].Name, R.X + 66.f + 5.f * H, R.Cy() - 3.f - 2.f * H, ESatFont::Head, 25.f, Ink2);
		Y += 74.f - 7.f * Tight;
	}
	if (U.Button(SatId(TEXT("quit")), FSatRect(X, Y + 6.f, 150.f, 44.f), TEXT("Quit"), ESatButton::Ghost, true, TEXT("exit"), 19.f)) Do([]() { FPlatformMisc::RequestExit(false); });

	// who are you
	const float Ny = U.Size.Y - 92.f;
	U.Text(TEXT("Your name"), X, Ny - 16.f, ESatFont::Semi, 18.f, Sand, 0, 1.f);
	if (TextField(U, SatId(TEXT("name")), FSatRect(X, Ny, 316.f, 48.f), NameText, TEXT("Angler"), 18, true) || (Field != SatId(TEXT("name")) && NameText != USatSettings::Get()->Name)) { USatSettings::Get()->Name = NameText; USatSettings::Get()->Store(); }
	U.Text(TEXT("2.0.1"), U.Size.X - 26.f, U.Size.Y - 22.f, ESatFont::Medium, 16.f, Fade(Cream, 0.5f), 2);

	// pages
	if (!bMain)
	{
		U.Alpha = K;
		const float W = FMath::Min(1180.f, U.Size.X - X - 316.f - 40.f - 50.f), H = FMath::Min(860.f, U.Size.Y - 120.f);
		const FSatRect R(X + 316.f + 46.f + (1.f - K) * 40.f, U.Size.Y * 0.5f - H * 0.5f, W, H);
		U.Card(R, 24.f);
		static const TCHAR* const Heads[] = { TEXT(""), TEXT("Your planets"), TEXT("Who is coming?"), TEXT("Join friends"), TEXT("Settings"), TEXT("How to play"), TEXT("Credits") };
		U.Text(Heads[(int32)Page], R.X + 34.f, R.Y + 48.f, ESatFont::Head, 36.f, Ink);
		if (U.Round(SatId(TEXT("closepage")), R.R() - 46.f, R.Y + 48.f, 19.f, TEXT("close"), ESatButton::Paper, true, 19.f)) Do([this]() { SetPage(ESatPage::Main); });
		const FSatRect In(R.X + 34.f, R.Y + 90.f, R.W - 68.f, R.H - 122.f);
		switch (Page)
		{
		case ESatPage::Worlds: PageWorlds(U, In); break;
		case ESatPage::Host: PageHost(U, In); break;
		case ESatPage::Join: PageJoin(U, In); break;
		case ESatPage::Settings: PageSettings(U, In); break;
		case ESatPage::Help: PageHelp(U, In); break;
		case ESatPage::Credits: PageCredits(U, In); break;
		default: break;
		}
		U.Alpha = 1.f;
	}

	// what happened to the last game
	if (O && !O->TitleNotice().IsEmpty())
	{
		const FString& Said = O->TitleNotice();
		U.Alpha = FMath::Clamp((14.f - O->TitleNoticeAge()) * 2.f, 0.f, 1.f);
		const float Tw = FMath::Min(900.f, U.Width(Said, ESatFont::Bold, 21.f));
		const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, 48.f, Tw + 80.f, 52.f);
		U.Box(R, Hex(0x102230, 0.96f), 26.f, Coral, 2.4f);
		U.Icon(TEXT("info"), R.X + 30.f, R.Cy(), 25.f, Coral);
		U.Fit(Said, R.X + 54.f, R.Cy(), 900.f, ESatFont::Bold, 21.f, Cream);
		U.Alpha = 1.f;
	}

	// connecting
	if (O && O->Busy())
	{
		U.Modal();
		U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), Hex(0x050C12, 0.72f));
		const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 560.f, 260.f);
		U.Card(R, 24.f, true);
		U.Icon(TEXT("con_shepherd"), R.Cx(), R.Y + 74.f, 70.f, Gold, FMath::Sin(Clock * 2.4f) * 14.f);
		U.Fit(O->BusyText(), R.Cx(), R.Y + 142.f, 500.f, ESatFont::Head, 26.f, Cream, 1);
		if (U.Button(SatId(TEXT("cancel")), FSatRect::Mid(R.Cx(), R.B() - 48.f, 170.f, 48.f), TEXT("Cancel"), ESatButton::Dark, true, FString(), 20.f)) Do([O]() { O->Cancel(); });
	}
}

void SSatRoot::PageWorlds(FSatCanvas& U, const FSatRect& R)
{
	const float H = FMath::Min(216.f, (R.H - 40.f) / 3.f);
	for (int32 i = 0; i < 3; ++i)
	{
		const FSlotInfo& S = Slots[i];
		const FSatRect Q(R.X, R.Y + (H + 16.f) * i, R.W, H);
		const uint32 Id = SatId(TEXT("slot"), i);
		const float Hv = U.Warm(Id, Q.Has(Touch.Mouse));
		U.Box(Q, Paper, 20.f, Mix(Sand, Coral, Hv), 1.6f + 1.4f * Hv);
		if (!S.bUsed)
		{
			U.Arc(FVector2f(Q.X + 110.f, Q.Cy()), 60.f, Clock * 12.f, Clock * 12.f + 310.f, Tan, 3.f);
			U.Icon(TEXT("plus"), Q.X + 110.f, Q.Cy(), 44.f, Tan);
			U.Text(TEXT("An empty orbit"), Q.X + 210.f, Q.Cy() - 26.f, ESatFont::Head, 28.f, Ink);
			U.Text(TEXT("Start with a pebble the weight of a small car."), Q.X + 210.f, Q.Cy() + 8.f, ESatFont::Slab, 20.f, Soft);
			if (U.Button(SatId(TEXT("new"), i), FSatRect(Q.R() - 210.f, Q.Cy() - 32.f, 184.f, 60.f), TEXT("New planet"), ESatButton::Coral, true, FString(), 23.f)) { WorldPick = i; WorldText = RandomPlanet(); Do([this]() { SetPage(ESatPage::Host); }); }
			continue;
		}
		Globe(U, FVector2f(Q.X + 110.f, Q.Cy()), 66.f, S.Sector);
		const float X = Q.X + 210.f;
		U.Fit(S.Name, X, Q.Y + 46.f, 420.f, ESatFont::Head, 31.f, Ink);
		U.Text(FString::Printf(TEXT("%s, heavier than %s"), *SatFormat::Mass(S.Mass), FSatData::Ranks()[FSatData::RankOf(S.Mass)].Name), X, Q.Y + 82.f, ESatFont::Bold, 20.f, SeaDark);
		U.Text(FString::Printf(TEXT("%s   %s played"), FSatData::Sector(S.Sector).Name, *SatFormat::Time(S.Seconds)), X, Q.Y + 112.f, ESatFont::Medium, 19.f, Soft);
		FString Last = TEXT("");
		if (S.Stamp > 0) { const FTimespan T = FDateTime::UtcNow() - FDateTime::FromUnixTimestamp(S.Stamp); Last = T.GetTotalMinutes() < 2 ? FString(TEXT("Last visit: just now")) : T.GetTotalHours() < 1 ? FString::Printf(TEXT("Last visit: %d minutes ago"), (int32)T.GetTotalMinutes()) : T.GetTotalDays() < 1 ? FString::Printf(TEXT("Last visit: %d h ago"), (int32)T.GetTotalHours()) : FString::Printf(TEXT("Last visit: %d days ago"), FMath::Max(1, (int32)T.GetTotalDays())); }
		if (S.Novas) Last += FString::Printf(TEXT("%s%d %s"), Last.IsEmpty() ? TEXT("") : TEXT("   "), S.Novas, S.Novas == 1 ? TEXT("supernova") : TEXT("supernovas"));
		U.Text(Last, X, Q.Y + 140.f, ESatFont::Medium, 18.f, Faint);
		if (WorldDelete == i)
		{
			U.Text(TEXT("Delete this planet?"), Q.R() - 26.f, Q.Cy() - 38.f, ESatFont::SlabBold, 21.f, CoralDark, 2);
			if (U.Button(SatId(TEXT("delyes"), i), FSatRect(Q.R() - 226.f, Q.Cy() - 14.f, 96.f, 48.f), TEXT("Delete"), ESatButton::Coral, true, FString(), 19.f)) Do([this, i]() { SatSave::Remove(i); WorldDelete = -1; bSlotsRead = false; });
			if (U.Button(SatId(TEXT("delno"), i), FSatRect(Q.R() - 122.f, Q.Cy() - 14.f, 96.f, 48.f), TEXT("Keep it"), ESatButton::Sea, true, FString(), 19.f)) WorldDelete = -1;
			continue;
		}
		if (U.Button(SatId(TEXT("play"), i), FSatRect(Q.R() - 210.f, Q.Cy() - 32.f, 184.f, 60.f), TEXT("Land here"), ESatButton::Coral, true, FString(), 23.f)) { WorldPick = i; WorldText = S.Name; Do([this]() { SetPage(ESatPage::Host); }); }
		if (U.Round(SatId(TEXT("del"), i), Q.R() - 32.f, Q.Y + 30.f, 16.f, TEXT("trash"), ESatButton::Paper, true, 18.f)) WorldDelete = i;
	}
}

void SSatRoot::PageHost(FSatCanvas& U, const FSatRect& R)
{
	USatOnline* O = USatOnline::Get(C);
	const int32 Pick = FMath::Clamp(WorldPick, 0, 2);
	const FSlotInfo& S = Slots[Pick];
	Globe(U, FVector2f(R.X + 46.f, R.Y + 40.f), 40.f, S.bUsed ? S.Sector : 0);
	U.Text(TEXT("The planet is called"), R.X + 108.f, R.Y + 14.f, ESatFont::Semi, 18.f, Soft);
	TextField(U, SatId(TEXT("world")), FSatRect(R.X + 108.f, R.Y + 30.f, 380.f, 48.f), WorldText, TEXT("Little planet"), 22);
	if (U.Round(SatId(TEXT("dice")), R.X + 518.f, R.Y + 54.f, 20.f, TEXT("refresh"), ESatButton::Paper, true, 21.f)) WorldText = RandomPlanet();

	struct FWay { const TCHAR* Head; const TCHAR* Icon; FString Body; ESatLink Link; bool bOn; };
	const bool bSteam = O && O->SteamReady();
	const FWay Ways[3] = {
		{ TEXT("Just me"), TEXT("up_rod"), TEXT("Nobody can join. You can open the planet to friends later, on the Crew page."), ESatLink::Solo, true },
		{ TEXT("Friends over Steam"), TEXT("invite"), bSteam ? FString(TEXT("Up to three friends join with a code. No router settings needed. Your Steam friends will see you playing Spacewar, the name Steam gives to test games.")) : FString(TEXT("Start Steam first, then come back to this page.")), ESatLink::Steam, bSteam },
		{ TEXT("Local network or address"), TEXT("lan"), TEXT("For friends in the same house, or over the internet when port 24777 (UDP) reaches this computer."), ESatLink::Direct, true } };
	const float Top = R.Y + 112.f, H = FMath::Min(180.f, (R.B() - Top - 28.f) / 3.f);
	for (int32 i = 0; i < 3; ++i)
	{
		const FWay& W = Ways[i];
		const FSatRect Q(R.X, Top + (H + 14.f) * i, R.W, H);
		const uint32 Id = SatId(TEXT("way"), i);
		const bool bGo = U.Zone(Id, Q, W.bOn);
		const float Hv = U.Warm(Id, U.Hot(Id));
		U.Box(Q, W.bOn ? Mix(Paper, Sand, 0.35f * Hv) : Fade(Paper, 0.5f), 20.f, Mix(Sand, Coral, Hv), 1.6f + 1.6f * Hv);
		U.Disc(FVector2f(Q.X + 78.f, Q.Cy()), 46.f + 2.f * Hv, W.bOn ? Mix(Ink, Coral, Hv) : Sand);
		U.Icon(W.Icon, Q.X + 78.f, Q.Cy(), 54.f, W.bOn ? Cream : Fade(Ink, 0.3f));
		const float X = Q.X + 154.f;
		const float Bh = U.Wrap(W.Body, FSatRect(X, 0, R.W - 270.f, 0), ESatFont::Slab, 20.f, Soft, 0, 1.28f, false);
		const float Y = Q.Cy() - (38.f + Bh) * 0.5f;
		U.Text(W.Head, X, Y + 16.f, ESatFont::Head, 28.f, W.bOn ? Ink : Fade(Ink, 0.5f));
		U.Wrap(W.Body, FSatRect(X, Y + 38.f, R.W - 270.f, Bh), ESatFont::Slab, 20.f, Soft, 0, 1.28f);
		if (W.bOn) U.Icon(TEXT("arrow_right"), Q.R() - 52.f + 6.f * Hv, Q.Cy(), 34.f, Mix(Tan, Coral, Hv));
		if (bGo && O)
		{
			U.Sound(TEXT("buy_big"), 0.5f);
			const FString Name = WorldText;
			const ESatLink Link = W.Link;
			Do([O, Pick, Name, Link]() { O->Play(Pick, Name, Link); });
		}
	}
}

void SSatRoot::PageJoin(FSatCanvas& U, const FSatRect& R)
{
	USatOnline* O = USatOnline::Get(C);
	if (!O) return;
	Section(U, TEXT("With a code or an address"), R.X, R.Y + 12.f, R.W);
	const bool bEnter = TextField(U, SatId(TEXT("join")), FSatRect(R.X, R.Y + 40.f, R.W - 190.f, 56.f), JoinText, TEXT("Join code from a friend, or an address such as 192.168.1.20"), 64);
	const bool bGo = U.Button(SatId(TEXT("joingo")), FSatRect(R.R() - 172.f, R.Y + 39.f, 172.f, 58.f), TEXT("Join"), ESatButton::Coral, JoinText.TrimStartAndEnd().Len() > 2, TEXT("play"), 24.f);
	if ((bEnter || bGo) && JoinText.TrimStartAndEnd().Len() > 2) { const FString T = JoinText; Do([O, T]() { O->Join(T); }); }
	U.Wrap(O->SteamReady() ? TEXT("Steam is running, so codes work. While you play, your Steam friends will see Spacewar, the name for test games.") : TEXT("Codes need Steam. Start Steam and open this page again, or use an address."), FSatRect(R.X, R.Y + 106.f, R.W, 30.f), ESatFont::Medium, 18.f, O->SteamReady() ? SeaDark : Soft);

	float Y = R.Y + 168.f;
	Section(U, TEXT("In the same house"), R.X, Y, R.W - 60.f);
	if (U.Round(SatId(TEXT("lanagain")), R.R() - 22.f, Y, 18.f, TEXT("refresh"), ESatButton::Paper, true, 20.f) || !O->Searched()) Do([O]() { O->FindLan(); });
	Y += 26.f;
	const TArray<FSatLanGame>& L = O->Lan();
	if (!L.Num())
	{
		U.Box(FSatRect(R.X, Y, R.W, 76.f), Fade(Paper, 0.6f), 16.f, Sand, 1.4f);
		U.Text(O->Searching() ? TEXT("Listening for other planets...") : TEXT("No open planet on this network right now."), R.X + 24.f, Y + 38.f, ESatFont::Slab, 20.f, Soft);
		Y += 92.f;
	}
	for (int32 i = 0; i < FMath::Min(L.Num(), 4); ++i)
	{
		const FSatLanGame& M = L[i];
		const FSatRect Q(R.X, Y, R.W, 76.f);
		U.Box(Q, Paper, 16.f, Sand, 1.4f);
		Globe(U, FVector2f(Q.X + 42.f, Q.Cy()), 26.f, M.Sector);
		U.Fit(M.World, Q.X + 84.f, Q.Y + 26.f, 380.f, ESatFont::SlabBold, 23.f, Ink);
		U.Text(FString::Printf(TEXT("%s's planet, %s"), *M.Host, *SatFormat::Mass(M.Mass)), Q.X + 84.f, Q.Y + 52.f, ESatFont::Medium, 18.f, Soft);
		U.Text(FString::Printf(TEXT("%d of %d"), M.Players, SatMaxPlayers), Q.R() - 190.f, Q.Cy(), ESatFont::Bold, 20.f, Ink, 2);
		const FString A = M.Address;
		if (U.Button(SatId(TEXT("lan"), i), FSatRect(Q.R() - 166.f, Q.Y + 14.f, 146.f, 48.f), M.Players >= SatMaxPlayers ? TEXT("Full") : TEXT("Join"), ESatButton::Sea, M.Players < SatMaxPlayers, FString(), 21.f)) Do([O, A]() { O->Join(A); });
		Y += 86.f;
	}
	const TArray<FString>& Rec = USatSettings::Get()->Recent;
	if (Rec.Num() && Y < R.B() - 110.f)
	{
		Y += 12.f;
		Section(U, TEXT("Joined before"), R.X, Y, R.W);
		Y += 24.f;
		float X = R.X;
		for (int32 i = 0; i < FMath::Min(Rec.Num(), 5); ++i)
		{
			const float W = U.Width(Rec[i], ESatFont::Bold, 19.f) + 44.f;
			if (X + W > R.R()) break;
			const FString A = Rec[i];
			if (U.Button(SatId(TEXT("recent"), i), FSatRect(X, Y, W, 44.f), A, ESatButton::Paper, true, FString(), 19.f)) { JoinText = A; Do([O, A]() { O->Join(A); }); }
			X += W + 12.f;
		}
	}
}

void SSatRoot::PageCredits(FSatCanvas& U, const FSatRect& R)
{
	struct FPart { const TCHAR* Head; const TCHAR* Body; };
	static const FPart Parts[] = {
		{ TEXT("The game"), TEXT("Design, code, models, pictures, sounds and music were all made for this game with Claude Code. No assets were taken from other games or libraries.") },
		{ TEXT("Typefaces"), TEXT("Alfa Slab One, Bowlby One, Barlow Semi Condensed and Zilla Slab, all under the SIL Open Font License. The licence texts are in the game folder.") },
		{ TEXT("Engine"), TEXT("Hook, Line & Saturn uses Unreal\u00AE Engine. Unreal\u00AE is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal\u00AE Engine, Copyright 1998-2026, Epic Games, Inc. All rights reserved.") },
		{ TEXT("With apologies to"), TEXT("Pluto, Edmond Halley, Bertrand Russell and his teapot, and whoever lost that piano.") } };
	float Y = R.Y;
	for (const FPart& P : Parts)
	{
		U.Text(P.Head, R.X, Y + 14.f, ESatFont::SlabBold, 25.f, CoralDark);
		Y += 34.f + U.Wrap(P.Body, FSatRect(R.X, Y + 34.f, R.W - 60.f, 200.f), ESatFont::Slab, 21.f, Ink, 0, 1.36f) + 26.f;
	}
}

// ---------------------------------------------------------------- settings

void SSatRoot::PageSettings(FSatCanvas& U, const FSatRect& R)
{
	USatSettings* S = USatSettings::Get();
	static const TCHAR* const Tabs[4] = { TEXT("Game"), TEXT("Picture"), TEXT("Sound"), TEXT("Keys") };
	for (int32 i = 0; i < 4; ++i)
	{
		const uint32 Id = SatId(TEXT("settab"), i);
		const FSatRect Q(R.X + 118.f * i, R.Y, 110.f, 40.f);
		if (U.Zone(Id, Q)) { SettingsTab = i; U.Sound(TEXT("ui_click"), 0.4f); }
		const float K = U.Warm(HashCombine(Id, 3u), SettingsTab == i, 18.f), H = U.Warm(Id, U.Hot(Id));
		U.Box(Q, Mix(Mix(Paper, Sand, H), Ink, K), 20.f);
		U.Text(Tabs[i], Q.Cx(), Q.Cy(), ESatFont::Bold, 20.f, Mix(Ink, Cream, K), 1);
	}
	float Y = R.Y + 72.f;
	const float Cx = R.X + FMath::Min(420.f, R.W * 0.42f), Cw = FMath::Min(420.f, R.R() - Cx - 90.f);
	bool bSound = false, bVideo = false, bAny = false;
	auto Row = [&](const TCHAR* Name, const TCHAR* Note)
	{
		U.Text(Name, R.X, Y + 20.f, ESatFont::SlabBold, 22.f, Ink);
		if (Note[0]) U.Text(Note, R.X, Y + 43.f, ESatFont::Medium, 17.f, Soft);
		U.Box(FSatRect(R.X, Y + 62.f, R.W, 1.4f), Fade(Sand, 0.8f));
	};
	auto Slide = [&](const TCHAR* Name, const TCHAR* Note, float& V, float Min, float Max, const FString& Shown)
	{
		Row(Name, Note);
		const bool bCh = U.Slider(SatId(Name), FSatRect(Cx, Y + 14.f, Cw, 28.f), V, Min, Max);
		U.Text(Shown, Cx + Cw + 24.f, Y + 28.f, ESatFont::Bold, 20.f, Ink);
		Y += 70.f;
		bAny |= bCh;
		return bCh;
	};
	auto Flip = [&](const TCHAR* Name, const TCHAR* Note, bool& V)
	{
		Row(Name, Note);
		const bool bCh = U.Toggle(SatId(Name), FSatRect(Cx, Y + 12.f, 66.f, 34.f), V);
		if (bCh) { V = !V; bAny = true; }
		Y += 70.f;
		return bCh;
	};
	auto Pick = [&](const TCHAR* Name, const TCHAR* Note, int32 Now, const TArray<FString>& Names)
	{
		Row(Name, Note);
		const float W = FMath::Min(150.f, (R.R() - Cx) / Names.Num());
		int32 Out = -1;
		const FSatRect All(Cx, Y + 9.f, W * Names.Num(), 40.f);
		U.Box(All, Paper, 20.f, Sand, 1.6f);
		for (int32 i = 0; i < Names.Num(); ++i)
		{
			const uint32 Id = SatId(Name, i + 1);
			const FSatRect Q(All.X + W * i + 3.f, All.Y + 3.f, W - 6.f, All.H - 6.f);
			if (U.Zone(Id, Q)) { Out = i; U.Sound(TEXT("ui_click"), 0.4f); bAny = true; }
			const float K = U.Warm(HashCombine(Id, 3u), Now == i, 18.f), H = U.Warm(Id, U.Hot(Id));
			U.Box(Q, Mix(Fade(Sand, 0.6f * H), Ink, K), 17.f);
			U.Fit(Names[i], Q.Cx(), Q.Cy(), Q.W - 10.f, ESatFont::Bold, 18.f, Mix(Ink, Cream, K), 1);
		}
		Y += 70.f;
		return Out;
	};

	if (SettingsTab == 0)
	{
		Slide(TEXT("Mouse speed"), TEXT("Also for the right stick"), S->Mouse, 0.2f, 3.f, FString::Printf(TEXT("%.2f"), S->Mouse));
		Flip(TEXT("Up is down"), TEXT("Turns the vertical axis around"), S->bInvertY);
		if (Slide(TEXT("Field of view"), TEXT(""), S->Fov, 65.f, 110.f, FString::Printf(TEXT("%.0f"), S->Fov))) bSound = true;
		if (Slide(TEXT("Screen shake"), TEXT("When something big lands"), S->Shake, 0.f, 1.f, SatFormat::Percent(S->Shake))) bSound = true;
		static const float Scales[5] = { 0.8f, 0.9f, 1.f, 1.1f, 1.2f };
		int32 Now = 2;
		for (int32 i = 0; i < 5; ++i) if (FMath::Abs(S->UiScale - Scales[i]) < 0.04f) Now = i;
		const int32 N = Pick(TEXT("Interface size"), TEXT(""), Now, { TEXT("80%"), TEXT("90%"), TEXT("100%"), TEXT("110%"), TEXT("120%") });
		if (N >= 0) S->UiScale = Scales[N];
		Flip(TEXT("Hints"), TEXT("Short tips while you are new"), S->bHints);
		Flip(TEXT("Frame rate"), TEXT("Shown at the bottom of the screen"), S->bPerf);
	}
	else if (SettingsTab == 1)
	{
		int32 N = Pick(TEXT("Quality"), TEXT("High suits most gaming PCs"), S->Quality, { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Best") });
		if (N >= 0) { S->Quality = N; bVideo = true; }
		N = Pick(TEXT("Window"), TEXT(""), S->WindowMode, { TEXT("Full screen"), TEXT("Borderless"), TEXT("Window") });
		if (N >= 0) { S->WindowMode = N; bVideo = true; }
		if (Flip(TEXT("Vertical sync"), TEXT("No tearing, a little more delay"), S->bVsync)) bVideo = true;
		static const int32 Caps[6] = { 60, 90, 120, 144, 240, 0 };
		int32 Now = 5;
		for (int32 i = 0; i < 6; ++i) if (S->FrameCap == Caps[i]) Now = i;
		N = Pick(TEXT("Frame limit"), TEXT("Lower is quieter and cooler"), Now, { TEXT("60"), TEXT("90"), TEXT("120"), TEXT("144"), TEXT("240"), TEXT("None") });
		if (N >= 0) { S->FrameCap = Caps[N]; bVideo = true; }
	}
	else if (SettingsTab == 2)
	{
		if (Slide(TEXT("Everything"), TEXT(""), S->Master, 0.f, 1.f, SatFormat::Percent(S->Master))) bSound = true;
		if (Slide(TEXT("Effects"), TEXT(""), S->Effects, 0.f, 1.f, SatFormat::Percent(S->Effects))) bSound = true;
		if (Slide(TEXT("Music"), TEXT("Comes and goes, with long rests in between"), S->Music, 0.f, 1.f, SatFormat::Percent(S->Music))) bSound = true;
	}
	else
	{
		const int32 N = (int32)ESatKey::Num;
		const int32 Half = (N + 1) / 2;
		const float Pw = R.W / 2.f, Ph = FMath::Min(54.f, (R.B() - Y - 60.f) / Half);
		for (int32 i = 0; i < N; ++i)
		{
			const FSatRect Q(R.X + Pw * (i / Half), Y + Ph * (i % Half), Pw - 26.f, Ph - 8.f);
			U.Fit(USatSettings::KeyName((ESatKey)i), Q.X, Q.Cy(), Q.W - 170.f, ESatFont::Semi, 20.f, Ink);
			const bool bCatch = CaptureKey == i;
			const FKey Its = S->Key((ESatKey)i);
			const FString T = bCatch ? FString(TEXT("Press a key")) : Its == EKeys::ThumbMouseButton ? FString(TEXT("Mouse 4")) : Its == EKeys::ThumbMouseButton2 ? FString(TEXT("Mouse 5")) : Its.GetDisplayName().ToString();
			if (U.Button(SatId(TEXT("key"), i), FSatRect(Q.R() - 160.f, Q.Y, 160.f, Q.H), T, bCatch ? ESatButton::Coral : ESatButton::Paper, true, FString(), 18.f)) Do([this, i]() { Field = 0; CaptureKey = i; Focus(true); });
		}
		if (U.Button(SatId(TEXT("resetkeys")), FSatRect(R.X, R.B() - 44.f, 220.f, 44.f), TEXT("Back to the defaults"), ESatButton::Paper, true, TEXT("refresh"), 18.f)) { S->ResetKeys(); S->Store(); }
		U.Text(TEXT("Escape cancels. A gamepad works too, without any setup."), R.R(), R.B() - 22.f, ESatFont::Medium, 17.f, Soft, 2);
	}
	if (bSound || bAny) S->Apply(false);
	if (bVideo) Do([S]() { S->Apply(true); S->Store(); });
	else if (bAny && !Touch.bHeldDown) S->Store();
}

void SSatRoot::PageHelp(FSatCanvas& U, const FSatRect& R)
{
	struct FPart { const TCHAR* Icon; const TCHAR* Head; FString Body; };
	const FPart Parts[8] = {
		{ TEXT("up_hook"), TEXT("Swing"), FString::Printf(TEXT("Hold %s: the harpoon grabs what you aim at. Keep holding and look around: your haul is a wrecking ball, and what it knocks loose comes along."), *KeyText(ESatKey::Reel)) },
		{ TEXT("fx_pull"), TEXT("Slam"), TEXT("Let go and everything comes down at once. Each thing makes all the others worth more. A full line pays extra, more than full pays better still, but the line tears.") },
		{ TEXT("mass"), TEXT("Grow"), TEXT("What lands makes the planet heavier, and heavier planets draw bigger things. Whip a haul into the ground for up to 30% more. Fill the bar at the top for a feeding frenzy.") },
		{ TEXT("up_rod"), TEXT("Buy"), FString::Printf(TEXT("Keys %s to %s buy upgrades while you play. %s opens everything else. The star chart changes how you fish: explosions, boomerangs, lightning, moons."), *KeyText(ESatKey::Buy1), *KeyText(ESatKey::Buy7), *KeyText(ESatKey::Workshop)) },
		{ TEXT("tab_build"), TEXT("Build"), TEXT("Machines earn while you fish, and while you are away. Who stands next to whom matters. Every slam shakes more out of them. Aim for the Crusher Bowl.") },
		{ TEXT("fx_zip"), TEXT("Get around"), TEXT("Click on the ground, a machine or a moon and the hook pulls you there. Click on a friend and see what happens.") },
		{ TEXT("fx_team"), TEXT("Together"), TEXT("Slam at the same time for a bonus. Crash two hauls together for a shock wave. Everything you earn belongs to everybody. Each trade has its own ability.") },
		{ TEXT("fx_supernova"), TEXT("The end, and again"), TEXT("Call the Whopper when you are heavy enough. Landing it sets off a supernova: the planet is gone, but Stardust makes the next one far stronger.") } };
	const float Pw = (R.W + 18.f) / 2.f, Ph = (R.H + 14.f) / 4.f;
	for (int32 i = 0; i < 8; ++i)
	{
		const FSatRect Q(R.X + Pw * (i % 2), R.Y + Ph * (i / 2), Pw - 18.f, Ph - 14.f);
		U.Box(Q, Paper, 18.f, Sand, 1.5f);
		U.Disc(FVector2f(Q.X + 50.f, Q.Y + 50.f), 33.f, Ink);
		U.Icon(Parts[i].Icon, Q.X + 50.f, Q.Y + 50.f, 40.f, Gold);
		U.Text(Parts[i].Head, Q.X + 98.f, Q.Y + 30.f, ESatFont::Head, 24.f, Ink);
		U.Wrap(Parts[i].Body, FSatRect(Q.X + 98.f, Q.Y + 50.f, Q.W - 116.f, Q.H - 60.f), ESatFont::Medium, 18.5f, Soft, 0, 1.24f);
	}
}

// ---------------------------------------------------------------- escape

void SSatRoot::Menu(FSatCanvas& U)
{
	const float K = FMath::InterpEaseOut(0.f, 1.f, PanelIn, 3.f);
	if (U.Zone(SatId(TEXT("outside")), FSatRect(0, 0, U.Size.X, U.Size.Y))) Do([this]() { Close(); });
	if (Panel == ESatPanel::Settings || Panel == ESatPanel::Help)
	{
		const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f + (1.f - K) * 30.f, 1180.f, FMath::Min(860.f, U.Size.Y - 60.f));
		U.Zone(SatId(TEXT("inside")), R);
		U.Card(R, 24.f);
		U.Text(Panel == ESatPanel::Settings ? TEXT("Settings") : TEXT("How to play"), R.X + 34.f, R.Y + 48.f, ESatFont::Head, 36.f, Ink);
		if (U.Round(SatId(TEXT("closepage")), R.R() - 46.f, R.Y + 48.f, 19.f, TEXT("close"), ESatButton::Paper, true, 19.f)) Do([this]() { Back(); });
		const FSatRect In(R.X + 34.f, R.Y + 90.f, R.W - 68.f, R.H - 122.f);
		if (Panel == ESatPanel::Settings) PageSettings(U, In); else PageHelp(U, In);
		return;
	}
	const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f + (1.f - K) * 30.f, 440.f, 590.f);
	U.Zone(SatId(TEXT("inside")), R);
	U.Card(R, 24.f);
	U.Fit(G->WorldName.IsEmpty() ? FString(TEXT("Little planet")) : G->WorldName, R.Cx(), R.Y + 54.f, R.W - 60.f, ESatFont::Head, 34.f, Ink, 1);
	U.Text(FString::Printf(TEXT("%s, %s played"), FSatData::Sector(G->Run.Sector).Name, *SatFormat::Time(G->Meta.Seconds)), R.Cx(), R.Y + 88.f, ESatFont::Italic, 20.f, Soft, 1);
	float Y = R.Y + 122.f;
	auto Item = [&](const TCHAR* Name, const TCHAR* Icon, ESatButton St) { const bool b = U.Button(SatId(TEXT("menu"), (int32)(Y - R.Y)), FSatRect(R.X + 36.f, Y, R.W - 72.f, 58.f), Name, St, true, Icon, 23.f); Y += 70.f; return b; };
	if (Item(TEXT("Back to the planet"), TEXT("play"), ESatButton::Coral)) Do([this]() { Close(); });
	if (Item(TEXT("Crew and invites"), TEXT("tab_crew"), ESatButton::Paper)) Do([this]() { Open(ESatPanel::Crew); });
	if (Item(TEXT("Settings"), TEXT("settings"), ESatButton::Paper)) Do([this]() { Open(ESatPanel::Settings); });
	if (Item(TEXT("How to play"), TEXT("help"), ESatButton::Paper)) Do([this]() { Open(ESatPanel::Help); });
	const TWeakObjectPtr<ASatPlayerController> P = Pc;
	if (Item(Host() ? TEXT("Save and leave") : TEXT("Leave the planet"), TEXT("exit"), ESatButton::Paper)) Do([P]() { if (P.IsValid()) P->Leave(); });
	if (Item(TEXT("Quit to desktop"), TEXT("close"), ESatButton::Paper)) Do([]() { FPlatformMisc::RequestExit(false); });
	if (Host() && G->Crew() > 1) U.Text(TEXT("You are the host: everybody leaves with you."), R.Cx(), R.B() - 26.f, ESatFont::Medium, 17.f, CoralDark, 1);
	else U.Text(TEXT("The planet keeps turning while this is open."), R.Cx(), R.B() - 26.f, ESatFont::Medium, 17.f, Soft, 1);
}

// ---------------------------------------------------------------- after a supernova

/** A Whopper comes down: black bars and one line of text */
void SSatRoot::FallScreen(FSatCanvas& U)
{
	const float T = (float)(G->FallAge() - SatNova::FallCut);
	if (Panel < ESatPanel::Num) Panel = ESatPanel::None;
	const float H = 92.f * FMath::Clamp(0.3f + T * 2.f, 0.f, 1.f);
	U.Box(FSatRect(0, 0, U.Size.X, H), Hex(0x000000));
	U.Box(FSatRect(0, U.Size.Y - H, U.Size.X, H + 1.f), Hex(0x000000));
	U.Alpha = FMath::Clamp(T * 2.f, 0.f, 1.f) * FMath::Clamp(((float)(SatNova::Fall - SatNova::FallCut) - T) * 3.f, 0.f, 1.f);
	U.Text(FString::Printf(TEXT("%s is coming down"), FSatData::Sector(G->Run.Sector).WhopperName), U.Size.X * 0.5f, U.Size.Y - 170.f, ESatFont::Head, 42.f, Cream, 1, 2.f);
	U.Alpha = 1.f;
}

void SSatRoot::NovaScreen(FSatCanvas& U)
{
	const FSatNova& N = G->Nova;
	const float T = (float)(G->Now() - N.Start);
	const bool bLast = N.bWhopper && N.Sector == SatNumSectors - 1;
	static double SeenStart = -1.0;
	static int32 StepNow = 0;
	if (SeenStart != N.Start) { SeenStart = N.Start; StepNow = 0; NovaPick = -1; Panel = ESatPanel::None; }

	// black bars, then white
	const float Start = (float)SatNova::Summary;
	const float Bars = (N.bWhopper ? 1.f : FMath::Clamp(T * 1.2f, 0.f, 1.f)) * FMath::Clamp((Start + 0.6f - T) * 1.5f, 0.f, 1.f);
	if (Bars > 0.f) { U.Box(FSatRect(0, 0, U.Size.X, 92.f * Bars), Hex(0x000000)); U.Box(FSatRect(0, U.Size.Y - 92.f * Bars, U.Size.X, 92.f * Bars + 1.f), Hex(0x000000)); }
	if (T < 5.f)
	{
		U.Alpha = FMath::Clamp(T - 0.6f, 0.f, 1.f) * FMath::Clamp((4.6f - T) * 2.f, 0.f, 1.f);
		U.Text(bLast ? TEXT("Hook. Line. Saturn.") : N.bWhopper ? FString::Printf(TEXT("%s was a bit much"), FSatData::Sector(N.Sector).WhopperName) : FString(TEXT("Let it go")), U.Size.X * 0.5f, U.Size.Y - 170.f, ESatFont::Head, 42.f, Cream, 1, 3.f);
		U.Alpha = 1.f;
	}
	const float White0 = FMath::Clamp((T - 4.80f) * 6.f, 0.f, 1.f) * FMath::Clamp((6.0f - T) * 1.25f, 0.f, 1.f);
	if (White0 > 0.f) U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), Hex(0xFFF6E0, White0));
	if (T < Start) return;

	const float In = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp((T - Start) * 1.4f, 0.f, 1.f), 3.f);
	U.Alpha = In;
	if (StepNow == 0)
	{
		const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f + (1.f - In) * 40.f, 780.f, 690.f);
		U.Card(R, 28.f, true);
		U.Icon(TEXT("fx_supernova"), R.Cx(), R.Y + 74.f, 92.f, Gold, Clock * 10.f);
		U.Text(bLast ? TEXT("You landed Saturn") : TEXT("Supernova"), R.Cx(), R.Y + 152.f, ESatFont::Title, 50.f, Gold, 1, 2.f);
		const FString Sub = bLast ? FString(TEXT("It was the last thing on the list. It is very quiet out here now, and there is still some line left.")) : N.bWhopper ? FString::Printf(TEXT("%s is part of you now, and you are part of everything else."), FSatData::Sector(N.Sector).WhopperName) : FString(TEXT("It was a good planet. The next one will be better."));
		U.Wrap(Sub, FSatRect(R.X + 80.f, R.Y + 186.f, R.W - 160.f, 70.f), ESatFont::Italic, 22.f, Sand, 1, 1.3f);
		const float C0 = FMath::Clamp((T - Start - 0.8f) * 0.8f, 0.f, 1.f);
		const float Ease = 1.f - FMath::Pow(1.f - C0, 3.f);
		float Y = R.Y + 292.f;
		auto Entry = [&](const TCHAR* Icon, const TCHAR* Name, const FString& V) { U.Icon(Icon, R.X + 128.f, Y, 26.f, Brass); U.Text(Name, R.X + 158.f, Y, ESatFont::Slab, 22.f, Cream); U.Text(V, R.R() - 118.f, Y, ESatFont::Bold, 24.f, Cream, 2); U.Box(FSatRect(R.X + 112.f, Y + 21.f, R.W - 224.f, 1.4f), Fade(Brass, 0.3f)); Y += 45.f; };
		Entry(TEXT("mass"), TEXT("Weight at the end"), SatFormat::Mass(FMath::Pow(10.0, FMath::LogX(10.0, FMath::Max(N.Mass, 1.0)) * Ease)));
		Entry(TEXT("clock"), TEXT("Time on this planet"), SatFormat::Time(N.Seconds * Ease));
		Entry(TEXT("up_hook"), TEXT("Things brought down"), FString::FromInt(FMath::RoundToInt32(N.Catches * Ease)));
		Entry(TEXT("crown"), TEXT("Biggest haul"), FString::FromInt(FMath::RoundToInt32(N.BestHaul * Ease)));
		const float C1 = FMath::Clamp((T - Start - 1.8f) * 0.7f, 0.f, 1.f);
		const FString D = TEXT("+") + SatFormat::Number(FMath::RoundToDouble(N.Dust * (1.f - FMath::Pow(1.f - C1, 3.f))));
		const float Dw = U.Width(D, ESatFont::Head, 56.f);
		U.Icon(TEXT("stardust"), R.Cx() - Dw * 0.5f - 30.f, Y + 46.f, 58.f, Violet, FMath::Sin(Clock) * 8.f);
		U.Text(D, R.Cx() - Dw * 0.5f + 12.f, Y + 46.f, ESatFont::Head, 56.f, Cream);
		U.Text(N.bFirst ? TEXT("Stardust, with a bonus for the first time") : TEXT("Stardust"), R.Cx(), Y + 88.f, ESatFont::Semi, 20.f, Violet, 1);
		if (U.Button(SatId(TEXT("novanext")), FSatRect::Mid(R.Cx(), R.B() - 56.f, 330.f, 62.f), TEXT("Spend it"), ESatButton::Gold, T > Start + 1.2f, TEXT("tab_nebula"), 25.f)) StepNow = 1;
		U.Alpha = 1.f;
		return;
	}

	// spend Stardust, then choose where to go
	const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, FMath::Min(1600.f, U.Size.X - 50.f), FMath::Min(1010.f, U.Size.Y - 40.f));
	U.Card(R, 24.f, true);
	U.Text(TEXT("What stays with you"), R.X + 36.f, R.Y + 46.f, ESatFont::Head, 34.f, Cream);
	const float W = U.Text(SatFormat::Number(U.Roll(SatId(TEXT("dust")), G->Meta.Stardust)), R.R() - 40.f, R.Y + 46.f, ESatFont::Bold, 29.f, Cream, 2);
	U.Icon(TEXT("stardust"), R.R() - 40.f - W - 24.f, R.Y + 46.f, 33.f, Violet);
	PanelNebula(U, FSatRect(R.X + 30.f, R.Y + 82.f, R.W - 60.f, R.H - 82.f - 190.f));

	const float Sy = R.B() - 172.f;
	if (NovaPick < 0) NovaPick = FMath::Min<int32>(N.Sector + (N.bWhopper ? 1 : 0), SatNumSectors - 1);
	U.Text(TEXT("Next sector"), R.X + 36.f, Sy + 8.f, ESatFont::SlabBold, 22.f, Sand);
	const float Bw = 250.f, Pw = (R.W - 72.f - Bw - 20.f) / SatNumSectors;
	for (int32 i = 0; i < SatNumSectors; ++i)
	{
		const FSatSectorDef& D = FSatData::Sector(i);
		const bool bOpen = G->Meta.SectorOpen(i), bPick = NovaPick == i;
		const FSatRect Q(R.X + 36.f + Pw * i, Sy + 28.f, Pw - 12.f, 118.f);
		const uint32 Id = SatId(TEXT("sector"), i);
		if (U.Zone(Id, Q, bOpen && Host())) { NovaPick = i; U.Sound(TEXT("ui_click"), 0.5f); }
		const float H = U.Warm(Id, U.Hot(Id));
		U.Box(Q, bPick ? Slate : Mix(Deep, Slate, 0.5f * H), 16.f, bPick ? Gold : Hex(0x9FC3CF, 0.25f + 0.3f * H), bPick ? 3.f : 1.5f);
		if (bOpen) Globe(U, FVector2f(Q.X + 40.f, Q.Y + 42.f), 26.f, i); else U.Icon(TEXT("lock"), Q.X + 40.f, Q.Y + 42.f, 27.f, Hex(0x5F7D8B));
		U.Fit(bOpen ? D.Name : TEXT("Unknown"), Q.X + 76.f, Q.Y + 31.f, Q.W - 86.f, ESatFont::SlabBold, 20.f, bOpen ? Cream : Hex(0x7F9BA8));
		U.Fit(bOpen ? FString(D.WhopperName) : FString(TEXT("land the last one first")), Q.X + 76.f, Q.Y + 55.f, Q.W - 86.f, ESatFont::Medium, 16.f, bOpen ? Gold : Hex(0x5F7D8B));
		if (bOpen) U.Wrap(D.Rule, FSatRect(Q.X + 14.f, Q.Y + 72.f, Q.W - 28.f, 40.f), ESatFont::Medium, 15.f, Sand, 0, 1.18f);
	}
	const FSatRect Go(R.R() - 36.f - Bw, Sy + 44.f, Bw, 82.f);
	if (Host()) { if (U.Button(SatId(TEXT("novago")), Go, TEXT("New planet"), ESatButton::Coral, true, TEXT("play"), 28.f)) Wish(ESatAsk::Sector, NovaPick); }
	else U.Wrap(TEXT("The host picks the next sector"), FSatRect(Go.X, Go.Y + 16.f, Go.W, 60.f), ESatFont::Slab, 20.f, Sand, 1, 1.25f);
	U.Alpha = 1.f;
}

// ---------------------------------------------------------------- welcome back

void SSatRoot::AwayCard(FSatCanvas& U)
{
	const float In = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(AwayAge * 2.5f, 0.f, 1.f), 3.f);
	U.Alpha = In;
	U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), Hex(0x050C12, 0.45f));
	int32 Rows = AwayMass > 0.0 ? 1 : 0;
	for (double V : AwayGot.V) if (V > 0.0) ++Rows;
	const FSatRect R = FSatRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f + (1.f - In) * 40.f, 540.f, 300.f + 46.f * Rows);
	U.Card(R, 24.f);
	U.Icon(TEXT("fx_offline"), R.Cx(), R.Y + 62.f, 66.f, Coral);
	U.Text(TEXT("Welcome back"), R.Cx(), R.Y + 122.f, ESatFont::Head, 36.f, Ink, 1);
	U.Text(FString::Printf(TEXT("Your machines worked for %s without you."), *SatFormat::Time(AwaySeconds)), R.Cx(), R.Y + 158.f, ESatFont::Slab, 20.f, Soft, 1);
	float Y = R.Y + 204.f;
	const float Count = 1.f - FMath::Pow(1.f - FMath::Clamp((AwayAge - 0.3f) * 1.1f, 0.f, 1.f), 3.f);
	auto Entry = [&](const TCHAR* Icon, const FLinearColor& Col, const TCHAR* Name, const FString& V) { U.Icon(Icon, R.X + 112.f, Y, 28.f, Col); U.Text(Name, R.X + 142.f, Y, ESatFont::Slab, 22.f, Ink); U.Text(V, R.R() - 96.f, Y, ESatFont::Bold, 25.f, Ink, 2); Y += 46.f; };
	for (int32 i = 0; i < SatNumRes; ++i) if (AwayGot.V[i] > 0.0) Entry(FSatData::Res((ESatRes)i).Id, Mix(Srgb(FSatData::Res((ESatRes)i).Colour), Ink, 0.3f), FSatData::Res((ESatRes)i).Name, TEXT("+") + SatFormat::Number(AwayGot.V[i] * Count));
	if (AwayMass > 0.0) Entry(TEXT("mass"), Soft, TEXT("Mass"), TEXT("+") + SatFormat::Mass(AwayMass * Count));
	if (U.Button(SatId(TEXT("away")), FSatRect::Mid(R.Cx(), R.B() - 52.f, 220.f, 58.f), TEXT("Lovely"), ESatButton::Coral, true, FString(), 24.f)) Do([this]() { bAway = false; Sound(TEXT("buy_big"), 0.5f); if (Pc.IsValid()) Pc->RefreshCursor(); });
	U.Alpha = 1.f;
}
