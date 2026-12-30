// Finds imported content by name and keeps it loaded.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SatAssets.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTexture2D;
class USoundWave;

UCLASS()
class SATURN_API USatAssets : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UStaticMesh* Mesh(const FString& Name);
	static UMaterialInterface* Mat(const TCHAR* Name);
	static UTexture2D* Thumb(const FString& Name);
	static UTexture2D* Sky(const FString& Name);
	static USoundWave* Sound(const FString& Name);
	static UMaterialParameterCollection* Globals();
	/** A file that ships next to the assets, such as a font or an icon */
	static FString File(const TCHAR* Relative);
	/** Loads everything a round needs, so nothing hitches later */
	static void Preload();

private:
	UObject* Find(UClass* Class, const TCHAR* Folder, const FString& Name);

	UPROPERTY() TMap<FString, TObjectPtr<UObject>> Loaded;
	static USatAssets* It;
};
