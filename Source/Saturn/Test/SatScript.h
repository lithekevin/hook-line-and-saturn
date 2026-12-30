// Runs a little text file of timed steps (-satscript=file): set up a situation, take a picture, measure frame times, quit.
// Only active when that argument is given.
//
// A line is "time command words"; "+2 shot x" means two seconds after the line before. # starts a remark.
//   quit | exec <console command> | shot <name> | status | perf start, perf stop <label> | speed <factor> | window | mode <0 full screen, 1 borderless, 2 window> | say <text>
//   camera x y z tx ty tz [fov], camera off | view <machine>, view moon <n>, view sheep <n> | look <pitch> [yaw] | goto x y z [turn] | ride <moon> [seconds] (up onto a moon, and how long a test player stays) | zoom <n>
//   panel <n> | close | menu | build <machine> | ask <what> <a> <b> | emote <n> | flat | ui | away <seconds>
//   mouse x y | click x y | drag x y x2 y2 | wheel x y <n> | key <Name> [ctrl] | type <text> | hold <Name> [seconds] [stick] | turn <right> <down> [frames] | aim [seconds] | aim moon <n> [seconds] [click] | aim planet [seconds] [click]
//   bot <skill 0..1> [noshop] [finish] [stroll: runs half of the time, roam: all the time] | bot off | card <species> <variant> <grade 0 torn .. 4 ridiculous> <flags> <things> <whip 0..1> (the card of a haul that never happened)
//   swing [seconds] (holds the button and sweeps the nearest things) | slam (lets go)
// Only for whoever hosts:
//   mass <kg> | purse <n> | levels <n> [rod] | machines <n> | place | stars <n> | perks <n> | almanac <share> | sector <n> | dust <n>
//   moon <slot> <species> <variant> | event <n, see ESatEvent> | only <class> | fever <0..1> | wish | whopper | anchors <holding time> | heave | nova [whopper] | choose <sector> | streak <n> | tier <n>
//   friends <n> [skill] (test players in the same process) | save | contracts | keep <name>, load <name> (a world in Saved/Runs), keepeach <name> (one at the start of every trip: <name>_1 ...) | watch <seconds> [news] (a line about the balance every so often, and what happened in between)
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Game/SatGameState.h"
#include "SatScript.generated.h"

UCLASS()
class SATURN_API USatScript : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& C) override;
	virtual void Tick(float Dt) override;
	virtual bool IsTickable() const override { return !IsTemplate() && Steps.Num() > 0; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USatScript, STATGROUP_Tickables); }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }

	/** Fixed camera for pictures, read by the pawn */
	static bool bCamera;
	/** Pretends to be another version of the game when it joins somebody */
	static FString Version;
	static FVector CameraAt;
	static FVector CameraTo;
	static float CameraFov;

private:
	struct FStep { double At; FString Command; TArray<FString> Args; };
	TArray<FStep> Steps;
	int32 Next = 0;
	double Clock = 0.0;
	/** Where to go before the script starts (-saturl=): a finished game ignores addresses on the command line */
	FString Goal;
	TWeakObjectPtr<const UWorld> Leaving;
	bool bMeasuring = false;
	TArray<float> Frames;
	double LastReal = 0.0;
	/** Sums over the measured frames: game thread, render thread, graphics card (ms) */
	double SumGame = 0.0, SumDraw = 0.0, SumGpu = 0.0;
	FString OutDir;
	void Run(const FStep& S);
	/** Mouse and keyboard events, one per frame, sent the same way Windows would */
	bool Hands(const FStep& S, class ASatPlayerController* C, const FString& All);
	TArray<TFunction<void()>> Acts;
	int32 NextAct = 0;
	FVector2D Finger = FVector2D::ZeroVector;
	/** Keys, mouse buttons and sticks that are being held */
	struct FHeld { FKey Key; double Until; float Value; };
	TArray<FHeld> Held;
	void Button(const FKey& Key, bool bDown, float Value);
	/** Seconds left of steering the view at the nearest catch, or at what hangs on the line */
	float AimLeft = 0.f, SwingLeft = 0.f;
	int32 AimId = 0, AimMoon = -1;
	bool bAimClick = false;
	void Steer(float Dt);
	void Say(const FString& Text);
	/** A short line about the balance every so many seconds */
	double WatchEvery = 0.0, WatchNext = 0.0;
	FString Doing() const;
	/** Keeps the world whenever a new trip begins */
	FString KeepEach;
	int32 Trip = -1;
	bool Keep(const FString& Name);
	TWeakObjectPtr<class ASatGameState> Heard;
	void Watch();
	void Heared(ESatNews Kind, const FString& Text, double Value);
	double Num(const FStep& S, int32 i, double Else = 0.0) const { return S.Args.IsValidIndex(i) ? FCString::Atod(*S.Args[i]) : Else; }
};
