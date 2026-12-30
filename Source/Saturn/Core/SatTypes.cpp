#include "Core/SatTypes.h"

void FSatRun::Reset(uint8 InSector)
{
	*this = FSatRun();
	Sector = InSector;
	Upgrades.Init(0, SatNumUpgrades);
	Machines.Init(0, SatNumMachines);
	Brightness.Init(0, SatNumConstellations);
	Machines[(int32)ESatMachine::Lighthouse] = 1;
	FSatPlaced Home;
	Home.Id = NextId++;
	Home.Type = (uint8)ESatMachine::Lighthouse;
	Home.Dir = FVector(0, 0, 1);
	Placed.Add(Home);
}

int32 FSatRun::CountPlaced(ESatMachine M) const
{
	int32 N = 0;
	for (const FSatPlaced& P : Placed) if (P.Machine() == M) ++N;
	return N;
}

void FSatMeta::Reset()
{
	*this = FSatMeta();
	Caught.Init(0, SatNumSpecies * SatNumVariants);
	Whoppers.Init(0, SatNumSectors);
}

int32 FSatMeta::Stars(int32 Species) const
{
	const int32 N = CaughtTotal(Species);
	int32 S = 0;
	while (S < 5 && N >= StarAt[S]) ++S;
	return S;
}

int32 FSatMeta::StarsTotal() const
{
	int32 T = 0;
	for (int32 i = 0; i < SatNumSpecies; ++i) T += Stars(i);
	return T;
}

namespace SatFormat
{
	static FString Significant(double V, int32 Digits)
	{
		const int32 Whole = V >= 100.0 ? 3 : V >= 10.0 ? 2 : 1;
		return FString::Printf(TEXT("%.*f"), FMath::Max(0, Digits - Whole), V);
	}

	FString Number(double V, int32 Digits)
	{
		if (!FMath::IsFinite(V)) return TEXT("lots");
		const bool bNeg = V < 0;
		V = FMath::Abs(V);
		FString Out;
		if (V < 1000.0)
		{
			// whole numbers stay whole, small fractions keep a digit
			Out = (V >= 100.0 || FMath::IsNearlyEqual(V, FMath::RoundToDouble(V), 0.005)) ? FString::Printf(TEXT("%.0f"), FMath::FloorToDouble(V + 0.005)) : FString::Printf(TEXT("%.1f"), V);
		}
		else
		{
			static const TCHAR* Names[] = { TEXT("K"), TEXT("M"), TEXT("B"), TEXT("T"), TEXT("Qa"), TEXT("Qi"), TEXT("Sx"), TEXT("Sp"), TEXT("Oc"), TEXT("No"), TEXT("Dc") };
			int32 Group = FMath::FloorToInt32(FMath::LogX(1000.0, V) + 1e-9);
			double Short = V / FMath::Pow(1000.0, (double)Group);
			if (Short >= 999.95) { Short /= 1000.0; ++Group; }
			if (Group <= (int32)UE_ARRAY_COUNT(Names)) Out = Significant(Short, Digits) + Names[Group - 1];
			else
			{
				const int32 E = FMath::FloorToInt32(FMath::LogX(10.0, V) + 1e-9);
				Out = FString::Printf(TEXT("%.2fe%d"), V / FMath::Pow(10.0, (double)E), E);
			}
		}
		return bNeg ? TEXT("-") + Out : Out;
	}

	FString Rate(double V)
	{
		return FString::Printf(TEXT("%s%s/s"), V >= 0 ? TEXT("+") : TEXT(""), *Number(V));
	}

	FString Mass(double Kg)
	{
		if (Kg < 1000.0) return FString::Printf(TEXT("%.0f kg"), Kg);
		static const TCHAR* Names[] = { TEXT("t"), TEXT("kt"), TEXT("Mt"), TEXT("Gt"), TEXT("Tt"), TEXT("Pt"), TEXT("Et"), TEXT("Zt"), TEXT("Yt"), TEXT("Rt") };
		double T = Kg / 1000.0;
		int32 Group = 0;
		while (T >= 999.95 && Group < (int32)UE_ARRAY_COUNT(Names) - 1) { T /= 1000.0; ++Group; }
		return Significant(T, 3) + TEXT(" ") + Names[Group];
	}

	FString Time(double Seconds)
	{
		const int64 S = FMath::Max<int64>(0, (int64)FMath::RoundToDouble(Seconds));
		if (S < 60) return FString::Printf(TEXT("%llds"), S);
		if (S < 3600) return FString::Printf(TEXT("%lld:%02lld"), S / 60, S % 60);
		return FString::Printf(TEXT("%lldh %02lldm"), S / 3600, (S / 60) % 60);
	}

	FString Percent(double Fraction, int32 Digits)
	{
		return FString::Printf(TEXT("%.*f%%"), Digits, Fraction * 100.0);
	}

	FString Mult(double V)
	{
		if (V >= 1000.0) return TEXT("x") + Number(V);
		return FString::Printf(TEXT("x%.*f"), FMath::IsNearlyEqual(V, FMath::RoundToDouble(V), 0.005) ? 0 : 2, V);
	}
}
