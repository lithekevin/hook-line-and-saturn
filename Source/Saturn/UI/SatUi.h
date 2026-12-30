// The whole interface is one widget that paints itself: title screen, HUD, panels, toasts, chat.
// It only listens to the mouse while a panel is open, so it never gets between the player and the planet.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatSettings.h"
#include "Core/SatTypes.h"
#include "Game/SatGameState.h"
#include "Game/SatSky.h"
#include "UI/SatPaint.h"
#include "Widgets/SLeafWidget.h"

class ASatPlayerController;
class ASatPlayerState;
class ASatPawn;
enum class ESatAsk : uint8;

enum class ESatPanel : uint8 { Workshop, Chart, Build, Moons, Lures, Almanac, Nebula, Crew, Num, Menu, Settings, Help, None };
enum class ESatPage : uint8 { Main, Worlds, Host, Join, Settings, Help, Credits };

class SSatRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSatRoot) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ASatPlayerController>, Controller)
	SLATE_END_ARGS()
	void Construct(const FArguments& A);
	virtual ~SSatRoot() override;

	// ---- for the controller
	bool WantsMouse() const;
	bool IsTyping() const { return Field != 0 || CaptureKey >= 0; }
	bool IsPanelOpen() const { return Panel != ESatPanel::None; }
	void Open(ESatPanel P);
	void Close();
	void Toggle(ESatPanel P) { if (Panel == P) Close(); else Open(P); }
	/** Next or previous tab */
	void Step(int32 By);
	/** Escape: closes what is open, or opens the menu */
	void Back();
	void StartChat();
	void Toast(const FString& Text, const TCHAR* Icon, const FLinearColor& Colour);
	void AddChat(int32 Slot, const FString& Name, const FString& Text);
	void ShowAway(double Seconds, const FSatPurse& Got, double Mass);
	/** Moving the cursor and clicking with a gamepad */
	void PadMove(const FVector2D& Stick, float Dt);
	void PadPress(bool bDown);
	void PadScroll(float Amount) { Touch.Wheel += Amount; }
	/** A message for the title screen, such as why the last game ended */
	/** Canvas units to a place on the screen, for the tests */
	FVector2D ToScreen(const FVector2D& P) const;
	uint32 HotNow() const { return Touch.Hot; }
	FVector2f PointerNow() const { return Touch.Mouse; }

	// ---- widget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1600, 900); }
	virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override;
	virtual bool SupportsKeyboardFocus() const override { return IsTyping(); }
	virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geo, const FPointerEvent& E) override { return OnMouseButtonDown(Geo, E); }
	virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override;
	virtual FReply OnMouseWheel(const FGeometry& Geo, const FPointerEvent& E) override;
	virtual FReply OnKeyChar(const FGeometry& Geo, const FCharacterEvent& E) override;
	virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override;
	virtual void OnFocusLost(const FFocusEvent& E) override;

private:
	struct FBanner { FString Head, Sub, Icon, Thumb; FLinearColor Colour = SatInk::Gold; float Age = 0.f; float Life = 4.f; };
	struct FFeed { FString Name, Text, Icon; FLinearColor Colour = SatInk::Cream; float Age = 0.f; float Life = 7.f; int32 Slot = -1; int32 Times = 1; };
	struct FNote { FString Text, Icon; FLinearColor Colour = SatInk::Cream; float Age = 0.f; };

	// ---- plumbing (SatUi.cpp)
	void PaintAll(FSatCanvas& U);
	void Bind();
	void OnNews(ESatNews Kind, const FString& Text, double Value);
	void OnCatch(const FSatCatch& C);
	void Banner(const FString& Head, const FString& Sub, const FString& Icon, const FLinearColor& Colour, float Life = 4.f, const FString& Thumb = FString());
	void AddFeed(const FString& Text, const FString& Icon, const FLinearColor& Colour, int32 Slot = -1, const FString& Name = FString(), float Life = 7.f);
	void Sound(const TCHAR* Name, float Volume = 0.6f, float Pitch = 1.f) const;
	void Focus(bool bOn);
	void StopTyping(bool bSubmit);
	bool ScreenOf(const FSatCanvas& U, const FVector& Cm, FVector2f& Out) const;
	/** Where to look for something that may be off the screen. True when it is in view. */
	bool Edge(const FSatCanvas& U, const FVector& Cm, float Margin, FVector2f& Out, float& Degrees) const;
	/** One line of text that can be typed into. True once when Enter was pressed. */
	bool TextField(FSatCanvas& U, uint32 Id, const FSatRect& R, FString& Text, const FString& Hint, int32 Max, bool bDark = false);
	/** Scrolls an area and returns how far. Height is what is inside. */
	float ScrollArea(FSatCanvas& U, uint32 Id, const FSatRect& R, float Inside);
	void Tip(const FString& Head, const FString& Body) { TipHead = Head; TipBody = Body; }
	void PaintTip(FSatCanvas& U);
	FString KeyText(ESatKey K) const;
	bool Host() const;
	/** Runs after painting: wishes that change the world */
	void Do(TFunction<void()> F) { Later.Add(MoveTemp(F)); }
	void Wish(ESatAsk What, int32 A = 0, int32 B = 0);

	// ---- HUD (SatHudPaint.cpp)
	void Hud(FSatCanvas& U);
	void HudPlanet(FSatCanvas& U);
	void HudTop(FSatCanvas& U);
	void HudContracts(FSatCanvas& U);
	void HudKeys(FSatCanvas& U);
	void HudBuy(FSatCanvas& U);
	/** Where the tiles at the bottom right begin */
	float RightEdge = 1500.f;
	void HudFeed(FSatCanvas& U);
	void HudWorld(FSatCanvas& U);
	void HudAim(FSatCanvas& U);
	void HudLine(FSatCanvas& U);
	void HudCard(FSatCanvas& U);
	void HudHints(FSatCanvas& U);
	/** Where the chips at the top end: news come in below them */
	float TopEnd = 74.f;
	/** 0..1, how much of a hint is on the screen */
	float HintNow = 0.f;
	void HudBanner(FSatCanvas& U);
	void HudWhopper(FSatCanvas& U);
	void HudPerf(FSatCanvas& U);
	int32 AffordableUpgrades() const;
	int32 AffordableStars() const;
	int32 AffordableMachines() const;

	// ---- panels (SatPanels.cpp, SatChart.cpp)
	void Frame(FSatCanvas& U);
	void PanelWorkshop(FSatCanvas& U, const FSatRect& R);
	void PanelBuild(FSatCanvas& U, const FSatRect& R);
	void PanelMoons(FSatCanvas& U, const FSatRect& R);
	void PanelLures(FSatCanvas& U, const FSatRect& R);
	void PanelAlmanac(FSatCanvas& U, const FSatRect& R);
	void PanelCrew(FSatCanvas& U, const FSatRect& R);
	void PanelChart(FSatCanvas& U, const FSatRect& R);
	void PanelNebula(FSatCanvas& U, const FSatRect& R);
	bool PanelOpenYet(ESatPanel P, FString* Why = nullptr) const;
	void Locked(FSatCanvas& U, const FSatRect& R, const FString& Icon, const FString& Head, const FString& Body);
	int32 AmountButtons(FSatCanvas& U, float Right, float Y);
	FString UpgradeNow(ESatUpgrade U, int32 Level) const;
	void Stars(FSatCanvas& U, const FSatRect& R, uint32 Seed);
	void Purse(FSatCanvas& U, float Right, float Y, bool bDark);
	void Section(FSatCanvas& U, const FString& Text, float X, float Y, float W, const FString& Extra = FString());

	// ---- title, menu, settings, supernova (SatTitle.cpp)
	void Title(FSatCanvas& U);
	void Menu(FSatCanvas& U);
	void PageSettings(FSatCanvas& U, const FSatRect& R);
	void PageHelp(FSatCanvas& U, const FSatRect& R);
	void PageWorlds(FSatCanvas& U, const FSatRect& R);
	void PageHost(FSatCanvas& U, const FSatRect& R);
	void PageJoin(FSatCanvas& U, const FSatRect& R);
	void PageCredits(FSatCanvas& U, const FSatRect& R);
	void NovaScreen(FSatCanvas& U);
	void FallScreen(FSatCanvas& U);
	void AwayCard(FSatCanvas& U);
	void Logo(FSatCanvas& U, float X, float Y, float Size);
	void SetPage(ESatPage P);

	TWeakObjectPtr<ASatPlayerController> Pc;
	TWeakObjectPtr<ASatGameState> Bound;
	TWeakObjectPtr<ASatSky> BoundSky;
	FSatTouch Touch;
	FVector2D PadAt = FVector2D::ZeroVector;   // where the stick has moved the pointer, exactly
	FGeometry LastGeo;
	float LastScale = 1.f;
	float Clock = 0.f, Dt = 0.016f;
	/** Dark at the start of a scene, 1 to 0 */
	float Curtain = 1.f;
	bool bNovaWas = false;

	// valid while painting
	ASatPlayerController* C = nullptr;
	ASatGameState* G = nullptr;
	ASatPlayerState* Me = nullptr;
	ASatPawn* Pn = nullptr;
	ASatSky* Sky = nullptr;

	ESatPanel Panel = ESatPanel::None;
	ESatPanel LastTab = ESatPanel::Workshop;
	float PanelIn = 0.f;
	TArray<TFunction<void()>> Later;
	TArray<FBanner> Banners;
	TArray<FFeed> Feed;
	TArray<FNote> Notes;
	FString TipHead, TipBody;
	float TipAge = 0.f;
	FString TipWas;

	FSatCatch Card;
	float CardAge = 99.f;

	// typing
	uint32 Field = 0;
	FString* FieldText = nullptr;
	int32 FieldMax = 0;
	uint32 FieldEntered = 0;
	/** Everything in the field is selected: the next letter replaces it */
	bool bFieldAll = false;
	int32 CaptureKey = -1;
	FString ChatText;
	bool bChat = false;

	// panels
	int32 BuyMode = 0;
	int32 AlmanacTab = 0, AlmanacPick = -1;
	int32 StarPick = -1, PerkPick = -1;
	int32 SettingsTab = 0;
	int32 NovaPick = -1;
	float NovaAsk = 0.f;
	TMap<uint32, float> Scrolls;
	TMap<uint32, float> ScrollGoals;
	float BadgeLeft = 0.f;
	int32 BadgeUp = 0, BadgeStar = 0, BadgeMach = 0;

	// away
	bool bAway = false;
	double AwaySeconds = 0.0, AwayMass = 0.0;
	FSatPurse AwayGot;
	float AwayAge = 0.f;

	// title
	ESatPage Page = ESatPage::Main;
	float PageIn = 0.f;
	int32 WorldPick = -1;
	int32 WorldDelete = -1;
	struct FSlotInfo { bool bUsed = false; FString Name; int32 Sector = 0; double Mass = 0.0; double Seconds = 0.0; int32 Novas = 0; int32 Stars = 0; int64 Stamp = 0; };
	FSlotInfo Slots[3];
	bool bSlotsRead = false;
	FString JoinText, NameText, WorldText;
	void ReadSlots();
	float FpsNow = 0.f, FpsWorst = 0.f, FpsLeft = 0.f;
	int32 FpsFrames = 0;
	float FpsSum = 0.f, FpsMax = 0.f;
};
