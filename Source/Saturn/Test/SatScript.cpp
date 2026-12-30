#include "Test/SatScript.h"

#include "Core/SatSave.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/SatGameMode.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "DynamicRHI.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/SatOnline.h"
#include "RenderTimer.h"
#include "Saturn.h"
#include "Test/SatBot.h"
#include "UI/SatUi.h"
#include "UnrealClient.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"

bool USatScript::bCamera = false;
FString USatScript::Version;
FVector USatScript::CameraAt = FVector::ZeroVector;
FVector USatScript::CameraTo = FVector::ZeroVector;
float USatScript::CameraFov = 60.f;

/** Other numbers for one test run: -tune=s0.grow=6.4,rod.cost=0.8,machines.base=2 */
static void Tune(const FString& Params)
{
	FString All;
	if (!FParse::Value(*Params, TEXT("tune="), All, false)) return;
	TArray<FString> Parts;
	All.ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		FString K, V, Who, What;
		if (!Part.Split(TEXT("="), &K, &V) || !K.Split(TEXT("."), &Who, &What)) continue;
		const double X = FCString::Atod(*V);
		bool bDone = false;
		if (Who == TEXT("crew") && What == TEXT("mass")) { FSatRules::CrewMass = X; bDone = true; }
		if (Who == TEXT("crew") && What == TEXT("tough")) { FSatRules::CrewTough = X; bDone = true; }
		if (Who.Len() == 2 && Who[0] == TEXT('s') && FChar::IsDigit(Who[1]))
		{
			FSatSectorDef& S = const_cast<FSatSectorDef&>(FSatData::Sector(Who[1] - TEXT('0')));
			if (What == TEXT("mul")) { S.HeftMul = X; bDone = true; }
			if (What == TEXT("grow")) { S.HeftGrow = X; bDone = true; }
			if (What == TEXT("loot")) { S.LootGrow = X; bDone = true; }
			if (What == TEXT("base")) { S.LootBase = X; bDone = true; }
			if (What == TEXT("gain")) { S.Grow = X; bDone = true; }
			if (What == TEXT("tough")) { S.WhopperToughness = X; bDone = true; }
		}
		for (int32 u = 0; u < SatNumUpgrades; ++u)
		{
			FSatUpgradeDef& D = const_cast<FSatUpgradeDef&>(FSatData::Upgrade((ESatUpgrade)u));
			if (Who != D.Id) continue;
			if (What == TEXT("growth")) { D.Growth = X; bDone = true; }
			if (What == TEXT("cost")) { D.Cost = D.Cost * X; bDone = true; }
		}
		for (int32 m = 0; m < SatNumMachines; ++m)
		{
			FSatMachineDef& D = const_cast<FSatMachineDef&>(FSatData::Machine((ESatMachine)m));
			if (Who != D.Id && Who != TEXT("machines")) continue;
			if (What == TEXT("base")) { D.Base = X; bDone = true; }
			if (What == TEXT("growth")) { D.Growth = X; bDone = true; }
			if (What == TEXT("cost")) { D.Cost = D.Cost * X; bDone = true; }
		}
		if (!bDone) UE_LOG(LogSaturn, Error, TEXT("SCRIPT does not know %s"), *K);
	}
}

bool USatScript::ShouldCreateSubsystem(UObject* Outer) const
{
	FString F;
	return FParse::Value(FCommandLine::Get(), TEXT("satscript="), F) && Super::ShouldCreateSubsystem(Outer);
}

void USatScript::Initialize(FSubsystemCollectionBase& C)
{
	Super::Initialize(C);
	FString File, Text;
	FParse::Value(FCommandLine::Get(), TEXT("satscript="), File);
	Tune(FCommandLine::Get());
	if (!FParse::Value(FCommandLine::Get(), TEXT("satout="), OutDir)) OutDir = FPaths::ProjectSavedDir() / TEXT("Shots");
	// several players on one computer share one settings file, so a test can give them different names
	FString Who;
	if (FParse::Value(FCommandLine::Get(), TEXT("satname="), Who)) USatSettings::Get()->Name = Who;
	FParse::Value(FCommandLine::Get(), TEXT("satver="), Version);
	FParse::Value(FCommandLine::Get(), TEXT("saturl="), Goal);
	if (!FFileHelper::LoadFileToString(Text, *File)) { UE_LOG(LogSaturn, Error, TEXT("SCRIPT cannot read %s"), *File); return; }
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	double At = 0.0;
	for (FString L : Lines)
	{
		L.TrimStartAndEndInline();
		if (L.IsEmpty() || L[0] == TEXT('#')) continue;
		TArray<FString> W;
		L.ParseIntoArrayWS(W);
		if (W.Num() < 2) continue;
		if (!FChar::IsDigit(W[0][0]) && W[0][0] != TEXT('+')) { UE_LOG(LogSaturn, Error, TEXT("SCRIPT a line without a time: %s"), *L); continue; }
		// "+2" is two seconds after the step before, "12" is a time since the start
		At = W[0][0] == TEXT('+') ? At + FCString::Atod(*W[0].Mid(1)) : FCString::Atod(*W[0]);
		FStep S;
		S.At = At;
		S.Command = W[1];
		for (int32 i = 2; i < W.Num(); ++i) S.Args.Add(W[i]);
		Steps.Add(S);
	}
	UE_LOG(LogSaturn, Display, TEXT("SCRIPT %d steps from %s"), Steps.Num(), *File);
}

void USatScript::Say(const FString& Text)
{
	const FString Line = FString::Printf(TEXT("SCRIPT %7.2f %s"), Clock, *Text);
	UE_LOG(LogSaturn, Display, TEXT("%s"), *Line);
	// the finished game writes no log of its own
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *(OutDir / TEXT("script.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void USatScript::Tick(float Dt)
{
	const UWorld* W = GetWorld();
	if (!W || !W->HasBegunPlay()) return;
	if (!Goal.IsEmpty())
	{
		Leaving = W;
		GEngine->SetClientTravel(GetWorld(), *Goal, TRAVEL_Absolute);
		Goal.Reset();
	}
	if (Leaving.IsValid() && Leaving.Get() == W) return;
	Clock += Dt;
	const double Real = FPlatformTime::Seconds(), Took = (Real - LastReal) * 1000.0;
	LastReal = Real;
	if (bMeasuring)
	{
		// real time: the engine's own step is capped at 400 ms
		Frames.Add((float)Took);
		if (Took > 25.0) Say(FString::Printf(TEXT("SLOW %.0f ms, game %.1f draw %.1f gpu %.1f"), Took, FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())));
		SumGame += FPlatformTime::ToMilliseconds(GGameThreadTime);
		SumDraw += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		SumGpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	}
	for (int32 i = Held.Num() - 1; i >= 0; --i) if (Clock >= Held[i].Until) { const FKey Key = Held[i].Key; Held.RemoveAt(i); Button(Key, false, 0.f); }
	if (AimLeft > 0.f) { AimLeft -= Dt; Steer(Dt); }
	if (SwingLeft > 0.f)
	{
		SwingLeft -= Dt;
		const ASatPlayerController* C = Cast<ASatPlayerController>(W->GetFirstPlayerController());
		if (ASatPawn* P = C ? C->Angler() : nullptr) { Steer(Dt); P->Input.bReel = SwingLeft > 0.f; if (P->Fish == ASatPawn::EFish::Idle) P->Input.bReelHit = true; }
	}
	if (NextAct < Acts.Num()) { const TFunction<void()> F = Acts[NextAct++]; F(); if (NextAct >= Acts.Num()) { Acts.Reset(); NextAct = 0; } }
	while (Next < Steps.Num() && Steps[Next].At <= Clock) { const FStep S = Steps[Next++]; Run(S); }
	if (WatchEvery > 0.0 && Clock >= WatchNext) { WatchNext = Clock + WatchEvery; Watch(); }
	if (!KeepEach.IsEmpty())
		if (const ASatGameState* G = W->GetGameState<ASatGameState>(); G && !G->Nova.bActive && G->Run.Sector != Trip) { Trip = G->Run.Sector; Keep(FString::Printf(TEXT("%s_%d"), *KeepEach, Trip + 1)); }
}

bool USatScript::Keep(const FString& Name)
{
	const ASatGameState* G = GetWorld()->GetGameState<ASatGameState>();
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Runs") / Name + TEXT(".json");
	FSatWorldFile F;
	FString Text;
	F.Run = G->Run; F.Meta = G->Meta; F.Name = Name;
	const bool bDone = FJsonObjectConverter::UStructToJsonObjectString(FSatWorldFile::StaticStruct(), &F, Text, 0, 0) && FFileHelper::SaveStringToFile(Text, *Path);
	Say(FString::Printf(TEXT("  kept %s: %d"), *Path, bDone));
	return bDone;
}

void USatScript::Heared(ESatNews Kind, const FString& Text, double Value)
{
	const ASatGameState* G = Heard.Get();
	static const TMap<ESatNews, const TCHAR*> Names = { { ESatNews::Star, TEXT("star") }, { ESatNews::Built, TEXT("built") }, { ESatNews::Constellation, TEXT("constellation") }, { ESatNews::Event, TEXT("event") }, { ESatNews::Frenzy, TEXT("frenzy") },
		{ ESatNews::Record, TEXT("record") }, { ESatNews::ContractDone, TEXT("contract") }, { ESatNews::Feat, TEXT("feat") }, { ESatNews::Rank, TEXT("rank") }, { ESatNews::Moon, TEXT("moon") }, { ESatNews::Unlock, TEXT("unlock") }, { ESatNews::WhopperCome, TEXT("WHOPPER COMES") },
		{ ESatNews::WhopperDown, TEXT("WHOPPER DOWN") }, { ESatNews::WhopperGone, TEXT("WHOPPER GONE") }, { ESatNews::Giant, TEXT("giant") }, { ESatNews::Snapped, TEXT("snapped") } };
	if (const TCHAR* const* N = Names.Find(Kind); N && G) Say(FString::Printf(TEXT("  NEWS %.0f %s %s"), G->Now(), *N, *Text));
}

FString USatScript::Doing() const
{
	const ASatGameState* G = GetWorld()->GetGameState<ASatGameState>();
	FString Out = FString::Printf(TEXT("whopper %d event %d"), (int32)G->Sky->Whopper.Phase, (int32)G->Event);
	for (TActorIterator<ASatPawn> It(GetWorld()); It; ++It)
		Out += FString::Printf(TEXT(" | %d: fish %d things %d strain %.2f reel %d moor %d flat %d far %.0f on %d bodies %d"), It->Slot(), (int32)It->Fish, It->Things, It->Strain, It->Input.bReel, It->Input.bMoor, It->IsFlat(), It->Ball.Size() - G->Radius(), It->On, G->Sky->Bodies.Items.Num());
	return Out;
}

void USatScript::Watch()
{
	ASatGameState* G = GetWorld()->GetGameState<ASatGameState>();
	ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>();
	if (!G || !M || !G->Sky) return;
#if !UE_BUILD_SHIPPING
	ASatGameMode::FProbe& B = M->Probe;
	const double Hn = FMath::Max(1, B.Hauls), Span = FMath::Max(1.0, G->Now() - B.Since), Grew = FMath::Loge(FMath::Max(1.0, G->Run.Mass)) - B.Grew, All = FMath::Max(1e-9, B.SideLoot + B.Loot + B.Idle);
	const FSatStats& S = G->Stats;
	Say(FString::Printf(TEXT("W %5.1f min s%d T%5.2f | %.2f tenfolds/min | haul %4.1f s %2.0f/%2.0f full %3.0f%% torn %d +%2.0f%% raw %.2g | $%.2g side %2.0f%% idle %2.0f%% | side mass %2.0f%% | power %.2f | stars %d rod %d line %d machines %d (%d levels) moons %d | frenzies %d best %d novas %d fps %.0f | %s"),
		G->Run.Seconds / 60.0, G->Run.Sector + 1, G->Run.Decade(), Grew / 2.302585 / Span * 60.0, Span / Hn, B.Things / Hn, B.Line / Hn, 100.0 * B.Full / Hn, B.Torn, 100.0 * (FMath::Exp(B.Mass / Hn) - 1.0), FMath::Exp(B.Raw / Hn), FMath::Exp(B.Pay / Hn), 100.0 * B.SideLoot / All, 100.0 * B.Idle / All,
		100.0 * B.SideMass / FMath::Max(1e-9, Grew), S[ESatStat::Power] * 1.6 / FSatRules::Heft(G->Run, FMath::Max(0.0, G->Run.Decade())), (int32)FMath::CountBits64(G->Run.Chart), G->Run.Level(ESatUpgrade::Rod), G->Run.Level(ESatUpgrade::Line), G->Run.Placed.Num() - 1,
		[&] { int32 N = 0; for (int32 m = 1; m < SatNumMachines; ++m) N += G->Run.Level((ESatMachine)m); return N; }(), G->Run.Moons.Num(), G->Meta.TotalFrenzies, G->Run.BestHaul, (int32)G->Meta.Novas, 1000.f / FMath::Max(0.1f, FPlatformTime::ToMilliseconds(GGameThreadTime)), *Doing()));
	B = ASatGameMode::FProbe(); B.Since = G->Now(); B.Grew = FMath::Loge(FMath::Max(1.0, G->Run.Mass));
#endif
}

void USatScript::Steer(float Dt)
{
	const ASatPlayerController* C = Cast<ASatPlayerController>(GetWorld()->GetFirstPlayerController());
	ASatPawn* P = C ? C->Angler() : nullptr;
	const ASatGameState* G = C ? C->State() : nullptr;
	if (!P || !G || !G->Sky) return;
	if (AimMoon >= 0)
	{
		// at a moon, or at the planet from up there; with a click as soon as that would do something
		const FVector Here = P->Place(), Spot = SatMath::Walk(Here, SatMath::Tangent(P->Fwd, Here), 12.0 / G->Radius());
		const bool bMoon = AimMoon < 8;
		FSatBot::AimAt(*P, (bMoon ? G->Sky->MoonAt(AimMoon, G->Now()) : Spot * G->Ground(Spot)) * SatM, Dt, 6.f);
		FVector Ground;
		double Far = 0.0;
		const bool bNow = bMoon ? P->MoonAhead == AimMoon + 1 : P->On > 0 && !P->LockId && P->AimGround(Ground, P->LineReach(), &Far) && Far < P->LineReach();
		if (bAimClick && bNow && P->Fish == ASatPawn::EFish::Idle) { bAimClick = false; Say(TEXT("click")); Held.Add({ EKeys::LeftMouseButton, Clock + 0.1, 1.f }); Button(EKeys::LeftMouseButton, true, 1.f); }
		return;
	}
	const FSatBody* B = G->Sky->Find(AimId);
	if (!B || B->State != ESatBodyState::Free || B->Hp <= 0.f)
	{
		double Best = 1e9;
		for (const FSatBody& X : G->Sky->Bodies.Items)
		{
			if (X.State != ESatBodyState::Free || X.Hp <= 0.f || X.Shown < 0.5f) continue;
			const FVector To = X.View - P->CameraLocation;
			const double Far = To.Size() / SatM * 0.3 + SatMath::Angle(To.GetSafeNormal(), P->AimDir()) * 40.0;
			if (Far < Best && (To.GetSafeNormal() | P->Dir) > 0.1) { Best = Far; B = &X; }
		}
		AimId = B ? B->Id : 0;
	}
	if (B) FSatBot::AimAt(*P, B->View, Dt, 6.f);
}

void USatScript::Button(const FKey& Key, bool bDown, float Value)
{
	FSlateApplication& A = FSlateApplication::Get();
	const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
	if (Key.IsAxis1D()) A.OnControllerAnalog(Key.GetFName(), User, Device, bDown ? Value : 0.f);
	else if (Key.IsGamepadKey()) { if (bDown) A.OnControllerButtonPressed(Key.GetFName(), User, Device, false); else A.OnControllerButtonReleased(Key.GetFName(), User, Device, false); }
	else if (Key.IsMouseButton())
	{
		const FPointerEvent E(0, FSlateApplication::CursorPointerIndex, FVector2f(Finger), FVector2f(Finger), bDown ? TSet<FKey>{ Key } : TSet<FKey>{}, Key, 0.f, FModifierKeysState());
		if (bDown) A.ProcessMouseButtonDownEvent(nullptr, E); else A.ProcessMouseButtonUpEvent(E);
	}
	else { const FKeyEvent E(Key, FModifierKeysState(), 0, false, 0, 0); if (bDown) A.ProcessKeyDownEvent(E); else A.ProcessKeyUpEvent(E); }
}

bool USatScript::Hands(const FStep& S, ASatPlayerController* C, const FString& All)
{
	if (!FSlateApplication::IsInitialized() || !C || !C->Ui) return false;
	const TWeakPtr<SSatRoot> Ui = C->Ui;
	const FString& K = S.Command;
	auto Pointer = [this](const FVector2D& To, const TSet<FKey>& Held, const FKey& Key, float Wheel) { const FVector2D Was = Finger; Finger = To; return FPointerEvent(0, FSlateApplication::CursorPointerIndex, FVector2f(To), FVector2f(Was), Held, Key, Wheel, FModifierKeysState()); };
	auto Move = [this, Ui, Pointer](FVector2D P, bool bHeld) { Acts.Add([Ui, Pointer, P, bHeld]() { if (const TSharedPtr<SSatRoot> R = Ui.Pin()) FSlateApplication::Get().ProcessMouseMoveEvent(Pointer(R->ToScreen(P), bHeld ? TSet<FKey>{ EKeys::LeftMouseButton } : TSet<FKey>{}, EKeys::Invalid, 0.f)); }); };
	auto Press = [this, Pointer](bool bDown) { Acts.Add([this, Pointer, bDown]() { if (bDown) FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, Pointer(Finger, { EKeys::LeftMouseButton }, EKeys::LeftMouseButton, 0.f)); else FSlateApplication::Get().ProcessMouseButtonUpEvent(Pointer(Finger, {}, EKeys::LeftMouseButton, 0.f)); }); };
	auto Wait = [this](int32 N) { for (int32 i = 0; i < N; ++i) Acts.Add([]() {}); };
	const FVector2D A(Num(S, 0), Num(S, 1));
	if (K == TEXT("mouse")) { Move(A, false); return true; }
	if (K == TEXT("aim") && (All.StartsWith(TEXT("moon")) || All.StartsWith(TEXT("planet")))) { const bool bMoon = All.StartsWith(TEXT("moon")); AimMoon = bMoon ? (int32)Num(S, 1) : 99; AimLeft = (float)Num(S, bMoon ? 2 : 1, 5.0); bAimClick = All.Contains(TEXT("click")); return true; }
	if (K == TEXT("aim")) { AimLeft = (float)Num(S, 0, 3.0); AimId = 0; AimMoon = -1; return true; }
	// hold <key> [seconds] [value of a stick]
	if (K == TEXT("hold") && S.Args.Num()) { const FKey Key(*S.Args[0]); const float V = (float)Num(S, 2, 1.0); Held.Add({ Key, Clock + Num(S, 1, 0.1), V }); Button(Key, true, V); return true; }
	// turn <right> <down> [frames]: moves the mouse by that many counts a frame while the game has it
	if (K == TEXT("turn")) { const int32 N = (int32)Num(S, 2, 10.0); for (int32 i = 0; i < N; ++i) Acts.Add([this, A]() { FSlateApplication::Get().ProcessMouseMoveEvent(FPointerEvent(0, FSlateApplication::CursorPointerIndex, FVector2f(Finger), FVector2f(Finger), FVector2f(A), TSet<FKey>(), FModifierKeysState())); }); return true; }
	if (K == TEXT("click")) { Move(A, false); Wait(2); Press(true); Wait(2); Press(false); Wait(2); return true; }
	if (K == TEXT("drag"))
	{
		const FVector2D B(Num(S, 2), Num(S, 3));
		Move(A, false); Wait(2); Press(true);
		for (int32 i = 1; i <= 8; ++i) Move(FMath::Lerp(A, B, i / 8.0), true);
		Press(false); Wait(2);
		return true;
	}
	if (K == TEXT("wheel")) { Move(A, false); Wait(1); const float W = (float)Num(S, 2, -1.0); Acts.Add([this, Pointer, W]() { FSlateApplication::Get().ProcessMouseWheelOrGestureEvent(Pointer(Finger, {}, EKeys::Invalid, W), nullptr); }); return true; }
	if (K == TEXT("key"))
	{
		const FKey Key(*S.Args[0]);
		const bool bCtrl = S.Args.Num() > 1 && S.Args[1] == TEXT("ctrl");
		const FKeyEvent E(Key, FModifierKeysState(false, false, bCtrl, false, false, false, false, false, false), 0, false, 0, 0);
		Acts.Add([E]() { FSlateApplication::Get().ProcessKeyDownEvent(E); });
		Wait(1);
		Acts.Add([E]() { FSlateApplication::Get().ProcessKeyUpEvent(E); });
		return true;
	}
	if (K == TEXT("type")) { for (const TCHAR Ch : All) Acts.Add([Ch]() { FSlateApplication::Get().ProcessKeyCharEvent(FCharacterEvent(Ch, FModifierKeysState(), 0, false)); }); return true; }
	return false;
}

void USatScript::Run(const FStep& S)
{
	UWorld* W = GetWorld();
	ASatPlayerController* C = Cast<ASatPlayerController>(W->GetFirstPlayerController());
	ASatPawn* P = C ? C->Angler() : nullptr;
	ASatGameState* G = ASatGameState::Get(W);
	ASatGameMode* M = W->GetAuthGameMode<ASatGameMode>();
	const FString& K = S.Command;
	const FString A0 = S.Args.Num() ? S.Args[0] : FString();
	FString All = FString::Join(S.Args, TEXT(" "));
	Say(FString::Printf(TEXT("%s %s"), *K, *All));

	if (K == TEXT("quit")) { FPlatformMisc::RequestExit(false); return; }
	if (K == TEXT("exec")) { GEngine->Exec(W, *All); return; }
	if (K == TEXT("shot"))
	{
		IFileManager::Get().MakeDirectory(*OutDir, true);
		FScreenshotRequest::RequestScreenshot(OutDir / A0 + TEXT(".png"), true, false);
		return;
	}
	if (K == TEXT("mode")) { USatSettings* X = USatSettings::Get(); X->WindowMode = (int32)Num(S, 0, 1.0); X->Apply(true); return; }
	if (K == TEXT("window"))
	{
		FIntPoint Size(0, 0);
		if (GEngine->GameViewport && GEngine->GameViewport->Viewport) Size = GEngine->GameViewport->Viewport->GetSizeXY();
		Say(FString::Printf(TEXT("WINDOW mode %d draws %d x %d, full screen %d, in front %d, limit %.0f fps"), USatSettings::Get()->WindowMode, Size.X, Size.Y, GEngine->GameViewport && GEngine->GameViewport->Viewport && GEngine->GameViewport->Viewport->IsFullscreen() ? 1 : 0, FApp::HasFocus() ? 1 : 0, GEngine->GetMaxFPS()));
		return;
	}
	if (K == TEXT("camera"))
	{
		// a place and a target in metres, or "off"
		bCamera = A0 != TEXT("off");
		if (bCamera) { CameraAt = FVector(Num(S, 0), Num(S, 1), Num(S, 2)) * SatM; CameraTo = FVector(Num(S, 3), Num(S, 4), Num(S, 5)) * SatM; CameraFov = (float)Num(S, 6, 60.0); }
		return;
	}
	if (K == TEXT("view"))
	{
		// a machine from the sunny side, or "moon n", "sheep", "body": view kind [distance] [height]
		FVector D(0, 0, 1);
		double Tall = 9.0, Lift = 0.0;
		if (A0 == TEXT("moon")) { const FVector C2 = G->Sky->MoonAt((int32)Num(S, 1), G->Now()); D = C2.GetSafeNormal(); Lift = C2.Size() - G->Ground(D) - 4.0; Tall = 8.0; }
		else if (A0 == TEXT("sheep")) { const ASatMachines* Yard = ASatMachines::Get(this); if (!Yard || !Yard->SheepCount()) return; D = Yard->SheepAt((int32)Num(S, 1)).GetSafeNormal(); Tall = 2.0; }
		else if (const FSatPlaced* X = G->Run.Placed.FindByPredicate([&](const FSatPlaced& Q) { return Q.Type == (uint8)Num(S, 0); })) { D = FVector(X->Dir).GetSafeNormal(); Tall = FSatData::Machine(X->Machine()).Height; }
		const FVector Foot = D * (G->Ground(D) + Lift);
		const FVector Out = SatMath::Tangent(FVector(0.55, 0.45, 0.70), D);
		const double Far = Tall * 1.05 + 4.5;
		CameraAt = (Foot + Out * Far + D * (Tall * 0.62 + 1.0)) * SatM;
		CameraTo = (Foot + D * Tall * 0.45) * SatM;
		CameraFov = 60.f;
		bCamera = true;
		return;
	}
	if (K == TEXT("perf"))
	{
		if (A0 == TEXT("start")) { Frames.Reset(); SumGame = SumDraw = SumGpu = 0.0; bMeasuring = true; return; }
		bMeasuring = false;
		if (!Frames.Num()) return;
		TArray<float> F = Frames;
		F.Sort();
		double Sum = 0.0;
		for (float X : F) Sum += X;
		auto At = [&F](double Q) { return F[FMath::Clamp((int32)(Q * (F.Num() - 1)), 0, F.Num() - 1)]; };
		Say(FString::Printf(TEXT("PERF %s frames %d mean %.2f ms (%.0f fps) median %.2f p95 %.2f p99 %.2f worst %.2f | game %.2f draw %.2f gpu %.2f"), S.Args.Num() > 1 ? *S.Args[1] : TEXT(""), F.Num(), Sum / F.Num(), 1000.0 * F.Num() / Sum, At(0.5), At(0.95), At(0.99), F.Last(), SumGame / F.Num(), SumDraw / F.Num(), SumGpu / F.Num()));
		return;
	}
	if (K == TEXT("status"))
	{
		if (!G) return;
		Say(FString::Printf(TEXT("STATUS net %d crew %d mass %s purse %s things %d hauls %d best %d streak %.1f fever %.2f frenzies %d bodies %d machines %d stars %d time %.2f snaps %d sector %d novas %d rod %d mem %d MB fps %.0f"), (int32)W->GetNetMode(), G->Crew(), *SatFormat::Mass(G->Run.Mass), *SatFormat::Number(G->Run.Purse.Sum()),
			G->Run.Catches, G->Run.Hauls, G->Run.BestHaul, G->Streak, G->Fever, G->Meta.TotalFrenzies, G->Sky ? G->Sky->Bodies.Items.Num() : -1, G->Run.Placed.Num(), (int32)FMath::CountBits64(G->Run.Chart), G->Now(), G->Run.Snaps, G->Run.Sector + 1, (int32)G->Meta.Novas, G->Run.Level(ESatUpgrade::Rod), (int32)(FPlatformMemory::GetStats().UsedPhysical >> 20), 1000.f / FMath::Max(0.1f, FPlatformTime::ToMilliseconds(GGameThreadTime))));
#if !UE_BUILD_SHIPPING
		if (M)
		{
			ASatGameMode::FProbe& B = M->Probe;
			const double Hn = FMath::Max(1, B.Hauls), Span = FMath::Max(1.0, G->Now() - B.Since), Grew = FMath::Loge(FMath::Max(1.0, G->Run.Mass)) - B.Grew;
			Say(FString::Printf(TEXT("  PROBE one haul in %.1f s, %.0f of %.0f things, %.0f%% full, %d torn, raw %.2g, +%.0f%%, $%.2g | besides: %.0f things a haul, loot %.0f%%, mass %.0f%% (slams %.0f%%) | power %.2g | %.2f tenfolds a minute"), Span / Hn, B.Things / Hn, B.Line / Hn, 100.0 * B.Full / Hn, B.Torn, FMath::Exp(B.Raw / Hn), 100.0 * (FMath::Exp(B.Mass / Hn) - 1.0), FMath::Exp(B.Pay / Hn),
				B.Sides / Hn, 100.0 * B.SideLoot / FMath::Max(1e-9, B.SideLoot + B.Loot), 100.0 * B.SideMass / FMath::Max(1e-9, Grew), 100.0 * B.Mass / FMath::Max(1e-9, Grew), G->Stats[ESatStat::Power] * 1.6 / FSatRules::Heft(G->Run, FMath::Max(0.0, G->Run.Decade())), Grew / 2.302585 / Span * 60.0));
			B = ASatGameMode::FProbe(); B.Since = G->Now(); B.Grew = FMath::Loge(FMath::Max(1.0, G->Run.Mass));
		}
#endif
		if (C->Bot && P) Say(TEXT("  ") + C->Bot->Report(*P));
		for (APlayerState* X : G->PlayerArray) if (const ASatPlayerState* Q = Cast<ASatPlayerState>(X))
		{
			const ASatPawn* Pn = Q->GetPawn<ASatPawn>();
			Say(FString::Printf(TEXT("  player %d %s trade %d things %d full %d best %d squashed %d ping %.0f at %s"), Q->Slot, *Q->GetPlayerName(), Q->Trade, Q->Catches, Q->Fulls, Q->Best, Q->Squashed, Q->GetPingInMilliseconds(), Pn ? *Pn->Dir.ToCompactString() : TEXT("-")));
		}
		if (const UNetDriver* D = W->GetNetDriver())
		{
			FString Lines;
			for (const UNetConnection* N : D->ClientConnections) if (N) Lines += FString::Printf(TEXT(" [out %d in %d B/s, lag %.0f ms, queue %d]"), N->OutBytesPerSecond, N->InBytesPerSecond, N->AvgLag * 1000.0, N->QueuedBits / 8);
			if (const UNetConnection* N = D->ServerConnection) Lines += FString::Printf(TEXT(" [out %d in %d B/s, lag %.0f ms, queue %d]"), N->OutBytesPerSecond, N->InBytesPerSecond, N->AvgLag * 1000.0, N->QueuedBits / 8);
			Say(TEXT("  traffic") + Lines);
		}
		if (P) Say(FString::Printf(TEXT("  me fwd %s pitch %.1f high %.2f speed %.2f tool %d lock %d fish %d things %d strain %.2f ball %.1f m/s zoom %.2f pad %d on %d tilt %.0f"), *P->Fwd.ToCompactString(), P->Pitch, P->Height, P->Vel.Size(), (int32)P->Tool, P->LockId, (int32)P->Fish, P->Things, P->Strain, P->BallVel.Size(), P->Zoom, C->UsingPad(), P->On, FMath::RadiansToDegrees(SatMath::Angle(P->Dir, P->Place()))));
		return;
	}
	if (!C || !G) { Say(TEXT("  nothing to act on")); return; }
	if (Hands(S, C, All)) return;
	if (K == TEXT("away")) { FSatPurse X; for (int32 i = 0; i < SatNumRes; ++i) X.V[i] = 1234.0 * FMath::Pow(7.0, (double)i); C->ClientAway(Num(S, 0, 27000.0), X, G->Run.Mass * 0.31); return; }
	if (K == TEXT("ui")) { const USatOnline* On = USatOnline::Get(C); Say(FString::Printf(TEXT("UI title '%s' busy %d mouse %d at %.0f %.0f panel %d typing %d hot %u name '%s'"), On ? *On->TitleNotice() : TEXT(""), On && On->Busy(), C->Ui && C->Ui->WantsMouse(), C->Ui ? C->Ui->PointerNow().X : 0.f, C->Ui ? C->Ui->PointerNow().Y : 0.f, C->Ui && C->Ui->IsPanelOpen(), C->Ui && C->Ui->IsTyping(), C->Ui ? C->Ui->HotNow() : 0, *USatSettings::Get()->Name)); return; }

	if (K == TEXT("card") && G->Sky)
	{
		FSatCatch X;
		X.Species = (uint8)Num(S, 0); X.Variant = (uint8)Num(S, 1); X.Grade = (uint8)Num(S, 2, 2.0); X.Flags = (uint8)Num(S, 3); X.Things = (uint8)Num(S, 4, 9.0); X.Whip = (float)Num(S, 5);
		X.Line = 9; X.Mul = 3.7f; X.Kinds[0] = 4; X.Kinds[2] = 3; X.Kinds[4] = 2;
		X.Gain = 8.17e5; X.Loot.V[0] = 2.84e6; X.Loot.V[2] = 1.02e6; X.Loot.V[4] = 5.61e6;
		if (const ASatPlayerState* Q = C->GetPlayerState<ASatPlayerState>()) X.Slot = Q->Slot;
		if (G->Run.Hauls < 1) G->Run.Hauls = 1;
		G->Sky->OnCatch.Broadcast(X);
		return;
	}

	// ---- this player
	if (K == TEXT("look") && P) { P->Pitch = (float)Num(S, 0); if (S.Args.Num() > 1) P->Fwd = SatMath::Tangent(FVector(1, 0, 0.01), P->Dir).RotateAngleAxis(Num(S, 1), P->Dir); return; }
	if (K == TEXT("goto") && P && A0 == TEXT("sheep")) { const ASatMachines* Yard = ASatMachines::Get(this); if (Yard && Yard->SheepCount()) { const FVector D = Yard->SheepAt((int32)Num(S, 1)).GetSafeNormal(); P->PlaceAt(SatMath::Walk(D, SatMath::AnyTangent(D), 1.6 / G->Radius())); P->Fwd = SatMath::Tangent(D, P->Dir); } return; }
	if (K == TEXT("goto") && P) { P->PlaceAt(FVector(Num(S, 0), Num(S, 1), Num(S, 2)), (float)Num(S, 3)); return; }
	if (K == TEXT("ride") && P) { if (P->Fish == ASatPawn::EFish::Swing) P->LetGo(ESatDrop::LetGo); P->ZipToMoon((int32)Num(S, 0)); if (C->Bot) C->Bot->RideEnd = G->Now() + Num(S, 1); return; }
	if (K == TEXT("swing")) { SwingLeft = (float)Num(S, 0, 4.0); return; }
	if (K == TEXT("slam") && P) { SwingLeft = 0.f; P->Input.bReel = false; return; }
	if (K == TEXT("zoom") && P) { P->Zoom = (float)Num(S, 0, 1.0); return; }
	if (K == TEXT("panel")) { if (C->Ui) C->Ui->Open((ESatPanel)(int32)Num(S, 0)); return; }
	if (K == TEXT("close")) { if (C->Ui) C->Ui->Close(); return; }
	if (K == TEXT("menu")) { if (C->Ui) C->Ui->Back(); return; }
	if (K == TEXT("build")) { C->BeginBuild((ESatMachine)(int32)Num(S, 0, 1.0)); return; }
	if (K == TEXT("emote") && P) { P->Input.Emote = (int32)Num(S, 0, 1.0); return; }
	if (K == TEXT("ask")) { C->Ask((ESatAsk)(int32)Num(S, 0), (int32)Num(S, 1), (int32)Num(S, 2)); return; }
	if (K == TEXT("say")) { C->Say(All); return; }
	if (K == TEXT("flat") && P) { P->Flatten(); return; }
	if (K == TEXT("bot"))
	{
		if (A0 == TEXT("off")) { C->Bot.Reset(); if (P) P->Input = FSatInput(); return; }
		C->Bot = MakeShared<FSatBot>();
		C->Bot->Skill = (float)Num(S, 0, 0.75);
		C->Bot->bShop = !All.Contains(TEXT("noshop"));
		C->Bot->bFinish = All.Contains(TEXT("finish"));
		C->Bot->Roam = All.Contains(TEXT("roam")) ? 1.f : All.Contains(TEXT("stroll")) ? 0.5f : 0.f;
		return;
	}

	// ---- host only
	if (!M) { Say(TEXT("  only the host can do that")); return; }
	if (K == TEXT("mass")) { G->Run.Mass = Num(S, 0, 1000.0); G->Run.BestMass = FMath::Max(G->Run.BestMass, G->Run.Mass); G->Refresh(); G->SnapRadius(); G->Sky->Clear(); G->Sky->Fill(); if (P) P->PlaceAt(P->Dir); return; }
	if (K == TEXT("purse")) { for (double& V : G->Run.Purse.V) V = Num(S, 0); for (double& V : G->Run.Earned.V) V = FMath::Max(V, Num(S, 0)); return; }
	if (K == TEXT("levels")) { for (int32 i = 0; i < SatNumUpgrades; ++i) G->Run.Upgrades[i] = (uint16)FMath::Min(FSatData::Upgrade((ESatUpgrade)i).Max, (int32)Num(S, 0)); if (Num(S, 1) > 0.0) G->Run.Upgrades[(int32)ESatUpgrade::Rod] = (uint16)Num(S, 1); G->Refresh(); return; }
	if (K == TEXT("machines")) { for (int32 i = 1; i < SatNumMachines; ++i) G->Run.Machines[i] = (uint16)Num(S, 0, 10.0); G->Refresh(); return; }
	if (K == TEXT("place"))
	{
		// one of each, or one kind at a direction
		FRandomStream R(7);
		for (int32 m = 1; m < SatNumMachines; ++m)
			for (int32 t = 0; t < 400; ++t)
			{
				const FVector D = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(R.FRand() * 360.0, FVector(0, 0, 1)), R.FRandRange(5.5f, 14.f) / G->Radius());
				if (!FSatRules::SpotFree(G->Run, (ESatMachine)m, D, 0, G->Radius())) continue;
				FSatPlaced X;
				X.Id = G->Run.NextId++;
				X.Type = (uint8)m;
				X.Dir = D;
				X.Yaw = R.FRand() * 360.f;
				G->Run.Placed.Add(X);
				break;
			}
		G->Refresh();
		return;
	}
	if (K == TEXT("stars")) { const int32 N = (int32)Num(S, 0, 48.0); G->Run.Chart = N >= 48 ? (1ull << 48) - 1 : (1ull << N) - 1; G->Refresh(); return; }
	if (K == TEXT("perks")) { const int32 N = (int32)Num(S, 0, 33.0); G->Meta.Nebula = (1ull << FMath::Clamp(N, 0, 33)) - 1; G->Meta.Stardust = 500.0; G->Refresh(); return; }
	if (K == TEXT("almanac")) { for (int32 i = 0; i < SatNumSpecies; ++i) if (FMath::FRand() < Num(S, 0, 0.7)) { G->Meta.Caught[i * 3] = (uint16)FMath::RandRange(1, 60); if (FMath::FRand() < 0.3f) G->Meta.Caught[i * 3 + 1] = 1; if (FMath::FRand() < 0.1f) G->Meta.Caught[i * 3 + 2] = 1; } G->Refresh(); return; }
	if (K == TEXT("sector")) { G->Meta.Whoppers.SetNumZeroed(SatNumSectors); for (int32 i = 0; i < (int32)Num(S, 0); ++i) G->Meta.Whoppers[i] = 1; FSatRules::BeginRun(G->Run, G->Meta, (int32)Num(S, 0)); G->Refresh(); G->SnapRadius(); G->Sky->Clear(); G->Sky->Fill(); return; }
	if (K == TEXT("moon")) { FSatMoon X; X.Slot = (uint8)Num(S, 0); X.Species = (uint8)Num(S, 1); X.Variant = (uint8)Num(S, 2); X.Tier = (uint8)G->Run.Tier(); X.Things = 8; X.Since = G->Now() - 30.0; G->Run.Moons.Add(X); G->Refresh(); return; }
	if (K == TEXT("event")) { M->StartEvent((ESatEvent)(int32)Num(S, 0, 1.0)); return; }
	if (K == TEXT("only")) { G->Sky->OnlyClass = (int32)Num(S, 0, -1.0); G->Sky->Clear(); G->Sky->Fill(); return; }
	if (K == TEXT("fever")) { G->AddFever(Num(S, 0, 1.0) - G->Fever); return; }
	if (K == TEXT("whopper")) { G->Run.Mass = FMath::Max(G->Run.Mass, FSatRules::WhopperNeeds(G->Run) * 1.01); G->Refresh(); G->SnapRadius(); G->Sky->StartWhopper(); return; }
	if (K == TEXT("anchors")) { for (FSatBody& B : G->Sky->Bodies.Items) if (B.Is(SatBody::Anchor)) { B.Hp = (float)Num(S, 0); } return; }
	if (K == TEXT("heave")) { for (int32 i = 0; i < 40; ++i) G->Sky->HeaveHit(1.f); return; }
	if (K == TEXT("nova")) { M->StartNova(A0 == TEXT("whopper")); return; }
	if (K == TEXT("speed")) { W->GetWorldSettings()->SetTimeDilation((float)FMath::Clamp(Num(S, 0, 1.0), 0.1, 20.0)); return; }
	if (K == TEXT("choose")) { M->ChooseSector((int32)Num(S, 0)); return; }
	if (K == TEXT("wish")) { if (P) G->Sky->Wish(P->Dir); return; }
	if (K == TEXT("dust")) { G->Meta.Stardust = Num(S, 0); G->Meta.Pearls = (int32)Num(S, 0); return; }
	if (K == TEXT("streak")) { G->Streak = (float)Num(S, 0); G->StreakEnd = G->Now() + 60.0; return; }
	if (K == TEXT("save")) { M->Save(); return; }
	if (K == TEXT("keepeach")) { KeepEach = A0; return; }
	if (K == TEXT("friends"))
	{
		// more test players in the same process, for the balance of a crew: no network, nothing to see
		for (int32 i = 1; i <= FMath::Clamp((int32)Num(S, 0, 1.0), 1, SatMaxPlayers - 1); ++i)
			if (ASatPlayerController* X = Cast<ASatPlayerController>(UGameplayStatics::CreatePlayer(GetWorld(), i, true)))
			{
				X->Bot = MakeShared<FSatBot>();
				X->Bot->Skill = (float)Num(S, 1, 0.5);
			}
		return;
	}
	if (K == TEXT("watch"))
	{
		WatchEvery = Num(S, 0, 60.0);
		WatchNext = Clock + WatchEvery;
		if (All.Contains(TEXT("news")) && Heard.Get() != G) { Heard = G; G->OnNews.AddUObject(this, &USatScript::Heared); }
		return;
	}
	if (K == TEXT("keep") || K == TEXT("load"))
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Runs") / A0 + TEXT(".json");
		FSatWorldFile F;
		FString Text;
		if (K == TEXT("keep")) { Keep(A0); return; }
		F.Run.Reset(0);
		F.Meta.Reset();
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonObjectConverter::JsonObjectStringToUStruct(Text, &F, 0, 0)) { Say(TEXT("  cannot read it")); return; }
		SatSave::Clean(F);
		G->Run = F.Run;
		G->Meta = F.Meta;
		G->Refresh();
		G->SnapRadius();
		G->Sky->Clear();
		G->Sky->Fill();
		if (P) P->PlaceAt(P->Dir);
		return;
	}
	if (K == TEXT("contracts")) { G->Run.Contracts.Reset(); FRandomStream R(3); for (int32 i = 0; i < 3; ++i) { FSatContract X = FSatRules::NewContract(G->Run, G->Stats, 1, R); X.Serial = 100 + i; X.Have = X.Need * 0.4f * i; G->Run.Contracts.Add(X); } return; }
	if (K == TEXT("tier")) { G->Run.Mass = FMath::Pow(10.0, Num(S, 0) + 3.0); G->Refresh(); G->SnapRadius(); return; }
	Say(TEXT("  unknown step"));
}
