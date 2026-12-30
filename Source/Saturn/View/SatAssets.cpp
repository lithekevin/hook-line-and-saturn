#include "View/SatAssets.h"

#include "Core/SatData.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/Paths.h"
#include "Saturn.h"
#include "Sound/SoundWave.h"

USatAssets* USatAssets::It = nullptr;

void USatAssets::Initialize(FSubsystemCollectionBase& Collection) { Super::Initialize(Collection); It = this; }
void USatAssets::Deinitialize() { if (It == this) It = nullptr; Super::Deinitialize(); }

UObject* USatAssets::Find(UClass* Class, const TCHAR* Folder, const FString& Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Sat/%s/%s.%s"), Folder, *Name, *Name);
	if (const TObjectPtr<UObject>* Known = Loaded.Find(Path)) return *Known;
	UObject* O = StaticLoadObject(Class, nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!O) UE_LOG(LogSaturn, Warning, TEXT("Missing asset %s"), *Path);
	Loaded.Add(Path, O);
	return O;
}

UStaticMesh* USatAssets::Mesh(const FString& Name) { return It ? Cast<UStaticMesh>(It->Find(UStaticMesh::StaticClass(), TEXT("Meshes"), Name)) : nullptr; }
UMaterialInterface* USatAssets::Mat(const TCHAR* Name) { return It ? Cast<UMaterialInterface>(It->Find(UMaterialInterface::StaticClass(), TEXT("Mat"), Name)) : nullptr; }
UTexture2D* USatAssets::Thumb(const FString& Name) { return It ? Cast<UTexture2D>(It->Find(UTexture2D::StaticClass(), TEXT("Thumbs"), Name)) : nullptr; }
UTexture2D* USatAssets::Sky(const FString& Name) { return It ? Cast<UTexture2D>(It->Find(UTexture2D::StaticClass(), TEXT("Sky"), Name)) : nullptr; }
USoundWave* USatAssets::Sound(const FString& Name) { return It ? Cast<USoundWave>(It->Find(USoundWave::StaticClass(), TEXT("Audio"), Name)) : nullptr; }
UMaterialParameterCollection* USatAssets::Globals() { return It ? Cast<UMaterialParameterCollection>(It->Find(UMaterialParameterCollection::StaticClass(), TEXT("Mat"), TEXT("MPC_Sat"))) : nullptr; }
FString USatAssets::File(const TCHAR* Relative) { return FPaths::ProjectContentDir() / Relative; }

void USatAssets::Preload()
{
	if (!It) return;
	for (int32 i = 0; i < SatNumSpecies; ++i) Mesh(FString(TEXT("sky_")) + FSatData::Species(i).Id);
	for (int32 i = 0; i < SatNumMachines; ++i) Mesh(FString(TEXT("machine_")) + FSatData::Machine((ESatMachine)i).Id);
	for (int32 i = 0; i < SatNumHats; ++i) Mesh(FString(TEXT("hat_")) + FSatData::Hat(i).Id);
}
