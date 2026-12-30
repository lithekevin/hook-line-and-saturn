// Turns the files in Art/ into Unreal assets. Safe to run again: only changed files are imported.
// UnrealEditor-Cmd.exe HookLineSaturn.uproject -run=SatImport [-only=mesh,tex,snd,mat,map] [-force]
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "SatImportCommandlet.generated.h"

UCLASS()
class USatImportCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
