#include "Core/SatSettings.h"

#include "Engine/Engine.h"
#include "Game/SatPawn.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "Saturn.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"

USatSettings* USatSettings::Get() { return GetMutableDefault<USatSettings>(); }

FKey USatSettings::DefaultKey(ESatKey K)
{
	switch (K)
	{
	case ESatKey::Forward: return EKeys::W;
	case ESatKey::Back: return EKeys::S;
	case ESatKey::Left: return EKeys::A;
	case ESatKey::Right: return EKeys::D;
	case ESatKey::Jump: return EKeys::SpaceBar;
	case ESatKey::Reel: return EKeys::LeftMouseButton;
	case ESatKey::Cut: return EKeys::RightMouseButton;
	case ESatKey::Use: return EKeys::E;
	case ESatKey::Moor: return EKeys::Q;
	case ESatKey::Ability: return EKeys::F;
	case ESatKey::Ping: return EKeys::MiddleMouseButton;
	case ESatKey::Workshop: return EKeys::Tab;
	case ESatKey::Build: return EKeys::B;
	case ESatKey::Chart: return EKeys::C;
	case ESatKey::Chat: return EKeys::Enter;
	case ESatKey::Emote1: return EKeys::F1;
	case ESatKey::Emote2: return EKeys::F2;
	case ESatKey::Emote3: return EKeys::F3;
	case ESatKey::Emote4: return EKeys::F4;
	case ESatKey::Buy1: return EKeys::One;
	case ESatKey::Buy2: return EKeys::Two;
	case ESatKey::Buy3: return EKeys::Three;
	case ESatKey::Buy4: return EKeys::Four;
	case ESatKey::Buy5: return EKeys::Five;
	case ESatKey::Buy6: return EKeys::Six;
	case ESatKey::Buy7: return EKeys::Seven;
	default: return EKeys::Invalid;
	}
}

const TCHAR* USatSettings::KeyName(ESatKey K)
{
	static const TCHAR* const N[] = { TEXT("Forward"), TEXT("Back"), TEXT("Left"), TEXT("Right"), TEXT("Jump, hold to fly"), TEXT("Hold to swing, let go to slam"), TEXT("Boomerang, or cancel"), TEXT("Use, pick up, pat"),
		TEXT("Tie up as a moon"), TEXT("Trade ability"), TEXT("Point at something"), TEXT("Workshop"), TEXT("Build"), TEXT("Star chart"), TEXT("Chat"), TEXT("Wave"), TEXT("Dance"), TEXT("Cheer"), TEXT("Salute"),
		TEXT("Buy Rod"), TEXT("Buy Line"), TEXT("Buy Hook"), TEXT("Buy Magnet"), TEXT("Buy Boots"), TEXT("Buy Sack"), TEXT("Buy Ballast") };
	return (int32)K < UE_ARRAY_COUNT(N) ? N[(int32)K] : TEXT("");
}

FKey USatSettings::Key(ESatKey K) const
{
	if (Keys.IsValidIndex((int32)K) && !Keys[(int32)K].IsEmpty()) { const FKey F(*Keys[(int32)K]); if (F.IsValid()) return F; }
	return DefaultKey(K);
}

void USatSettings::SetKey(ESatKey K, const FKey& New)
{
	Keys.SetNum((int32)ESatKey::Num);
	// one key, one job: whoever had it gets the old one
	const FKey Old = Key(K);
	for (int32 i = 0; i < (int32)ESatKey::Num; ++i) if (i != (int32)K && Key((ESatKey)i) == New) Keys[i] = Old.ToString();
	Keys[(int32)K] = New.ToString();
}

void USatSettings::ResetKeys() { Keys.Reset(); }

FString USatSettings::NiceName() const
{
	const FString N = CleanName(Name);
	return N.IsEmpty() ? FString(TEXT("Angler")) : N;
}

FString USatSettings::CleanName(const FString& In)
{
	FString N;
	for (const TCHAR C : In) if (C >= 32 && !(C >= 127 && C < 160) && !FCString::Strchr(TEXT("?=/\\\"|#:<>"), C)) N.AppendChar(C);
	return N.TrimStartAndEnd().Left(18).TrimEnd();
}

void USatSettings::Start()
{
	static bool bDone = false;
	UGameUserSettings* U = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (bDone || !U || GIsEditor || !FApp::CanEverRender()) return;
	bDone = true;
	if (!bUsedBefore)
	{
		// memory of its own is what tells a gaming graphics card from the one inside a laptop's processor
		FTextureMemoryStats M;
		RHIGetTextureMemoryStats(M);
		const FIntPoint Desk = U->GetDesktopResolution();
		const double Gb = M.DedicatedVideoMemory / 1073741824.0, Mpix = Desk.X * 1e-6 * Desk.Y;
		if (Gb > 0.0) Quality = Gb < 2.5 ? 0 : Gb < 5.5 || (Gb < 9.0 && Mpix > 5.0) ? 1 : 2;
		bUsedBefore = true;
		UE_LOG(LogSaturn, Display, TEXT("First start: %.1f GB of video memory, screen %d x %d, quality %d"), Gb, Desk.X, Desk.Y, Quality);
		Store();
	}
	Apply(true, true);
}

void USatSettings::Background(bool bAway)
{
	if (GEngine && !GIsEditor) GEngine->SetMaxFPS(bAway ? 30.f : (float)FMath::Max(0, FrameCap));
}

void USatSettings::Apply(bool bVideo, bool bStart)
{
	USatAudio::Master = Master;
	USatAudio::Effects = Effects;
	USatAudio::MusicVolume = Music;
	ASatFx::ShakeScale = Shake;
	ASatPawn::FieldOfView = FMath::Clamp(Fov, 60.f, 110.f);
	if (!bVideo || !GEngine) return;
	UGameUserSettings* U = GEngine->GetGameUserSettings();
	if (!U || GIsEditor) return;
	const int32 Q = FMath::Clamp(Quality, 0, 3);
	U->SetOverallScalabilityLevel(Q);
	U->SetAntiAliasingQuality(FMath::Max(1, Q));
	U->SetVSyncEnabled(bVsync);
	U->SetFrameRateLimit(FrameCap > 0 ? (float)FrameCap : 0.f);
	U->SetFullscreenMode(WindowMode == 0 ? EWindowMode::Fullscreen : WindowMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
	auto Set = [](const TCHAR* N, float V) { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(N)) C->Set(V, ECVF_SetByGameSetting); };
	static const float Percent[4] = { 58.f, 72.f, 100.f, 100.f };
	// the whole screen, or a window that leaves something of the desktop to see
	const FIntPoint Desk = U->GetDesktopResolution();
	FIntPoint Size = U->GetScreenResolution();
	if (WindowMode != 2) Size = Desk;
	else if (Size.X < 640 || Size.X > Desk.X * 0.95 || Size.Y > Desk.Y * 0.9) { const int32 H = FMath::Min(Desk.Y * 3 / 4, Desk.X * 27 / 64) & ~1; Size = FIntPoint(H * 16 / 9, H); }
	if (Desk.X > 0 && Desk.Y > 0) U->SetScreenResolution(Size);
	U->ApplySettings(bStart);
	Set(TEXT("r.ScreenPercentage"), Percent[Q]);
	Set(TEXT("r.DynamicGlobalIlluminationMethod"), 0.f);
	Set(TEXT("r.ReflectionMethod"), 0.f);
	Set(TEXT("r.Shadow.Virtual.Enable"), 0.f);
}

void USatSettings::Store() { SaveConfig(); }
