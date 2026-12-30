// Worlds on disk: readable JSON, written next to the old file first so a crash never eats a save.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"
#include "SatSave.generated.h"

USTRUCT()
struct SATURN_API FSatWorldFile
{
	GENERATED_BODY()
	UPROPERTY() int32 Version = 2;            // 1 was the game with the reel
	UPROPERTY() FString Name;
	UPROPERTY() int64 Stamp = 0;              // seconds since 1970, for the time spent away
	UPROPERTY() int32 WorldSeed = 1;
	UPROPERTY() FSatRun Run;
	UPROPERTY() FSatMeta Meta;
	UPROPERTY() uint32 HintsSeen = 0;
};

namespace SatSave
{
	constexpr int32 NumSlots = 3;
	SATURN_API FString Path(int32 Slot);
	SATURN_API bool Exists(int32 Slot);
	SATURN_API bool Load(int32 Slot, FSatWorldFile& Out);
	SATURN_API bool Store(int32 Slot, const FSatWorldFile& In);
	SATURN_API void Remove(int32 Slot);
	/** Repairs anything that is missing or out of range */
	SATURN_API void Clean(FSatWorldFile& F);
}
