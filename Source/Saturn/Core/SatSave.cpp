#include "Core/SatSave.h"

#include "Core/SatData.h"
#include "Core/SatRules.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Saturn.h"

FString SatSave::Path(int32 Slot) { return FPaths::ProjectSavedDir() / TEXT("Worlds") / FString::Printf(TEXT("world_%d.json"), Slot + 1); }
bool SatSave::Exists(int32 Slot) { return IFileManager::Get().FileExists(*Path(Slot)) || IFileManager::Get().FileExists(*(Path(Slot) + TEXT(".bak"))); }

void SatSave::Clean(FSatWorldFile& F)
{
	auto Finite = [](double& V, double Min, double Max, double Else) { if (!FMath::IsFinite(V)) V = Else; V = FMath::Clamp(V, Min, Max); };
	FSatRun& R = F.Run;
	R.Sector = FMath::Min<uint8>(R.Sector, SatNumSectors - 1);
	Finite(R.Mass, 1.0, 1e60, SatStartMass);
	Finite(R.BestMass, R.Mass, 1e60, R.Mass);
	for (double& V : R.Purse.V) Finite(V, 0.0, 1e200, 0.0);
	for (double& V : R.Earned.V) Finite(V, 0.0, 1e200, 0.0);
	R.Upgrades.SetNumZeroed(SatNumUpgrades);
	R.Machines.SetNumZeroed(SatNumMachines);
	R.Brightness.SetNumZeroed(SatNumConstellations);
	R.Chart &= (1ull << SatNumChart) - 1;
	R.Moons.RemoveAll([](const FSatMoon& M) { return M.Species >= SatNumSpecies || M.Slot >= 8 || M.Variant >= SatNumVariants; });
	for (FSatMoon& M : R.Moons) { M.Since = -1000.0; M.From = FVector::ZeroVector; }
	R.Placed.RemoveAll([](const FSatPlaced& P) { return P.Type >= SatNumMachines || FVector(P.Dir).ContainsNaN() || FVector(P.Dir).SizeSquared() < 0.5; });
	for (FSatPlaced& P : R.Placed) { P.HeldBy = 0; R.NextId = FMath::Max(R.NextId, P.Id + 1); }
	if (!R.Placed.ContainsByPredicate([](const FSatPlaced& P) { return P.Machine() == ESatMachine::Lighthouse; }))
	{
		FSatPlaced L;
		L.Id = R.NextId++;
		R.Placed.Insert(L, 0);
	}
	R.Lure = FMath::Min<uint8>(R.Lure, SatNumLures - 1);
	R.Crew = 1;
	FSatMeta& M = F.Meta;
	Finite(M.Stardust, 0.0, 1e200, 0.0);
	M.Caught.SetNumZeroed(SatNumSpecies * SatNumVariants);
	M.Whoppers.SetNumZeroed(SatNumSectors);
	M.Hats |= 1u;
	M.Nebula &= (1ull << SatNumNebula) - 1;
}

bool SatSave::Load(int32 Slot, FSatWorldFile& Out)
{
	for (const FString& P : { Path(Slot), Path(Slot) + TEXT(".bak") })
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *P)) continue;
		FSatWorldFile F;
		F.Run.Reset(0);
		F.Meta.Reset();
		F.Version = 1;
		if (!FJsonObjectConverter::JsonObjectStringToUStruct(Text, &F, 0, 0)) { UE_LOG(LogSaturn, Warning, TEXT("Cannot read %s, trying the older copy"), *P); continue; }
		Clean(F);
		if (F.Version < 2)
		{
			// everything costs and pays something else now: the planet starts again, what it learned stays. The old file is kept.
			const FString Old = Path(Slot) + TEXT(".v1");
			// always the newest one: somebody may look at this version once and then go on with the old game for an evening
			if (IFileManager::Get().Copy(*Old, *P, true) != COPY_OK) UE_LOG(LogSaturn, Warning, TEXT("Cannot keep a copy of %s"), *P);
			FSatRules::BeginRun(F.Run, F.Meta, F.Run.Sector);
			F.Stamp = 0;
			F.HintsSeen = 0;
			F.Version = 2;
			Clean(F);
			UE_LOG(LogSaturn, Display, TEXT("World %d comes from version 1: run started again, almanac, pearls and hats kept"), Slot + 1);
		}
		Out = MoveTemp(F);
		return true;
	}
	return false;
}

bool SatSave::Store(int32 Slot, const FSatWorldFile& In)
{
	FString Text;
	if (!FJsonObjectConverter::UStructToJsonObjectString(FSatWorldFile::StaticStruct(), &In, Text, 0, 0)) return false;
	const FString P = Path(Slot), Tmp = P + TEXT(".new"), Bak = P + TEXT(".bak");
	IFileManager& Fm = IFileManager::Get();
	if (!FFileHelper::SaveStringToFile(Text, *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { UE_LOG(LogSaturn, Warning, TEXT("Cannot write %s"), *Tmp); return false; }
	if (Fm.FileExists(*P)) Fm.Move(*Bak, *P, true, true);
	return Fm.Move(*P, *Tmp, true, true);
}

void SatSave::Remove(int32 Slot)
{
	// deleted worlds stay on disk under another name until the next one is deleted
	IFileManager& Fm = IFileManager::Get();
	const FString P = Path(Slot);
	if (Fm.FileExists(*P)) Fm.Move(*(P + TEXT(".deleted")), *P, true, true);
	if (Fm.FileExists(*(P + TEXT(".bak")))) Fm.Delete(*(P + TEXT(".bak")), false, true);
}
