// Sounds and music. One-shots with polyphony limits, loops that fade out when nobody asks for them any more,
// and a director that plays a track now and then instead of all the time.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SatAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundConcurrency;

UCLASS()
class SATURN_API USatAudio : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	static USatAudio* Get(const UObject* Context);
	virtual void Tick(float Dt) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USatAudio, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type T) const override { return T == EWorldType::Game || T == EWorldType::PIE; }

	/** At a place in the world (cm) */
	void Play(const TCHAR* Name, const FVector& At, float Volume = 1.f, float Pitch = 1.f);
	/** In your head */
	void Ui(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	/** Keeps a loop alive: call every frame */
	void Loop(FName Key, const TCHAR* Name, const FVector& At, float Volume, float Pitch = 1.f, bool bFlat = false);

	/** 0..1, from the settings */
	static float Master;
	static float Effects;
	static float MusicVolume;

private:
	struct FLoop { TWeakObjectPtr<UAudioComponent> Comp; float Want = 0.f; float Now = 0.f; float Pitch = 1.f; float Idle = 0.f; };
	TMap<FName, FLoop> Loops;
	TMap<FName, double> Last;
	UPROPERTY() TObjectPtr<USoundAttenuation> Near;
	UPROPERTY() TObjectPtr<UAudioComponent> Track;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Keep;
	FString TrackName;
	float TrackVolume = 0.f;
	float Rest = 25.f;
	float Played = 0.f;
	int32 NextDrift = 0;
	void Direct(float Dt);
	void StartTrack(const TCHAR* Name);
	bool Limit(const TCHAR* Name, double Gap);
	USoundAttenuation* Attenuation();
};
