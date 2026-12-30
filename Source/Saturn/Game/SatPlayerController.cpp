#include "Game/SatPlayerController.h"

#include "Core/SatRules.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SatGameMode.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/SatOnline.h"
#include "Saturn.h"
#include "Test/SatBot.h"
#include "UI/SatUi.h"
#include "View/SatAudio.h"
#include "View/SatMachines.h"

ASatPlayerController::ASatPlayerController()
{
	bShowMouseCursor = false;
	bAutoManageActiveCameraTarget = true;
	PrimaryActorTick.bCanEverTick = true;
	bShouldPerformFullTickWhenPaused = true;
}

ASatPawn* ASatPlayerController::Angler() const { return Cast<ASatPawn>(GetPawn()); }
ASatGameState* ASatPlayerController::State() const { return ASatGameState::Get(this); }

void ASatPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	USatSettings::Get()->Apply(false);
	USatSettings::Get()->Start();
	if (UGameViewportClient* V = GetWorld()->GetGameViewport())
	{
		SAssignNew(Ui, SSatRoot).Controller(this);
		V->AddViewportWidgetContent(Ui.ToSharedRef(), 10);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("satbot"))) Bot = MakeShared<FSatBot>();
	RefreshCursor();
}

void ASatPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Ui) if (UGameViewportClient* V = GetWorld()->GetGameViewport()) V->RemoveViewportWidgetContent(Ui.ToSharedRef());
	Ui.Reset();
	Bot.Reset();
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- controls

void ASatPlayerController::RefreshCursor(bool bForce)
{
	const bool bWant = Ui && Ui->WantsMouse();
	if (!bForce && bWant == bCursor && GetWorld()->GetTimeSeconds() > 0.5f) return;
	bCursor = bWant;
	bShowMouseCursor = bWant;
	if (bWant)
	{
		FInputModeGameAndUI M;
		M.SetHideCursorDuringCapture(false);
		M.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(M);
	}
	else
	{
		FInputModeGameOnly M;
		M.SetConsumeCaptureMouseDown(false);
		SetInputMode(M);
	}
}

bool ASatPlayerController::Down(ESatKey K) const { return IsInputKeyDown(USatSettings::Get()->Key(K)); }
bool ASatPlayerController::Hit(ESatKey K) const { return WasInputKeyJustPressed(USatSettings::Get()->Key(K)); }

void ASatPlayerController::Read(float Dt, ASatPawn* P)
{
	const USatSettings* S = USatSettings::Get();
	const bool bMouseUi = Ui && Ui->WantsMouse();
	const bool bTyping = Ui && Ui->IsTyping();
	FSatInput& In = P->Input;
	In.Move = FVector2D::ZeroVector;
	In.bJump = In.bReel = false;
	if (bTyping) return;

	// keyboard and mouse
	In.Move.X = (Down(ESatKey::Right) ? 1.0 : 0.0) - (Down(ESatKey::Left) ? 1.0 : 0.0);
	In.Move.Y = (Down(ESatKey::Forward) ? 1.0 : 0.0) - (Down(ESatKey::Back) ? 1.0 : 0.0);
	In.bJump = Down(ESatKey::Jump);
	In.bJumpHit |= Hit(ESatKey::Jump);
	float Mx = 0.f, My = 0.f;
	GetInputMouseDelta(Mx, My);
	const bool bLook = !bMouseUi;
	if (bLook)
	{
		const float Sens = 1.45f * S->Mouse * (ASatPawn::FieldOfView / 90.f);
		In.Look += FVector2D(Mx * Sens, My * Sens * (S->bInvertY ? -1.f : 1.f));
		In.bReel = Down(ESatKey::Reel);
		In.bReelHit |= Hit(ESatKey::Reel);
		In.bCut |= Hit(ESatKey::Cut);
	}

	// gamepad. The engine has already taken out the middle quarter of the sticks, so the smallest push counts here.
	const double Still = 0.0004;
	const FVector2D L(GetInputAnalogKeyState(EKeys::Gamepad_LeftX), GetInputAnalogKeyState(EKeys::Gamepad_LeftY));
	// the engine hands the right stick over upside down
	const FVector2D R(GetInputAnalogKeyState(EKeys::Gamepad_RightX), -GetInputAnalogKeyState(EKeys::Gamepad_RightY));
	if (L.SizeSquared() > Still) { if (bLook) In.Move += L; bPad = true; }
	if (R.SizeSquared() > Still && bLook)
	{
		bPad = true;
		const double Curve = FMath::Pow(FMath::Min(R.Size(), 1.0), 1.6) / R.Size();
		// a steady hand near a catch
		const double Slow = P->LockId && P->Fish != ASatPawn::EFish::Swing ? 0.6 : 1.0;
		In.Look += R * Curve * FVector2D(150.0, 105.0 * (S->bInvertY ? -1.0 : 1.0)) * S->Mouse * Slow * Dt;
	}
	if (Mx != 0.f || My != 0.f || !In.Move.IsNearlyZero(0.9)) if (L.SizeSquared() <= Still && R.SizeSquared() <= Still && (Mx != 0.f || My != 0.f)) bPad = false;
	if (bLook)
	{
		In.bJump |= IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
		In.bJumpHit |= WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom);
		In.bReel |= IsInputKeyDown(EKeys::Gamepad_RightTrigger);
		In.bReelHit |= WasInputKeyJustPressed(EKeys::Gamepad_RightTrigger);
		In.bCut |= WasInputKeyJustPressed(EKeys::Gamepad_LeftTrigger) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right);
	}
	if (!bLook) return;
	In.bUse |= Hit(ESatKey::Use) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left);
	In.bMoor |= Hit(ESatKey::Moor) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top);
	In.bPing |= Hit(ESatKey::Ping) || WasInputKeyJustPressed(EKeys::Gamepad_RightThumbstick);
	for (int32 i = 0; i < 4; ++i) if (Hit((ESatKey)((int32)ESatKey::Emote1 + i))) In.Emote = i + 1;
	if (WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down)) { static int32 Next = 0; In.Emote = 1 + Next++ % 4; }
	ReadBuying(Dt);
	if (Hit(ESatKey::Ability) || WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder)) Ask(ESatAsk::Ability);

	// the wheel turns machines, or brings the camera closer
	const float Wheel = (WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.f : 0.f) - (WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.f : 0.f);
	if (P->Tool != ESatTool::Rod) In.Turn += Wheel * 15.f + (IsInputKeyDown(EKeys::Gamepad_RightShoulder) ? 110.f * Dt : 0.f);
	else if (Wheel != 0.f && !bMouseUi) P->Zoom = FMath::Clamp(P->Zoom - Wheel * 0.12f, 0.55f, 2.2f);

	// pulling the Whopper in together: a tug on every beat
	const ASatSky* Sky = ASatSky::Get(this);
	const ASatGameState* G = State();
	if (Sky && G && Sky->Whopper.Phase == ESatWhop::Heave && In.bReelHit)
	{
		In.bReelHit = false;
		In.bReel = false;
		if (G->Now() - LastHeave > 0.42)
		{
			LastHeave = G->Now();
			const double Beat = 1.1, Off = FMath::Fmod(G->Now() - Sky->Whopper.T0 + Beat * 100.0, Beat);
			bHeaveGood = FMath::Min(Off, Beat - Off) < 0.18;
			HeaveShown = 1.f;
			ServerHeave(bHeaveGood);
			if (USatAudio* A = USatAudio::Get(this)) A->Ui(bHeaveGood ? TEXT("heave") : TEXT("reel_loop"), bHeaveGood ? 0.7f : 0.0f);
		}
	}
}

void ASatPlayerController::Buy(int32 Which)
{
	const ASatGameState* G = State();
	if (!G || Which < 0 || Which >= SatNumUpgrades || !FSatRules::UpgradeUnlocked(G->Run, (ESatUpgrade)Which)) return;
	if (FSatRules::UpgradeAffordable(G->Run, (ESatUpgrade)Which, 1) > 0) { Ask(ESatAsk::Upgrade, Which, 1); return; }
	if (G->Now() - Refused[Which] < 0.35) return;
	Refused[Which] = G->Now();
	if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("ui_error"), 0.35f);
}

/** One press buys one, holding the key goes on buying */
void ASatPlayerController::ReadBuying(float Dt)
{
	const ASatGameState* G = State();
	if (!G) return;
	int32 Now = -1;
	for (int32 i = 0; i < SatNumUpgrades; ++i) if (Down((ESatKey)((int32)ESatKey::Buy1 + i))) Now = i;
	const int32 Step = (WasInputKeyJustPressed(EKeys::Gamepad_DPad_Right) ? 1 : 0) - (WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left) ? 1 : 0);
	if (Step)
	{
		bPad = true;
		for (int32 n = 0; n < SatNumUpgrades; ++n) { BuyPick = (BuyPick + Step + SatNumUpgrades) % SatNumUpgrades; if (FSatRules::UpgradeUnlocked(G->Run, (ESatUpgrade)BuyPick)) break; }
		if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("ui_hover"), 0.5f);
	}
	if (IsInputKeyDown(EKeys::Gamepad_DPad_Up)) { bPad = true; Now = BuyPick; }
	if (Now != BuyKey) { BuyKey = Now; BuyWait = 0.32f; if (Now >= 0) Buy(Now); return; }
	if (Now < 0) return;
	BuyWait -= Dt;
	// not faster than the host can answer, or it would be asked for more than there is
	if (BuyWait <= 0.f && FSatRules::UpgradeAffordable(G->Run, (ESatUpgrade)Now, 1) > 0) { BuyWait = GetNetMode() == NM_Client ? 0.16f : 0.07f; Buy(Now); }
}

void ASatPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	if (!IsLocalController()) return;
	const ASatGameState* G = State();
	ASatPawn* P = Angler();
	static const bool bOffScreen = FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen"));
	if (const bool bNow = !bOffScreen && !FApp::HasFocus(); bNow != bBackground) { bBackground = bNow; USatSettings::Get()->Background(bNow); }
	HeaveShown = FMath::Max(0.f, HeaveShown - Dt * 2.5f);
	SheepWait -= Dt;
	RefreshCursor();
	if (!G) return;
	if (Ui) PadCursor(Dt);
	if (!G->bPlaying && Ui && !Ui->IsTyping() && WasInputKeyJustPressed(EKeys::Escape)) Ui->Back();
	if (G->bPlaying && Ui && !Ui->IsTyping())
	{
		if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::Gamepad_Special_Right)) { if (P && P->Tool != ESatTool::Rod) P->StopTool(); else Ui->Back(); }
		else if (!G->Nova.bActive)
		{
			if (Hit(ESatKey::Workshop) || WasInputKeyJustPressed(EKeys::Gamepad_Special_Left)) Ui->Toggle(ESatPanel::Workshop);
			if (Hit(ESatKey::Build)) Ui->Toggle(ESatPanel::Build);
			if (Hit(ESatKey::Chart)) Ui->Toggle(ESatPanel::Chart);
			if (Hit(ESatKey::Chat)) Ui->StartChat();
		}
		if (Ui->IsPanelOpen())
		{
			if (WasInputKeyJustPressed(EKeys::Gamepad_RightShoulder)) Ui->Step(1);
			if (WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder)) Ui->Step(-1);
		}
	}
	RefreshCursor();
	if (P && G->bPlaying)
	{
		if (Bot) Bot->Think(Dt, *this, *P);
		else Read(Dt, P);
	}
}

/** While a panel is open the left stick moves the mouse and A clicks */
void ASatPlayerController::PadCursor(float Dt)
{
	if (!Ui->WantsMouse()) { bPadHeld = false; return; }
	const FVector2D L(GetInputAnalogKeyState(EKeys::Gamepad_LeftX), GetInputAnalogKeyState(EKeys::Gamepad_LeftY));
	Ui->PadMove(L, Dt);
	const float Up = -GetInputAnalogKeyState(EKeys::Gamepad_RightY);
	if (FMath::Abs(Up) > 0.2f) Ui->PadScroll(Up * Dt * 14.f);
	const bool bDown = IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	if (bDown != bPadHeld) { bPadHeld = bDown; bPad = true; Ui->PadPress(bDown); }
	if (WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)) { bPad = true; if (Ui->IsPanelOpen() || !State()->bPlaying) Ui->Back(); }
}

// ---------------------------------------------------------------- small things

void ASatPlayerController::Note(const FString& Text)
{
	if (Text.IsEmpty() || !Ui) return;
	const double Now = FPlatformTime::Seconds();
	if (Text == LastNoteText && Now - LastNote < 1.5) return;
	LastNote = Now;
	LastNoteText = Text;
	Ui->Toast(Text, TEXT("info"), FLinearColor(0.75f, 0.86f, 1.f));
}

void ASatPlayerController::OpenPanel(int32 Which) { if (Ui) Ui->Open((ESatPanel)Which); }
void ASatPlayerController::Ask(ESatAsk What, int32 A, int32 B) { ServerAsk(What, A, B); }

void ASatPlayerController::BeginBuild(ESatMachine M)
{
	if (Ui) Ui->Close();
	if (ASatPawn* P = Angler()) P->StartPlacing(M);
}

void ASatPlayerController::PatSheep(int32 Which)
{
	if (SheepWait > 0.f) return;
	SheepWait = 0.5f;
	if (ASatMachines* M = ASatMachines::Get(this))
	{
		M->Pat(Which);
		if (USatAudio* A = USatAudio::Get(this)) A->Play(TEXT("sheep"), M->SheepAt(Which), 0.8f, FMath::FRandRange(0.92f, 1.1f));
	}
	ServerSheep(Which);
}

void ASatPlayerController::Say(const FString& Text)
{
	const FString T = Text.TrimStartAndEnd().Left(140);
	if (!T.IsEmpty()) ServerSay(T);
}

void ASatPlayerController::Leave() { if (USatOnline* O = USatOnline::Get(this)) O->Leave(TEXT("")); }

void ASatPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText& Reason)
{
	if (USatOnline* O = USatOnline::Get(this)) O->Leave(Reason.IsEmpty() ? FString(TEXT("The host closed the planet.")) : Reason.ToString());
}

// ---------------------------------------------------------------- from the host

void ASatPlayerController::ClientNote_Implementation(const FString& Text) { Note(Text); }
void ASatPlayerController::ClientPutAt_Implementation(FVector_NetQuantizeNormal Dir) { if (ASatPawn* P = Angler()) P->PlaceAt(FVector(Dir)); else Berth = FVector(Dir); }
void ASatPlayerController::ClientAway_Implementation(double Seconds, const FSatPurse& Got, double Mass) { if (Ui) Ui->ShowAway(Seconds, Got, Mass); }
void ASatPlayerController::ClientGrabbed_Implementation(int32 Id)
{
	if (ASatPawn* P = Angler()) P->StartCarry(Id);
	if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("pickup"), 0.7f);
}
void ASatPlayerController::ClientSaid_Implementation(int32 Slot, const FString& Name, const FString& Text)
{
	if (Ui) Ui->AddChat(Slot, Name, Text);
	if (USatAudio* A = USatAudio::Get(this)) A->Ui(TEXT("ui_hover"), 0.6f, 1.3f);
}

// ---------------------------------------------------------------- to the host

void ASatPlayerController::ServerAsk_Implementation(ESatAsk What, int32 A, int32 B)
{
	ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>();
	ASatGameState* G = State();
	if (!M || !G || !G->bPlaying) return;
	const bool bHost = IsLocalController();
	if (G->Nova.bActive && What != ESatAsk::Sector && What != ESatAsk::Perk && What != ESatAsk::Hat && What != ESatAsk::Trade && What != ESatAsk::Kick) return;
	B = FMath::Clamp(B, 0, 1000);
	switch (What)
	{
	case ESatAsk::Upgrade: if (A >= 0 && A < SatNumUpgrades) M->BuyUpgrade(this, (ESatUpgrade)A, B); break;
	case ESatAsk::Machine: if (A > 0 && A < SatNumMachines) M->BuyLevels(this, (ESatMachine)A, B); break;
	case ESatAsk::Star: if (A >= 0 && A < SatNumChart) M->BuyStar(this, A); break;
	case ESatAsk::Brighten: if (A >= 0 && A < SatNumConstellations) M->Brighten(this, A); break;
	case ESatAsk::Perk: if (A >= 0 && A < SatNumNebula) M->BuyPerk(this, A); break;
	case ESatAsk::Lure: if (A > 0 && A < SatNumLures) M->HangLure(this, (ESatLure)A); break;
	case ESatAsk::Scrap: M->Scrap(this, A); break;
	case ESatAsk::Whopper: M->CallWhopper(this); break;
	case ESatAsk::Trade: if (A >= 0 && A < SatNumTrades) M->SetTrade(this, (ESatTrade)A); break;
	case ESatAsk::Hat: M->SetHat(this, A); break;
	case ESatAsk::Ability: M->Ability(this); break;
	case ESatAsk::Contract: M->SwapContract(this, A); break;
	case ESatAsk::Nova: if (bHost && FSatRules::NovaPossible(G->Run)) M->StartNova(false); break;
	case ESatAsk::Sector: if (bHost) M->ChooseSector(A); break;
	case ESatAsk::DropMoon: if (const ASatPawn* P = Angler(); P && G->Sky) G->Sky->DropMoon(A, P->Place()); break;
	case ESatAsk::Kick:
		if (bHost && M->GameSession)
			if (const ASatPlayerState* S = G->PlayerInSlot(A)) if (APlayerController* C = S->GetPlayerController(); C && !C->IsLocalController()) M->GameSession->KickPlayer(C, FText::FromString(TEXT("The host sent you home.")));
		break;
	}
}

void ASatPlayerController::ServerGrab_Implementation(int32 Id) { if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->Grab(this, Id); }
void ASatPlayerController::ServerSetDown_Implementation(int32 Id, FVector_NetQuantizeNormal Dir, float Yaw) { if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->SetDown(this, Id, FVector(Dir), Yaw); }
void ASatPlayerController::ServerPlace_Implementation(uint8 Kind, FVector_NetQuantizeNormal Dir, float Yaw) { if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->Place(this, (ESatMachine)Kind, FVector(Dir), Yaw); }
void ASatPlayerController::ServerSheep_Implementation(int32 Which) { if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->PatSheep(this, Which); }

void ASatPlayerController::ServerSay_Implementation(const FString& Text)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const ASatPlayerState* P = GetPlayerState<ASatPlayerState>();
	if (!P || Now - LastSay < 0.35) return;
	LastSay = Now;
	const FString T = Text.TrimStartAndEnd().Left(140);
	if (T.IsEmpty()) return;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (ASatPlayerController* C = Cast<ASatPlayerController>(It->Get())) C->ClientSaid(P->Slot, P->GetPlayerName(), T);
}

void ASatPlayerController::ServerHeave_Implementation(bool bGood)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsLocalController() && Now - LastHeave < 0.35) return;
	if (!IsLocalController()) LastHeave = Now;
	if (ASatGameState* G = State(); G && G->Sky) G->Sky->HeaveHit(bGood ? 1.f : 0.25f);
}

void ASatPlayerController::NoteSquashed() { if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->Squashed(this); }
