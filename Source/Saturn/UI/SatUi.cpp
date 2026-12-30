#include "UI/SatUi.h"

#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Net/SatOnline.h"
#include "Saturn.h"
#include "View/SatAudio.h"
#include "View/SatShot.h"

void SSatRoot::Construct(const FArguments& A)
{
	Pc = A._Controller;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
	ForceVolatile(true);
	NameText = USatSettings::Get()->Name;
	if (USatOnline* O = USatOnline::Get(Pc.Get()))
	{
		// back from a join that went wrong: straight to that page, with what was typed
		const FString Again = O->TakeFailedJoin();
		if (!Again.IsEmpty()) { JoinText = Again; Page = ESatPage::Join; }
	}
}

SSatRoot::~SSatRoot()
{
	if (Bound.IsValid()) Bound->OnNews.RemoveAll(this);
	if (BoundSky.IsValid()) BoundSky->OnCatch.RemoveAll(this);
}

bool SSatRoot::Host() const { return C && C->GetNetMode() != NM_Client; }

bool SSatRoot::WantsMouse() const
{
	if (Panel != ESatPanel::None || bAway) return true;
	const ASatGameState* S = Pc.IsValid() ? ASatGameState::Get(Pc.Get()) : nullptr;
	return S && (!S->bPlaying || S->NovaAge() > SatNova::Summary - 0.1);
}

void SSatRoot::Sound(const TCHAR* Name, float Volume, float Pitch) const { if (USatAudio* A = USatAudio::Get(Pc.Get())) A->Ui(Name, Volume, Pitch); }

FString SSatRoot::KeyText(ESatKey K) const
{
	const FKey Key = USatSettings::Get()->Key(K);
	if (C && C->UsingPad())
	{
		switch (K)
		{
		case ESatKey::Reel: return TEXT("RT");
		case ESatKey::Cut: return TEXT("LT");
		case ESatKey::Jump: return TEXT("A");
		case ESatKey::Use: return TEXT("X");
		case ESatKey::Moor: return TEXT("Y");
		case ESatKey::Ability: return TEXT("LB");
		case ESatKey::Ping: return TEXT("RS");
		case ESatKey::Workshop: case ESatKey::Build: case ESatKey::Chart: return TEXT("View");
		default: break;
		}
	}
	if (Key == EKeys::LeftMouseButton) return TEXT("LMB");
	if (Key == EKeys::RightMouseButton) return TEXT("RMB");
	if (Key == EKeys::MiddleMouseButton) return TEXT("MMB");
	if (Key == EKeys::ThumbMouseButton) return TEXT("Mouse 4");
	if (Key == EKeys::ThumbMouseButton2) return TEXT("Mouse 5");
	if (Key == EKeys::SpaceBar) return TEXT("Space");
	return Key.GetDisplayName(false).ToString();
}

// ---------------------------------------------------------------- opening and closing

void SSatRoot::Open(ESatPanel P)
{
	if (P == ESatPanel::Num) P = ESatPanel::Workshop;
	if (Panel == P) return;
	if (Panel == ESatPanel::None) { PanelIn = 0.f; Sound(TEXT("ui_open"), 0.5f); }
	else Sound(TEXT("ui_hover"), 0.5f, 1.1f);
	Panel = P;
	if (P < ESatPanel::Num) LastTab = P;
	NovaAsk = 0.f;
	Touch.Clicked = Touch.Pending = Touch.Held = Touch.Hot = 0;
	Touch.Spots.Reset();
	if (FSlateApplication::IsInitialized() && LastGeo.GetLocalSize().X > 1.f) Touch.Mouse = FVector2f(LastGeo.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos())) / LastScale;
	if (Pc.IsValid()) Pc->RefreshCursor();
}

void SSatRoot::Close()
{
	if (Panel == ESatPanel::None) return;
	if (IsTyping()) StopTyping(false);
	Panel = ESatPanel::None;
	Sound(TEXT("ui_close"), 0.5f);
	if (Pc.IsValid()) Pc->RefreshCursor();
}

void SSatRoot::Step(int32 By)
{
	if (Panel >= ESatPanel::Num) return;
	const int32 N = (int32)ESatPanel::Num;
	int32 P = (int32)Panel;
	for (int32 i = 0; i < N; ++i) { P = (P + By + N) % N; if (PanelOpenYet((ESatPanel)P)) break; }
	Open((ESatPanel)P);
}

void SSatRoot::Back()
{
	const ASatGameState* S = Pc.IsValid() ? ASatGameState::Get(Pc.Get()) : nullptr;
	if (S && !S->bPlaying)
	{
		if (WorldDelete >= 0) { WorldDelete = -1; return; }
		if (USatOnline* O = USatOnline::Get(Pc.Get()); O && O->Busy()) { O->Cancel(); return; }
		if (Page != ESatPage::Main) { SetPage(Page == ESatPage::Host ? ESatPage::Worlds : ESatPage::Main); Sound(TEXT("ui_close"), 0.5f); }
		return;
	}
	if (bAway) { bAway = false; return; }
	if (Panel == ESatPanel::Settings || Panel == ESatPanel::Help) { USatSettings::Get()->Store(); Open(ESatPanel::Menu); }
	else if (IsPanelOpen()) Close();
	else Open(ESatPanel::Menu);
}

void SSatRoot::SetPage(ESatPage P)
{
	if (Page == ESatPage::Settings) USatSettings::Get()->Store();
	Page = P;
	PageIn = 0.f;
	WorldDelete = -1;
	bSlotsRead = false;
	if (P == ESatPage::Join) if (USatOnline* O = USatOnline::Get(Pc.Get())) O->FindLan();
}

void SSatRoot::Toast(const FString& Text, const TCHAR* Icon, const FLinearColor& Colour)
{
	Notes.RemoveAll([&Text](const FNote& N) { return N.Text == Text; });
	FNote N;
	N.Text = Text; N.Icon = Icon; N.Colour = Colour;
	Notes.Add(N);
	while (Notes.Num() > 2) Notes.RemoveAt(0);
}

void SSatRoot::AddChat(int32 Slot, const FString& Name, const FString& Text) { AddFeed(Text, TEXT(""), FLinearColor::FromSRGBColor(ASatPlayerState::SlotColour(Slot)), Slot, Name, 14.f); }

void SSatRoot::ShowAway(double Seconds, const FSatPurse& Got, double Mass)
{
	bAway = true;
	AwaySeconds = Seconds; AwayGot = Got; AwayMass = Mass; AwayAge = 0.f;
}

void SSatRoot::Banner(const FString& Head, const FString& Sub, const FString& Icon, const FLinearColor& Colour, float Life, const FString& Thumb)
{
	FBanner B;
	B.Head = Head; B.Sub = Sub; B.Icon = Icon; B.Colour = Colour; B.Life = Life; B.Thumb = Thumb;
	// "it is out there" is no news any more once it is on its way
	if (Icon == TEXT("fx_whopper")) Banners.RemoveAll([](const FBanner& Old) { return Old.Icon == TEXT("fx_whopper") && Old.Age <= 0.f; });
	Banners.Add(B);
	// a queue that never gets long
	while (Banners.Num() > 4) Banners.RemoveAt(1);
	if (Banners.Num() > 1) Banners[0].Life = FMath::Min(Banners[0].Life, Banners[0].Age + 1.6f);
}

void SSatRoot::AddFeed(const FString& Text, const FString& Icon, const FLinearColor& Colour, int32 Slot, const FString& Name, float Life)
{
	if (Slot < 0 && Feed.Num() && Feed.Last().Icon == Icon && Feed.Last().Slot < 0)
	{
		// buying the same thing again only changes the last line
		FString A, B;
		if (Text.Split(TEXT(" "), &A, nullptr, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && Feed.Last().Text.Split(TEXT(" "), &B, nullptr, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && A == B) { Feed.Last().Text = Text; Feed.Last().Age = FMath::Min(Feed.Last().Age, 0.4f); return; }
	}
	FFeed F;
	F.Text = Text; F.Icon = Icon; F.Colour = Colour; F.Slot = Slot; F.Name = Name; F.Life = Life;
	Feed.Add(F);
	while (Feed.Num() > 7) Feed.RemoveAt(0);
}

// ---------------------------------------------------------------- news

void SSatRoot::Bind()
{
	ASatGameState* S = Pc.IsValid() ? ASatGameState::Get(Pc.Get()) : nullptr;
	if (S != Bound.Get())
	{
		if (Bound.IsValid()) Bound->OnNews.RemoveAll(this);
		Bound = S;
		if (S) S->OnNews.AddSP(this, &SSatRoot::OnNews);
	}
	ASatSky* K = S ? S->Sky.Get() : nullptr;
	if (K != BoundSky.Get())
	{
		if (BoundSky.IsValid()) BoundSky->OnCatch.RemoveAll(this);
		BoundSky = K;
		if (K) K->OnCatch.AddSP(this, &SSatRoot::OnCatch);
	}
}

void SSatRoot::OnCatch(const FSatCatch& In)
{
	const ASatPlayerState* Mine = Pc.IsValid() ? Pc->GetPlayerState<ASatPlayerState>() : nullptr;
	// everybody's own hauls, and moons
	if (In.Flags & (FSatCatch::Giant | FSatCatch::Meteor)) return;
	if (!(In.Flags & FSatCatch::Moon) && Mine && In.Slot != Mine->Slot) return;
	Card = In;
	CardAge = 0.f;
	if (In.Variant) Sound(TEXT("golden_catch"), 0.7f);
	else if (In.Grade >= (uint8)ESatGrade::Full) Sound(TEXT("streak_up"), 0.5f, 1.f + 0.02f * FMath::Min(20.f, Bound.IsValid() ? Bound->Streak : 0.f));
}

void SSatRoot::OnNews(ESatNews Kind, const FString& Text, double Value)
{
	using namespace SatInk;
	const int32 V = (int32)Value;
	switch (Kind)
	{
	case ESatNews::Rank: Banner(FString::Printf(TEXT("Heavier than %s"), *Text), FString::Printf(TEXT("Your planet weighs %s"), *SatFormat::Mass(Value)), TEXT("crown"), Gold, 4.2f); Sound(TEXT("rank_up"), 0.7f); break;
	case ESatNews::Discovery:
	{
		const FSatSpeciesDef& S = FSatData::Species(V % 100);
		Banner(Text, S.Blurb, TEXT("tab_almanac"), V >= 200 ? Violet : V >= 100 ? Gold : Sea, 4.8f, FString(TEXT("sky_")) + S.Id);
		Sound(TEXT("discover"), 0.65f);
		break;
	}
	case ESatNews::Golden: Toast(Text, TEXT("fx_golden"), Gold); Sound(TEXT("golden"), 0.6f); break;
	case ESatNews::ContractNew: AddFeed(FString::Printf(TEXT("New contract: %s"), *Text), TEXT("tab_contracts"), Sand); Sound(TEXT("contract_new"), 0.5f); break;
	case ESatNews::ContractDone:
	{
		TArray<FString> P;
		Text.ParseIntoArray(P, TEXT("|"));
		const int32 Res = P.Num() > 1 ? FCString::Atoi(*P[1]) : 0, Pearls = P.Num() > 2 ? FCString::Atoi(*P[2]) : 1;
		Banner(TEXT("Contract done"), FString::Printf(TEXT("%s: %s %s and %d %s"), P.Num() ? *P[0] : TEXT(""), *SatFormat::Number(Value), FSatData::Res((ESatRes)Res).Name, Pearls, Pearls == 1 ? TEXT("Pearl") : TEXT("Pearls")), TEXT("tab_contracts"), Sea, 4.f);
		Sound(TEXT("contract_done"), 0.7f);
		break;
	}
	case ESatNews::Feat:
	{
		FString Desc;
		for (int32 i = 0; i < SatNumFeats; ++i) if (Text == FSatData::Feat(i).Name) Desc = FSatData::Feat(i).Desc;
		Banner(FString::Printf(TEXT("Feat: %s"), *Text), FString::Printf(TEXT("%s +%d %s"), *Desc, V, V == 1 ? TEXT("Pearl") : TEXT("Pearls")), TEXT("pearl"), Violet, 4.f);
		Sound(TEXT("milestone"), 0.55f);
		break;
	}
	case ESatNews::Bought:
	{
		const int32 What = V % 1000;
		const FString Icon = What >= 100 ? FString(TEXT("m_")) + FSatData::Machine((ESatMachine)(What - 100)).Id : FString(TEXT("up_")) + FSatData::Upgrade((ESatUpgrade)What).Id;
		if (V >= 1000) { Banner(Text, What >= 100 ? TEXT("25 more levels: output x1.1") : TEXT("25 more levels: swing power x1.5"), Icon, Coral, 3.4f); Sound(TEXT("milestone"), 0.7f); }
		else { AddFeed(Text, Icon, Cream); Sound(TEXT("buy"), 0.55f, FMath::FRandRange(0.96f, 1.05f)); }
		break;
	}
	case ESatNews::Built: AddFeed(Text, TEXT("tab_build"), Cream); Sound(TEXT("buy_big"), 0.6f); break;
	case ESatNews::Star: AddFeed(V >= 1000 ? Text : FString::Printf(TEXT("%s is lit"), *Text), V >= 1000 ? TEXT("tab_nebula") : TEXT("star"), V >= 1000 ? Violet : Gold); Sound(TEXT("node_light"), 0.65f); break;
	case ESatNews::Constellation: Banner(FString::Printf(TEXT("%s is complete"), *Text), TEXT("Click its last star to brighten it, as often as you like"), FSatData::Constellation(V / 8).Id, FLinearColor::FromSRGBColor(FSatData::Constellation(V / 8).Colour), 5.f); Sound(TEXT("milestone"), 0.8f); break;
	case ESatNews::Moon: Banner(TEXT("A new moon"), Text, TEXT("fx_moon"), Hex(0xB9C0F0), 4.2f); Sound(TEXT("moor"), 0.7f); break;
	case ESatNews::MoonDrop: AddFeed(Text, TEXT("fx_moon"), Hex(0xB9C0F0)); Sound(TEXT("moon_drop"), 0.6f); break;
	case ESatNews::Lure: AddFeed(FString::Printf(TEXT("%s hangs on the lighthouse"), *Text), TEXT("tab_lures"), Sea); Sound(TEXT("lure_on"), 0.6f); break;
	case ESatNews::ShowerEnd: AddFeed(V > 0 ? FString::Printf(TEXT("The shower is over. %d hit in flight"), V) : FString(TEXT("The shower is over")), TEXT("fx_shower"), Coral); break;
	case ESatNews::Event:
	{
		FString Head = Text, Sub;
		if (!Text.Split(TEXT("! "), &Head, &Sub)) Text.Split(TEXT(", "), &Head, &Sub);
		const TCHAR* const Icons[] = { TEXT("fx_shower"), TEXT("fx_shower"), TEXT("fx_whopper"), TEXT("star"), TEXT("fx_critter"), TEXT("warning"), TEXT("fx_golden"), TEXT("fx_speed") };
		Banner(Head + TEXT("!"), Sub, Icons[FMath::Clamp(V, 0, 7)], V == (int32)ESatEvent::Golden ? Gold : V == (int32)ESatEvent::Migration ? Good : Coral, 3.4f);
		Sound(TEXT("shower_warn"), 0.7f, V == (int32)ESatEvent::Shower ? 1.f : 1.2f);
		break;
	}
	case ESatNews::Frenzy: Banner(TEXT("Feeding frenzy!"), TEXT("Everything pays double, comes loose at once, and the line cannot tear"), TEXT("fx_critter"), Gold, 3.f); Sound(TEXT("frenzy"), 0.9f); break;
	case ESatNews::FrenzyEnd: Sound(TEXT("frenzy_end"), 0.6f); break;
	case ESatNews::Conkers: Banner(TEXT("Conkers!"), FString::Printf(TEXT("%s crashed their hauls together"), *Text), TEXT("fx_team"), Gold, 2.8f); break;
	case ESatNews::Giant:
		// one line for all that come down one after the other
		if (Feed.Num() && Feed.Last().Icon == TEXT("fx_whopper")) { FFeed& F = Feed.Last(); F.Text = FString::Printf(TEXT("%s is down. That makes %d"), *Text, ++F.Times); F.Age = FMath::Min(F.Age, 0.4f); }
		else AddFeed(FString::Printf(TEXT("%s is down"), *Text), TEXT("fx_whopper"), Gold);
		Sound(TEXT("milestone"), 0.6f);
		break;
	case ESatNews::Record: Banner(TEXT("Biggest haul yet"), Text, TEXT("crown"), Coral, 3.f); Sound(TEXT("rank_up"), 0.5f, 1.15f); break;
	case ESatNews::WhopperNear:
		if (V == 0)
		{
			const ASatGameState* Now = Bound.Get();
			if (Now && Now->Sky && Now->Sky->Whopper.Phase != ESatWhop::None) break;
			Banner(FString::Printf(TEXT("%s is out there"), *Text), TEXT("Your planet is heavy enough to call it. The button is in the Workshop"), TEXT("fx_whopper"), Coral, 7.f);
		}
		else Banner(Text, TEXT("Swing at its mooring posts when it is overhead"), TEXT("fx_whopper"), Coral, 5.f);
		Sound(TEXT("whopper_horn"), 0.8f);
		break;
	case ESatNews::WhopperCome: Banner(Text, TEXT("Break all its mooring posts before it gets bored"), TEXT("fx_whopper"), Coral, 5.f); Sound(TEXT("whopper_roar"), 0.7f); break;
	case ESatNews::WhopperAnchor: Banner(TEXT("A mooring post gave way"), Text, TEXT("fx_whopper"), Gold, 2.6f); break;
	case ESatNews::WhopperGone: Banner(FString::Printf(TEXT("%s got bored and left"), *Text), TEXT("Grow, buy more Rod, and call it again"), TEXT("fx_whopper"), Hex(0x9FB4C0), 5.f); break;
	case ESatNews::WhopperDown: Banner(FString::Printf(TEXT("%s is coming down!"), *Text), TEXT("Hold on to something"), TEXT("fx_whopper"), Gold, 5.f); break;
	case ESatNews::Joined: AddFeed(FString::Printf(TEXT("%s landed on the planet"), *Text), TEXT("tab_crew"), Sea); Sound(TEXT("join"), 0.6f); break;
	case ESatNews::Left: AddFeed(FString::Printf(TEXT("%s drifted off"), *Text), TEXT("exit"), Hex(0x9FB4C0)); Sound(TEXT("leave"), 0.6f); break;
	case ESatNews::Trade: AddFeed(Text, TEXT("fx_quality"), FLinearColor::FromSRGBColor(ASatPlayerState::SlotColour(V))); Sound(TEXT("buy_big"), 0.4f, 1.3f); break;
	case ESatNews::Squash: AddFeed(FString::Printf(TEXT("%s was flattened"), *Text), TEXT("warning"), Warn); break;
	case ESatNews::StreakLost: Toast(FString::Printf(TEXT("The line tore. Your streak of %d is halved"), V), TEXT("fx_streak"), Warn); Sound(TEXT("streak_lost"), 0.6f); break;
	case ESatNews::Unlock: AddFeed(FString::Printf(TEXT("New hat: %s"), *Text), TEXT("tab_hats"), Violet); Sound(TEXT("buy_big"), 0.6f); break;
	default: break;
	}
}

// ---------------------------------------------------------------- typing

void SSatRoot::Focus(bool bOn)
{
	if (!FSlateApplication::IsInitialized()) return;
	if (bOn) FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
	else if (Pc.IsValid()) { FSlateApplication::Get().SetAllUserFocusToGameViewport(); Pc->RefreshCursor(true); }
}

void SSatRoot::StopTyping(bool bSubmit)
{
	const bool bWas = IsTyping();
	const uint32 Id = Field;
	const bool bWasChat = bChat;
	Field = 0;
	FieldText = nullptr;
	CaptureKey = -1;
	bChat = false;
	if (bWasChat) { if (bSubmit && Pc.IsValid()) Pc->Say(ChatText); ChatText.Reset(); }
	else if (bSubmit) FieldEntered = Id;
	if (bWas) Focus(false);
}

void SSatRoot::StartChat()
{
	if (IsTyping()) return;
	bChat = true;
	ChatText.Reset();
	Field = SatId(TEXT("chat"));
	FieldText = &ChatText;
	FieldMax = 140;
	bFieldAll = false;
	Focus(true);
}

FReply SSatRoot::OnKeyChar(const FGeometry& Geo, const FCharacterEvent& E)
{
	if (!Field || !FieldText) return FReply::Unhandled();
	const TCHAR Ch = E.GetCharacter();
	if (Ch < 32 || Ch == 127 || E.IsControlDown()) return FReply::Handled();
	if (bFieldAll) { FieldText->Reset(); bFieldAll = false; }
	if (FieldText->Len() < FieldMax) { FieldText->AppendChar(Ch); Sound(TEXT("ui_hover"), 0.25f, 1.5f); }
	return FReply::Handled();
}

FReply SSatRoot::OnKeyDown(const FGeometry& Geo, const FKeyEvent& E)
{
	const FKey K = E.GetKey();
	if (CaptureKey >= 0)
	{
		if (K != EKeys::Escape && !K.IsGamepadKey()) { USatSettings::Get()->SetKey((ESatKey)CaptureKey, K); USatSettings::Get()->Store(); Sound(TEXT("ui_click"), 0.5f); }
		StopTyping(false);
		return FReply::Handled();
	}
	if (!Field || !FieldText) return FReply::Unhandled();
	if (K == EKeys::Enter) StopTyping(true);
	else if (K == EKeys::Escape) StopTyping(false);
	else if (K == EKeys::BackSpace || K == EKeys::Delete) { if (E.IsControlDown() || bFieldAll) FieldText->Reset(); else if (FieldText->Len()) FieldText->LeftChopInline(1); bFieldAll = false; }
	else if (K == EKeys::A && E.IsControlDown()) bFieldAll = !FieldText->IsEmpty();
	else if (K == EKeys::C && E.IsControlDown()) { if (!FieldText->IsEmpty()) FPlatformApplicationMisc::ClipboardCopy(**FieldText); }
	else if (K == EKeys::Left || K == EKeys::Right || K == EKeys::Home || K == EKeys::End) bFieldAll = false;
	else if (K == EKeys::V && E.IsControlDown())
	{
		FString Paste;
		FPlatformApplicationMisc::ClipboardPaste(Paste);
		if (bFieldAll && !Paste.IsEmpty()) FieldText->Reset();
		bFieldAll = false;
		for (const TCHAR Ch : Paste) if (Ch >= 32 && Ch != 127 && FieldText->Len() < FieldMax) FieldText->AppendChar(Ch);
	}
	return FReply::Handled();
}

void SSatRoot::OnFocusLost(const FFocusEvent& E)
{
	// clicking somewhere else keeps what was typed
	if (E.GetCause() == EFocusCause::Mouse || E.GetCause() == EFocusCause::WindowActivate || E.GetCause() == EFocusCause::OtherWidgetLostFocus) { Field = 0; FieldText = nullptr; CaptureKey = -1; bChat = false; }
}

bool SSatRoot::TextField(FSatCanvas& U, uint32 Id, const FSatRect& R, FString& Text, const FString& Hint, int32 Max, bool bDark)
{
	const bool bMine = Field == Id;
	const bool bClick = U.Zone(Id, R);
	if (bClick && bMine) bFieldAll = false;
	if (bClick && !bMine)
	{
		bFieldAll = !Text.IsEmpty();
		Field = Id;
		FieldText = &Text;
		FieldMax = Max;
		Do([this]() { Focus(true); });
	}
	if (bMine) FieldText = &Text;
	const float W = U.Warm(Id, bMine || U.Hot(Id));
	const FLinearColor Edge = bMine ? SatInk::Coral : SatInk::Mix(bDark ? SatInk::Line : SatInk::Tan, bDark ? SatInk::Cream : SatInk::Ink, 0.4f * W);
	U.Box(R, bDark ? SatInk::Hex(0x0A1620, 0.85f) : SatInk::White, 9.f, Edge, bMine ? 2.5f : 1.8f);
	const FLinearColor Ink = bDark ? SatInk::Cream : SatInk::Ink;
	U.PushClip(R.Inset(8.f, 0.f));
	float X = R.X + 14.f;
	if (Text.IsEmpty() && !bMine) U.Text(Hint, X, R.Cy(), ESatFont::Medium, 20.f, SatInk::Fade(Ink, 0.5f));
	else
	{
		const float Tw = U.Width(Text, ESatFont::Semi, 21.f);
		if (Tw > R.W - 34.f) X -= Tw - (R.W - 34.f);
		const bool bAll = bMine && bFieldAll && !Text.IsEmpty();
		if (bAll) U.Box(FSatRect(X - 4.f, R.Y + 9.f, Tw + 8.f, R.H - 18.f), SatInk::Fade(SatInk::Coral, 0.38f), 5.f);
		U.Text(Text, X, R.Cy(), ESatFont::Semi, 21.f, Ink);
		if (bMine && !bAll && FMath::Fmod(Clock, 1.f) < 0.55f) U.Box(FSatRect(X + Tw + 2.f, R.Y + 9.f, 2.5f, R.H - 18.f), Ink);
	}
	U.PopClip();
	const bool bDone = FieldEntered == Id;
	if (bDone) FieldEntered = 0;
	return bDone;
}

float SSatRoot::ScrollArea(FSatCanvas& U, uint32 Id, const FSatRect& R, float Inside)
{
	float& Goal = ScrollGoals.FindOrAdd(Id, 0.f);
	float& Now = Scrolls.FindOrAdd(Id, 0.f);
	const float Max = FMath::Max(0.f, Inside - R.H);
	if (Touch.Wheel != 0.f && R.Has(Touch.Mouse)) { Goal -= Touch.Wheel * 90.f; Touch.Wheel = 0.f; }
	Goal = FMath::Clamp(Goal, 0.f, Max);
	Now += (Goal - Now) * (1.f - FMath::Exp(-16.f * U.Dt));
	if (Max > 1.f)
	{
		const float H = FMath::Max(36.f, R.H * R.H / Inside);
		U.Box(FSatRect(R.R() + 5.f, R.Y, 5.f, R.H), SatInk::Hex(0x000000, 0.10f), 2.5f);
		U.Box(FSatRect(R.R() + 5.f, R.Y + (R.H - H) * Now / Max, 5.f, H), SatInk::Hex(0x6E6656, 0.7f), 2.5f);
	}
	return Now;
}

// ---------------------------------------------------------------- mouse

FReply SSatRoot::OnMouseMove(const FGeometry& Geo, const FPointerEvent& E)
{
	Touch.Mouse = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition())) / LastScale;
	return WantsMouse() ? FReply::Handled() : FReply::Unhandled();
}

FReply SSatRoot::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
	Touch.Mouse = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition())) / LastScale;
	if (CaptureKey >= 0)
	{
		USatSettings::Get()->SetKey((ESatKey)CaptureKey, E.GetEffectingButton());
		USatSettings::Get()->Store();
		Sound(TEXT("ui_click"), 0.5f);
		Do([this]() { StopTyping(false); });
		return FReply::Handled();
	}
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	Touch.Hot = Touch.Under();
	if (Field && Touch.Hot != Field) { const uint32 Was = Field; Do([this, Was]() { if (Field == Was) StopTyping(false); }); }
	Touch.bHeldDown = true;
	Touch.Held = Touch.Hot;
	return FReply::Handled().CaptureMouse(AsShared());
}

FReply SSatRoot::OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E)
{
	Touch.Mouse = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition())) / LastScale;
	if (E.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		Touch.Hot = Touch.Under();
		if (Touch.bHeldDown && Touch.Held && Touch.Held == Touch.Hot) Touch.Pending = Touch.Held;
		Touch.bHeldDown = false;
		Touch.Held = 0;
	}
	return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
}

FReply SSatRoot::OnMouseWheel(const FGeometry& Geo, const FPointerEvent& E) { Touch.Wheel += E.GetWheelDelta(); return FReply::Handled(); }

void SSatRoot::PadMove(const FVector2D& Stick, float InDt)
{
	if (!FSlateApplication::IsInitialized() || Stick.SizeSquared() < 0.0004) return;
	const double Speed = 1500.0 * FMath::Pow(FMath::Min(Stick.Size(), 1.0), 1.7) / Stick.Size() * LastScale * LastGeo.Scale;
	// the cursor can only sit on whole pixels and the engine cuts off the rest: without keeping it here,
	// a gentle push would not move the pointer at all when there are many frames a second
	const FVector2D At(FSlateApplication::Get().GetCursorPos());
	if (FVector2D::DistSquared(At, PadAt) > 4.0) PadAt = At;
	const FSlateRect B = LastGeo.GetLayoutBoundingRect();
	PadAt += FVector2D(Stick.X, -Stick.Y) * Speed * InDt;
	PadAt.X = FMath::Clamp(PadAt.X, (double)B.Left + 4.0, (double)B.Right - 4.0);
	PadAt.Y = FMath::Clamp(PadAt.Y, (double)B.Top + 4.0, (double)B.Bottom - 4.0);
	FSlateApplication::Get().SetCursorPos(FVector2D(FMath::RoundToDouble(PadAt.X), FMath::RoundToDouble(PadAt.Y)));
	Touch.Mouse = FVector2f(LastGeo.AbsoluteToLocal(FVector2f(PadAt))) / LastScale;
}

void SSatRoot::PadPress(bool bDown)
{
	Touch.Hot = Touch.Under();
	if (bDown) { Touch.bHeldDown = true; Touch.Held = Touch.Hot; }
	else { if (Touch.bHeldDown && Touch.Held && Touch.Held == Touch.Hot) Touch.Pending = Touch.Held; Touch.bHeldDown = false; Touch.Held = 0; }
}

FVector2D SSatRoot::ToScreen(const FVector2D& P) const { return FVector2D(LastGeo.LocalToAbsolute(FVector2f(P) * LastScale)); }

// ---------------------------------------------------------------- every frame

void SSatRoot::Tick(const FGeometry& Geo, const double Now, const float InDt)
{
	Dt = FMath::Min(InDt, 0.1f);
	Clock += Dt;
	Bind();
	TArray<TFunction<void()>> Run;
	Swap(Run, Later);
	for (TFunction<void()>& F : Run) F();
	SetVisibility(WantsMouse() ? EVisibility::Visible : EVisibility::HitTestInvisible);
	PanelIn = FMath::Min(1.f, PanelIn + Dt * 6.5f);
	PageIn = FMath::Min(1.f, PageIn + Dt * 5.f);
	CardAge += Dt;
	AwayAge += Dt;
	for (FFeed& F : Feed) F.Age += Dt;
	Feed.RemoveAll([](const FFeed& F) { return F.Age > F.Life; });
	for (FNote& N : Notes) N.Age += Dt;
	Notes.RemoveAll([](const FNote& N) { return N.Age > 3.2f; });
	const ASatGameState* S = Bound.Get();
	if (USatOnline* O = USatOnline::Get(Pc.Get()); O && S)
	{
		const FString Why = O->TakeNotice();
		if (!Why.IsEmpty()) Toast(Why, TEXT("info"), SatInk::Coral);
	}
	const bool bNova = S && (S->Nova.bActive || S->FallAge() > SatNova::FallCut);
	if (bNova && !bNovaWas) { Banners.Reset(); Feed.Reset(); CardAge = 99.f; }
	if (!bNova && bNovaWas && S)
	{
		const FSatSectorDef& D = FSatData::Sector(S->Run.Sector);
		Curtain = 1.f;
		// news about the old planet is no news any more, feats still are
		Banners.RemoveAll([](const FBanner& B) { return B.Icon != TEXT("pearl"); });
		Banner(D.Name, D.Rule, TEXT("tab_nebula"), SatInk::Gold, 6.5f);
		Banners.Swap(0, Banners.Num() - 1);
	}
	bNovaWas = bNova;
	if (S) Curtain = FMath::Max(0.f, Curtain - Dt * 1.3f);
	// big news waits until the panel is closed
	const bool bHold = Panel != ESatPanel::None || bAway || bNova;
	if (bHold) while (Banners.Num() > 3) Banners.RemoveAt(0);
	if (Banners.Num() && !(bHold && Banners[0].Age <= 0.f))
	{
		FBanner& B = Banners[0];
		if (bHold) B.Life = FMath::Min(B.Life, B.Age + 0.25f);
		B.Age += Dt;
		if (B.Age > B.Life) Banners.RemoveAt(0);
	}

	// frame times for the corner display
	FpsSum += InDt; ++FpsFrames; FpsMax = FMath::Max(FpsMax, InDt); FpsLeft -= InDt;
	if (FpsLeft <= 0.f) { FpsNow = FpsFrames / FMath::Max(FpsSum, 1e-4f); FpsWorst = FpsMax * 1000.f; FpsLeft = 0.5f; FpsFrames = 0; FpsSum = FpsMax = 0.f; }
}

int32 SSatRoot::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	SSatRoot* Self = const_cast<SSatRoot*>(this);
	const FVector2f L = FVector2f(Geo.GetLocalSize());
	if (L.X < 32.f || L.Y < 32.f || !Pc.IsValid()) return LayerId;
	const float Scale = FMath::Min(L.Y / 1080.f, L.X / 1760.f) * FMath::Clamp(USatSettings::Get()->UiScale, 0.7f, 1.3f);
	Self->LastGeo = Geo;
	Self->LastScale = Scale;
	FSatTouch& T = Self->Touch;
	T.bActive = WantsMouse();
	T.Next = 0;
	T.Spots.Reset();
	T.Clicked = T.Pending;
	T.Pending = 0;
	FSatCanvas U(T, Geo, Out, LayerId, Scale, Clock, Dt);
	U.World = Pc.Get();
	Self->PaintAll(U);
	if (T.Next != T.Hot && T.Next && T.bActive) Sound(TEXT("ui_hover"), 0.22f);
	T.Hot = T.Next;
	T.Clicked = 0;
	T.Wheel = 0.f;
	return U.Layer;
}

void SSatRoot::PaintAll(FSatCanvas& U)
{
	C = Pc.Get();
	G = ASatGameState::Get(C);
	Me = C ? C->GetPlayerState<ASatPlayerState>() : nullptr;
	Pn = C ? C->Angler() : nullptr;
	Sky = G ? G->Sky.Get() : nullptr;
	TipHead.Reset();
	TipBody.Reset();
	if (!G || G->Run.Upgrades.Num() < SatNumUpgrades)
	{
		// still arriving
		U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), SatInk::Night);
		U.Icon(TEXT("con_shepherd"), U.Size.X * 0.5f, U.Size.Y * 0.44f, 90.f, SatInk::Brass, FMath::Sin(Clock * 2.f) * 12.f);
		U.Text(TEXT("Swinging over..."), U.Size.X * 0.5f, U.Size.Y * 0.55f, ESatFont::Head, 34.f, SatInk::Cream, 1);
		return;
	}
	if (!G->bPlaying) Title(U);
	else
	{
		const bool bFalls = G->FallAge() > SatNova::FallCut;
		if (G->Nova.bActive) NovaScreen(U); else if (bFalls) FallScreen(U); else Hud(U);
		if (Panel != ESatPanel::None && ((!G->Nova.bActive && !bFalls) || Panel >= ESatPanel::Num))
		{
			U.Modal();
			const float K = FMath::InterpEaseOut(0.f, 1.f, PanelIn, 3.f);
			U.Alpha = K;
			U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), SatInk::Hex(0x050C12, 0.45f));
			if (Panel < ESatPanel::Num) Frame(U);
			else Menu(U);
			U.Alpha = 1.f;
		}
		if (bAway && !G->Nova.bActive && !bFalls) { U.Modal(); AwayCard(U); }
	}
	PaintTip(U);
	if (Curtain > 0.f) U.Box(FSatRect(0, 0, U.Size.X, U.Size.Y), SatInk::Hex(0x050A10, FMath::Clamp(Curtain * 1.6f, 0.f, 1.f)));
	if (USatSettings::Get()->bPerf) HudPerf(U);
}

void SSatRoot::PaintTip(FSatCanvas& U)
{
	if (TipHead != TipWas) { TipWas = TipHead; TipAge = 0.f; }
	TipAge += Dt;
	if (TipHead.IsEmpty() || TipAge < 0.12f) return;
	U.Alpha = FMath::Clamp((TipAge - 0.12f) * 9.f, 0.f, 1.f);
	const float W = 330.f;
	const float Hb = TipBody.IsEmpty() ? 0.f : U.Wrap(TipBody, FSatRect(0, 0, W - 32.f, 0), ESatFont::Medium, 18.f, SatInk::Cream, 0, 1.25f, false);
	const float H = 44.f + Hb + (Hb > 0.f ? 10.f : 0.f);
	float X = Touch.Mouse.X + 22.f, Y = Touch.Mouse.Y + 18.f;
	if (X + W > U.Size.X - 12.f) X = Touch.Mouse.X - W - 16.f;
	if (Y + H > U.Size.Y - 12.f) Y = U.Size.Y - 12.f - H;
	const FSatRect R(X, Y, W, H);
	U.Shadow(R, 12.f, 14.f, 0.5f);
	U.Box(R, SatInk::Hex(0x0E1C29, 0.97f), 12.f, SatInk::Brass, 1.6f);
	U.Fit(TipHead, X + 16.f, Y + 23.f, W - 32.f, ESatFont::SlabBold, 21.f, SatInk::Gold);
	if (Hb > 0.f) U.Wrap(TipBody, FSatRect(X + 16.f, Y + 41.f, W - 32.f, Hb), ESatFont::Medium, 18.f, SatInk::Cream, 0, 1.25f);
	U.Alpha = 1.f;
}

// ---------------------------------------------------------------- the world on the screen

bool SSatRoot::ScreenOf(const FSatCanvas& U, const FVector& Cm, FVector2f& Out) const
{
	FVector2D P;
	if (!C || !C->ProjectWorldLocationToScreen(Cm, P, false)) return false;
	const float K = FMath::Max(1e-4f, U.Geo.Scale * U.Scale);
	Out = FVector2f(P) / K;
	return true;
}

bool SSatRoot::Edge(const FSatCanvas& U, const FVector& Cm, float Margin, FVector2f& Out, float& Degrees) const
{
	FVector2f P;
	const bool bAhead = ScreenOf(U, Cm, P);
	const FSatRect In(Margin, Margin, U.Size.X - 2 * Margin, U.Size.Y - 2 * Margin);
	if (bAhead && In.Has(P)) { Out = P; Degrees = 0.f; return true; }
	FVector Eye;
	FRotator Rot;
	C->GetPlayerViewPoint(Eye, Rot);
	const FVector L = Rot.UnrotateVector(Cm - Eye);
	FVector2f D((float)L.Y, (float)-L.Z);
	// behind you: the way to turn, not the way to look up
	if (L.X < 0.0) D.X += (L.Y >= 0.0 ? 1.f : -1.f) * (float)-L.X * 1.6f;
	if (D.SizeSquared() < 1e-6f) D = FVector2f(0.f, 1.f);
	D.Normalize();
	const float A = U.Size.X * 0.5f - 420.f + Margin, B = U.Size.Y * 0.5f - 235.f + Margin;
	const float K = A * B / FMath::Max(1.f, FMath::Sqrt(FMath::Square(B * D.X) + FMath::Square(A * D.Y)));
	Out = FVector2f(U.Size.X * 0.5f, U.Size.Y * 0.5f) + D * K;
	Degrees = FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y));
	return false;
}
