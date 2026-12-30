#pragma once

#include "CoreMinimal.h"

namespace SatImport
{
	bool Save(UPackage* Pkg, UObject* Asset);
	/** Builds the parameter collection and every material. Returns how many, or -1 on failure. */
	int32 MakeMaterials();
}
