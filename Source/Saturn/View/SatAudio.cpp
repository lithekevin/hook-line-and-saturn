#include "View/SatAudio.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Game/SatGameState.h"
#include "Game/SatSky.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "View/SatAssets.h"

float USatAudio::Master = 0.8f;
float USatAudio::Effects = 0.9f;
float USatAudio::MusicVolume = 0.4f;

USatAudio* USatAudio::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	return W && W->GetNetMode() != NM_DedicatedServer ? W->GetSubsystem<USatAudio>() : nullptr;
}

USoundAttenuation* USatAudio::Attenuation()
{
	if (!Near)
	{
		Near = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& A = Near->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(900.f);
		A.FalloffDistance = 7500.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.dBAttenuationAtMax = -42.f;
		A.StereoSpread = 100.f;
	}
	return Near;
}

bool USatAudio::Limit(const TCHAR* Name, double Gap)
{
	const double Now = FPlatformTime::Seconds();
	double& L = Last.FindOrAdd(FName(Name), -10.0);
	if (Now - L < Gap) return true;
	L = Now;
	return false;
}

void USatAudio::Play(const TCHAR* Name, const FVector& At, float Volume, float Pitch)
{
	const float V = Volume * Master * Effects;
	if (V <= 0.01f || Limit(Name, 0.028)) return;
	if (USoundWave* S = USatAssets::Sound(Name)) UGameplayStatics::PlaySoundAtLocation(GetWorld(), S, At, FRotator::ZeroRotator, V, Pitch, 0.f, Attenuation());
}

void USatAudio::Ui(const TCHAR* Name, float Volume, float Pitch)
{
	const float V = Volume * Master * Effects;
	if (V <= 0.01f || Limit(Name, 0.03)) return;
	if (USoundWave* S = USatAssets::Sound(Name)) UGameplayStatics::PlaySound2D(GetWorld(), S, V, Pitch);
}

void USatAudio::Loop(FName Key, const TCHAR* Name, const FVector& At, float Volume, float Pitch, bool bFlat)
{
	FLoop& L = Loops.FindOrAdd(Key);
	if (!L.Comp.IsValid())
	{
		USoundWave* S = USatAssets::Sound(Name);
		if (!S) return;
		UAudioComponent* C = bFlat ? UGameplayStatics::SpawnSound2D(GetWorld(), S, 0.001f, Pitch, 0.f, nullptr, false, false)
			: UGameplayStatics::SpawnSoundAtLocation(GetWorld(), S, At, FRotator::ZeroRotator, 0.001f, Pitch, 0.f, Attenuation(), nullptr, false);
		if (!C) return;
		L.Comp = C;
		Keep.Add(C);
		L.Now = 0.f;
	}
	else if (!L.Comp->IsPlaying()) L.Comp->Play();
	L.Want = Volume;
	L.Pitch = Pitch;
	L.Idle = 0.f;
	if (!bFlat) L.Comp->SetWorldLocation(At);
}

void USatAudio::StartTrack(const TCHAR* Name)
{
	if (TrackName == Name) return;
	TrackName = Name;
	if (Track) { Track->FadeOut(1.6f, 0.f); Track = nullptr; }
	Played = 0.f;
	TrackVolume = 0.f;
	if (!Name[0]) return;
	USoundWave* S = USatAssets::Sound(Name);
	if (!S) return;
	Track = UGameplayStatics::SpawnSound2D(GetWorld(), S, 0.001f, 1.f, 0.f, nullptr, false, false);
	if (Track) Track->bIsMusic = true;
}

void USatAudio::Direct(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	const bool bWhop = !G->Nova.bActive && G->Sky && G->Sky->Whopper.Phase != ESatWhop::None && G->Sky->Whopper.Phase != ESatWhop::Leaving;
	const TCHAR* Must = nullptr;
	if (G->Nova.bActive && G->Nova.Sector == SatNumSectors - 1 && G->Nova.bWhopper) Must = TEXT("finale");
	else if (bWhop) Must = TEXT("whopper");
	else if (G->IsEvent(ESatEvent::Shower)) Must = TEXT("shower");
	const bool bForced = TrackName == TEXT("whopper") || TrackName == TEXT("shower");
	if (Must) { if (!(TrackName == Must)) { if (!(TrackName == TEXT("finale") && Played < 60.f)) StartTrack(Must); } }
	else if (bForced) { StartTrack(TEXT("")); Rest = FMath::Max(Rest, 150.f); }
	else if (!G->bPlaying && TrackName.IsEmpty() && Rest <= 0.f) { StartTrack(TEXT("title_theme")); }
	else if (G->bPlaying && TrackName == TEXT("title_theme")) { StartTrack(TEXT("")); Rest = 40.f; }
	else if (G->bPlaying && TrackName.IsEmpty() && Rest <= 0.f)
	{
		static const TCHAR* const Drift[3] = { TEXT("drift_1"), TEXT("drift_2"), TEXT("drift_3") };
		StartTrack(Drift[NextDrift++ % 3]);
	}
	if (TrackName.IsEmpty()) { Rest -= Dt; return; }
	Played += Dt;
	const USoundWave* S = Track ? Cast<USoundWave>(Track->GetSound()) : nullptr;
	const float Length = S ? S->Duration : 60.f;
	// one time through, then quiet for a while: nothing here loops for ever
	const bool bOnce = !Must || TrackName == TEXT("finale");
	if (!Track || (bOnce && Played > Length - 0.4f)) { StartTrack(TEXT("")); Rest = G->bPlaying ? FMath::FRandRange(250.f, 480.f) : 90.f; return; }
	const float Want = bOnce ? FMath::Min(1.f, (Length - Played) / 4.f) : 1.f;
	TrackVolume = FMath::FInterpConstantTo(TrackVolume, Want, Dt, Played < 2.f ? 1.6f : 0.6f);
	Track->SetVolumeMultiplier(FMath::Max(0.001f, TrackVolume * MusicVolume * Master * 0.75f));
}

void USatAudio::Tick(float Dt)
{
	Super::Tick(Dt);
	for (auto It = Loops.CreateIterator(); It; ++It)
	{
		FLoop& L = It.Value();
		L.Idle += Dt;
		if (L.Idle > 0.08f) L.Want = 0.f;
		L.Now = FMath::FInterpTo(L.Now, L.Want, Dt, 12.f);
		if (!L.Comp.IsValid()) { It.RemoveCurrent(); continue; }
		if (L.Now < 0.004f && L.Idle > 1.f) { L.Comp->Stop(); Keep.Remove(L.Comp.Get()); L.Comp->DestroyComponent(); It.RemoveCurrent(); continue; }
		L.Comp->SetVolumeMultiplier(FMath::Max(0.001f, L.Now * Master * Effects));
		L.Comp->SetPitchMultiplier(FMath::Clamp(L.Pitch, 0.4f, 2.4f));
	}
	if (Rest > 0.f && TrackName.IsEmpty() && !ASatGameState::Get(this)) Rest -= Dt;
	Direct(Dt);
}
