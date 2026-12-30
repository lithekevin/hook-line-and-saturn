// What a player can change in the settings screen. Kept in GameUserSettings.ini on their own machine.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "UObject/Object.h"
#include "SatSettings.generated.h"

UENUM()
enum class ESatKey : uint8
{
	Forward, Back, Left, Right, Jump, Reel, Cut, Use, Moor, Ability, Ping, Workshop, Build, Chart, Chat, Emote1, Emote2, Emote3, Emote4,
	Buy1, Buy2, Buy3, Buy4, Buy5, Buy6, Buy7, Num UMETA(Hidden)
};

UCLASS(Config = GameUserSettings)
class SATURN_API USatSettings : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY(Config) FString Name;
	UPROPERTY(Config) float Master = 0.8f;
	UPROPERTY(Config) float Effects = 0.9f;
	UPROPERTY(Config) float Music = 0.4f;
	UPROPERTY(Config) float Mouse = 1.f;
	UPROPERTY(Config) bool bInvertY = false;
	UPROPERTY(Config) float Fov = 88.f;
	UPROPERTY(Config) float Shake = 0.8f;
	UPROPERTY(Config) float UiScale = 1.f;
	UPROPERTY(Config) bool bHints = true;
	UPROPERTY(Config) bool bPerf = false;
	UPROPERTY(Config) int32 Quality = 2;             // 0 low, 1 medium, 2 high, 3 best
	UPROPERTY(Config) int32 FrameCap = 0;
	UPROPERTY(Config) bool bVsync = true;
	UPROPERTY(Config) int32 WindowMode = 1;          // 0 full screen, 1 borderless, 2 window
	UPROPERTY(Config) int32 Trade = 0;
	UPROPERTY(Config) int32 Hat = 0;
	UPROPERTY(Config) TArray<FString> Keys;
	UPROPERTY(Config) TArray<FString> Recent;        // addresses joined before
	UPROPERTY(Config) bool bUsedBefore = false;

	static USatSettings* Get();
	FKey Key(ESatKey K) const;
	void SetKey(ESatKey K, const FKey& New);
	void ResetKeys();
	void Apply(bool bVideo, bool bStart = false);
	/** Once, when the game has started: picks a quality that suits this computer the first time, and applies what was saved */
	void Start();
	/** Fewer pictures while the window is in the background */
	void Background(bool bAway);
	void Store();
	static const TCHAR* KeyName(ESatKey K);
	static FKey DefaultKey(ESatKey K);
	FString NiceName() const;
	/** Short, on one line, and nothing that means something in an address */
	static FString CleanName(const FString& In);
};
