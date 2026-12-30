#include "SatImportCommandlet.h"
#include "SatMaterials.h"

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Factories/SoundFactory.h"
#include "Factories/TextureFactory.h"
#include "Factories/WorldFactory.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogSatImport, Display, All);

namespace
{
	bool bForce = false;
	int32 NumDone = 0, NumSkipped = 0, NumFailed = 0;

	FString ArtDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Art")); }

	bool UpToDate(const FString& Source, const FString& PackageName)
	{
		if (bForce) return false;
		const FString Asset = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		IFileManager& Files = IFileManager::Get();
		return Files.FileExists(*Asset) && Files.GetTimeStamp(*Asset) > Files.GetTimeStamp(*Source);
	}

	UPackage* OpenPackage(const FString& PackageName)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		return Pkg;
	}

	template <typename T> T* Fresh(UPackage* Pkg, const FString& Name)
	{
		// throw the old object away so nothing of it survives
		if (UObject* Old = StaticFindObject(UObject::StaticClass(), Pkg, *Name))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		return NewObject<T>(Pkg, *Name, RF_Public | RF_Standalone);
	}

	void ImportMeshes()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(ArtDir() / TEXT("meshes/*.hlsm")), true, false);
		UMaterialInterface* Main = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sat/Mat/M_Sat.M_Sat"));
		UMaterialInterface* Fx = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sat/Mat/M_Fx.M_Fx"));
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			const FString Path = ArtDir() / TEXT("meshes") / File;
			const FString PackageName = TEXT("/Game/Sat/Meshes/") + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }

			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() < 12 || FMemory::Memcmp(Data.GetData(), "HLSM", 4) != 0) { UE_LOG(LogSatImport, Error, TEXT("Bad mesh file %s"), *Path); ++NumFailed; continue; }
			struct FCorner { float P[3], N[3]; uint8 C[4]; float UV[2]; };
			static_assert(sizeof(FCorner) == 36, "corner layout");
			const uint32 Tris = *reinterpret_cast<const uint32*>(Data.GetData() + 8);
			if ((int64)Data.Num() < 12 + (int64)Tris * 3 * (int64)sizeof(FCorner)) { UE_LOG(LogSatImport, Error, TEXT("Short mesh file %s"), *Path); ++NumFailed; continue; }
			const FCorner* Corners = reinterpret_cast<const FCorner*>(Data.GetData() + 12);

			UPackage* Pkg = OpenPackage(PackageName);
			UStaticMesh* Mesh = Fresh<UStaticMesh>(Pkg, Name);
			Mesh->SetLightingGuid();
			Mesh->GetStaticMaterials().Add(FStaticMaterial(Name.StartsWith(TEXT("fx_")) ? Fx : Main, TEXT("Sat"), TEXT("Sat")));
			FStaticMeshSourceModel& Src = Mesh->AddSourceModel();
			Src.BuildSettings.bRecomputeNormals = false;
			Src.BuildSettings.bRecomputeTangents = false;
			Src.BuildSettings.bGenerateLightmapUVs = false;
			Src.BuildSettings.bRemoveDegenerates = true;
			Src.BuildSettings.bUseFullPrecisionUVs = false;
			Src.BuildSettings.DistanceFieldResolutionScale = 0.f;

			FMeshDescription* MD = Mesh->CreateMeshDescription(0);
			FStaticMeshAttributes Attr(*MD);
			Attr.Register();
			auto Positions = Attr.GetVertexPositions();
			auto Normals = Attr.GetVertexInstanceNormals();
			auto Tangents = Attr.GetVertexInstanceTangents();
			auto Signs = Attr.GetVertexInstanceBinormalSigns();
			auto Colours = Attr.GetVertexInstanceColors();
			auto UVs = Attr.GetVertexInstanceUVs();
			UVs.SetNumChannels(1);
			const FPolygonGroupID Group = MD->CreatePolygonGroup();
			Attr.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Sat");
			MD->ReserveNewVertices(Tris * 2);
			MD->ReserveNewVertexInstances(Tris * 3);
			MD->ReserveNewTriangles(Tris);

			TMap<FIntVector, FVertexID> Welded;
			for (uint32 t = 0; t < Tris; ++t)
			{
				FVertexInstanceID Ids[3];
				FVertexID Verts[3];
				for (int32 k = 0; k < 3; ++k)
				{
					const FCorner& C = Corners[t * 3 + k];
					// Blender is right-handed, Unreal is not: mirror Y
					const FVector3f P(C.P[0] * 100.f, -C.P[1] * 100.f, C.P[2] * 100.f);
					const FIntVector Key(FMath::RoundToInt(P.X * 200.f), FMath::RoundToInt(P.Y * 200.f), FMath::RoundToInt(P.Z * 200.f));
					FVertexID* Known = Welded.Find(Key);
					if (!Known)
					{
						const FVertexID V = MD->CreateVertex();
						Positions[V] = P;
						Known = &Welded.Add(Key, V);
					}
					Verts[k] = *Known;
				}
				if (Verts[0] == Verts[1] || Verts[1] == Verts[2] || Verts[0] == Verts[2]) continue;
				for (int32 k = 0; k < 3; ++k)
				{
					const FCorner& C = Corners[t * 3 + k];
					const FVertexInstanceID I = MD->CreateVertexInstance(Verts[k]);
					const FVector3f N = FVector3f(C.N[0], -C.N[1], C.N[2]).GetSafeNormal();
					const FVector3f T = (FMath::Abs(N.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).Cross(N).GetSafeNormal();
					Normals[I] = N;
					Tangents[I] = T;
					Signs[I] = 1.f;
					// the builder converts to sRGB, so hand it linear values and the original bytes come out again
					FLinearColor Colour = FLinearColor::FromSRGBColor(FColor(C.C[0], C.C[1], C.C[2]));
					Colour.A = C.C[3] / 255.f;
					Colours[I] = FVector4f(Colour);
					UVs.Set(I, 0, FVector2f(C.UV[0], C.UV[1]));
					Ids[k] = I;
				}
				MD->CreateTriangle(Group, { Ids[0], Ids[1], Ids[2] });
			}
			Mesh->CommitMeshDescription(0);
			Mesh->bGenerateMeshDistanceField = false;
			Mesh->bHasNavigationData = false;
			Mesh->Build(true);
			Mesh->PostEditChange();
			if (SatImport::Save(Pkg, Mesh)) ++NumDone; else ++NumFailed;
			UE_LOG(LogSatImport, Display, TEXT("mesh %s: %u triangles, %d vertices, %.0f cm"), *Name, Tris, Mesh->GetNumVertices(0), Mesh->GetBounds().SphereRadius);
		}
	}

	void ImportTextures(const TCHAR* Folder, const TCHAR* Target, bool bUI)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(ArtDir() / Folder / TEXT("*.png")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			const FString Path = ArtDir() / Folder / File;
			const FString PackageName = FString(Target) + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path)) { ++NumFailed; continue; }
			UPackage* Pkg = OpenPackage(PackageName);
			UTextureFactory* Factory = NewObject<UTextureFactory>();
			Factory->AddToRoot();
			UTextureFactory::SuppressImportOverwriteDialog();
			const uint8* Ptr = Data.GetData();
			UTexture2D* Tex = Cast<UTexture2D>(Factory->FactoryCreateBinary(UTexture2D::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, TEXT("png"), Ptr, Ptr + Data.Num(), GWarn));
			Factory->RemoveFromRoot();
			if (!Tex) { UE_LOG(LogSatImport, Error, TEXT("Could not import %s"), *Path); ++NumFailed; continue; }
			Tex->SRGB = true;
			Tex->NeverStream = true;
			Tex->CompressionSettings = TC_BC7;
			Tex->LODGroup = bUI ? TEXTUREGROUP_UI : TEXTUREGROUP_Skybox;
			Tex->MipGenSettings = bUI ? TMGS_SimpleAverage : TMGS_NoMipmaps;
			Tex->AddressX = bUI ? TA_Clamp : TA_Wrap;
			Tex->AddressY = TA_Clamp;
			Tex->PostEditChange();
			if (SatImport::Save(Pkg, Tex)) ++NumDone; else ++NumFailed;
			UE_LOG(LogSatImport, Display, TEXT("texture %s"), *Name);
		}
	}

	void ImportSounds()
	{
		static const TSet<FString> Loops = { TEXT("reel_loop"), TEXT("strain_loop"), TEXT("jet_loop"), TEXT("hum_loop"), TEXT("title_theme"), TEXT("drift_1"), TEXT("drift_2"), TEXT("drift_3"), TEXT("shower"), TEXT("whopper") };
		static const TSet<FString> Music = { TEXT("title_theme"), TEXT("drift_1"), TEXT("drift_2"), TEXT("drift_3"), TEXT("shower"), TEXT("whopper"), TEXT("finale") };
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(ArtDir() / TEXT("audio/wav/*.wav")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			const FString Path = ArtDir() / TEXT("audio/wav") / File;
			const FString PackageName = TEXT("/Game/Sat/Audio/") + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path)) { ++NumFailed; continue; }
			UPackage* Pkg = OpenPackage(PackageName);
			USoundFactory* Factory = NewObject<USoundFactory>();
			Factory->AddToRoot();
			Factory->SuppressImportDialogs();
			Factory->bAutoCreateCue = false;
			const uint8* Ptr = Data.GetData();
			USoundWave* Wave = Cast<USoundWave>(Factory->FactoryCreateBinary(USoundWave::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, TEXT("wav"), Ptr, Ptr + Data.Num(), GWarn));
			Factory->RemoveFromRoot();
			if (!Wave) { UE_LOG(LogSatImport, Error, TEXT("Could not import %s"), *Path); ++NumFailed; continue; }
			Wave->bLooping = Loops.Contains(Name);
			Wave->SetSoundAssetCompressionType(Music.Contains(Name) ? ESoundAssetCompressionType::BinkAudio : ESoundAssetCompressionType::ADPCM);
			Wave->LoadingBehavior = Music.Contains(Name) ? ESoundWaveLoadingBehavior::LoadOnDemand : ESoundWaveLoadingBehavior::ForceInline;
			Wave->PostEditChange();
			if (SatImport::Save(Pkg, Wave)) ++NumDone; else ++NumFailed;
			UE_LOG(LogSatImport, Display, TEXT("sound %s: %.1f s%s"), *Name, Wave->Duration, Wave->bLooping ? TEXT(", loops") : TEXT(""));
		}
	}

	void MakeMap()
	{
		const FString PackageName = TEXT("/Game/Sat/Maps/Space");
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());
		if (!bForce && IFileManager::Get().FileExists(*File)) { ++NumSkipped; return; }
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->ThisContainsMap();
		UWorldFactory* Factory = NewObject<UWorldFactory>();
		Factory->WorldType = EWorldType::Inactive;
		Factory->bInformEngineOfWorld = false;
		Factory->bCreateWorldPartition = false;
		UWorld* World = CastChecked<UWorld>(Factory->FactoryCreateNew(UWorld::StaticClass(), Pkg, TEXT("Space"), RF_Public | RF_Standalone, nullptr, GWarn));
		FAssetRegistryModule::AssetCreated(World);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		if (UPackage::SavePackage(Pkg, World, *File, Args)) ++NumDone; else ++NumFailed;
		World->DestroyWorld(false);
	}
}

bool SatImport::Save(UPackage* Pkg, UObject* Asset)
{
	FAssetRegistryModule::AssetCreated(Asset);
	Pkg->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	const bool bOk = UPackage::SavePackage(Pkg, Asset, *File, Args);
	if (!bOk) UE_LOG(LogSatImport, Error, TEXT("Could not save %s"), *File);
	return bOk;
}

int32 USatImportCommandlet::Main(const FString& Params)
{
	FString Only;
	FParse::Value(*Params, TEXT("only="), Only, false);
	bForce = FParse::Param(*Params, TEXT("force"));
	auto Want = [&Only](const TCHAR* What) { return Only.IsEmpty() || Only.Contains(What); };

	if (Want(TEXT("mat"))) { const int32 N = SatImport::MakeMaterials(); if (N < 0) ++NumFailed; else NumDone += N; }
	if (Want(TEXT("mesh"))) ImportMeshes();
	if (Want(TEXT("tex"))) { ImportTextures(TEXT("skies"), TEXT("/Game/Sat/Sky/"), false); ImportTextures(TEXT("thumbs"), TEXT("/Game/Sat/Thumbs/"), true); }
	if (Want(TEXT("snd"))) ImportSounds();
	if (Want(TEXT("map"))) MakeMap();
	FAssetCompilingManager::Get().FinishAllCompilation();
	UE_LOG(LogSatImport, Display, TEXT("IMPORT done: %d new, %d unchanged, %d failed"), NumDone, NumSkipped, NumFailed);
	return NumFailed ? 1 : 0;
}
