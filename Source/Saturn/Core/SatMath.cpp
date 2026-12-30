#include "Core/SatMath.h"

FVector SatMath::RandDir(uint32 Seed, uint32 Index)
{
	const double Z = Rand(Seed, Index * 2u) * 2.0 - 1.0;
	const double A = Rand(Seed, Index * 2u + 1u) * UE_DOUBLE_TWO_PI;
	const double R = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
	return FVector(R * FMath::Cos(A), R * FMath::Sin(A), Z);
}

FVector SatMath::AnyTangent(const FVector& Up)
{
	return (FMath::Abs(Up.Z) < 0.9 ? FVector(0, 0, 1) ^ Up : FVector(1, 0, 0) ^ Up).GetSafeNormal();
}

FVector SatMath::Tangent(const FVector& Want, const FVector& Up)
{
	const FVector T = Flat(Want, Up);
	return T.SizeSquared() > 1e-8 ? T.GetUnsafeNormal() : AnyTangent(Up);
}

FVector SatMath::Turn(const FVector& A, const FVector& B, double MaxAngle)
{
	const double Total = Angle(A, B);
	if (Total <= MaxAngle || Total < 1e-6) return B;
	return Walk(A, Tangent(B, A), MaxAngle);
}

float SatMath::Noise(const FVector3f& P, uint32 Seed)
{
	const int32 X = FMath::FloorToInt32(P.X), Y = FMath::FloorToInt32(P.Y), Z = FMath::FloorToInt32(P.Z);
	const float Fx = P.X - X, Fy = P.Y - Y, Fz = P.Z - Z;
	const float Ux = Fx * Fx * Fx * (Fx * (Fx * 6.f - 15.f) + 10.f), Uy = Fy * Fy * Fy * (Fy * (Fy * 6.f - 15.f) + 10.f), Uz = Fz * Fz * Fz * (Fz * (Fz * 6.f - 15.f) + 10.f);
	auto Grad = [Seed](int32 Ix, int32 Iy, int32 Iz, float Dx, float Dy, float Dz)
	{
		const uint32 H = Hash((uint32)Ix * 73856093u ^ (uint32)Iy * 19349663u ^ (uint32)Iz * 83492791u, Seed) & 15u;
		const float U = H < 8 ? Dx : Dy, V = H < 4 ? Dy : (H == 12 || H == 14 ? Dx : Dz);
		return ((H & 1) ? -U : U) + ((H & 2) ? -V : V);
	};
	auto Mix = [](float A, float B, float T) { return A + (B - A) * T; };
	const float A = Mix(Grad(X, Y, Z, Fx, Fy, Fz), Grad(X + 1, Y, Z, Fx - 1, Fy, Fz), Ux);
	const float B = Mix(Grad(X, Y + 1, Z, Fx, Fy - 1, Fz), Grad(X + 1, Y + 1, Z, Fx - 1, Fy - 1, Fz), Ux);
	const float C = Mix(Grad(X, Y, Z + 1, Fx, Fy, Fz - 1), Grad(X + 1, Y, Z + 1, Fx - 1, Fy, Fz - 1), Ux);
	const float D = Mix(Grad(X, Y + 1, Z + 1, Fx, Fy - 1, Fz - 1), Grad(X + 1, Y + 1, Z + 1, Fx - 1, Fy - 1, Fz - 1), Ux);
	return Mix(Mix(A, B, Uy), Mix(C, D, Uy), Uz);
}

FVector3f SatMath::Scatter(uint32 Index, uint32 Seed)
{
	// the R2 sequence: like a golden-ratio spiral, but it can be extended for ever
	const double G = 1.32471795724474602596;
	const double A = FMath::Frac(Rand(Seed, 1) + (Index + 1) / G);
	const double B = FMath::Frac(Rand(Seed, 2) + (Index + 1) / (G * G));
	const double Z = 1.0 - 2.0 * A, R = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z));
	return FVector3f((float)(R * FMath::Cos(B * UE_DOUBLE_TWO_PI)), (float)(R * FMath::Sin(B * UE_DOUBLE_TWO_PI)), (float)Z);
}

// ---------------------------------------------------------------- terrain

void FSatTerrain::SetCraters(const TArray<FSatCrater>& In, double Now)
{
	Craters.Reset(In.Num());
	for (const FSatCrater& C : In)
	{
		const double Age = FMath::Max(0.0, Now - C.Time);
		const float Left = 1.f - SatMath::Smooth(240.f, 600.f, (float)Age);
		if (Left <= 0.01f) continue;
		FCrater O;
		O.Dir = FVector3f(C.Dir).GetSafeNormal();
		O.Angle = FMath::Clamp(C.Size / (float)Radius, 0.02f, 0.75f);
		O.CosOuter = FMath::Cos(FMath::Min(O.Angle * 1.55f, 3.f));
		O.Depth = O.Angle * 0.17f * Left;
		O.Class = C.Class;
		Craters.Add(O);
	}
}

float FSatTerrain::Base(const FVector3f& Dir) const
{
	// hills of every size that fits: more detail appears as the planet grows
	float H = 0.f;
	float Freq = 1.7f;
	for (int32 i = 0; i < 6; ++i, Freq *= 2.03f)
	{
		const float Size = (float)Radius / Freq;     // metres
		const float Fade = SatMath::Smooth(2.2f, 4.5f, Size);
		if (Fade <= 0.f) break;
		H += Fade * SatMath::Noise(Dir * Freq + FVector3f(11.3f * i, 4.7f, 7.9f), Seed + i * 17u) * 0.085f / Freq;
	}
	// a flat top for the lighthouse
	const float Home = SatMath::Smooth(0.96f, 0.995f, Dir.Z);
	return H * (1.f - Home) + 0.006f * Home;
}

float FSatTerrain::Rel(const FVector3f& Dir) const
{
	float H = Base(Dir);
	for (const FCrater& C : Craters)
	{
		const float Dot = Dir | C.Dir;
		if (Dot < C.CosOuter) continue;
		const float D = FMath::Acos(FMath::Min(Dot, 1.f)) / C.Angle;
		if (D < 1.f) H += -C.Depth * (1.f - D * D) + C.Depth * 0.42f * SatMath::Smooth(0.55f, 1.f, D);
		else H += C.Depth * 0.42f * (1.f - SatMath::Smooth(1.f, 1.55f, D));
	}
	return H;
}

FVector FSatTerrain::Normal(const FVector& Dir) const
{
	const double E = 0.45 / Radius;
	const FVector A = SatMath::AnyTangent(Dir), B = Dir ^ A;
	auto Point = [this](const FVector& D) { return D * (1.0 + Rel(D)); };
	const FVector U = Point(SatMath::Walk(Dir, A, E)) - Point(SatMath::Walk(Dir, A, -E));
	const FVector V = Point(SatMath::Walk(Dir, B, E)) - Point(SatMath::Walk(Dir, B, -E));
	// scaled up first: on a planet of more than 90 m the bare product is so small that GetSafeNormal takes it for nothing
	const FVector N = ((U * Radius) ^ (V * Radius)).GetSafeNormal();
	return (N | Dir) < 0 ? -N : N;
}

// ---------------------------------------------------------------- orbits

FSatOrbit FSatOrbit::Moon(int32 Slot, uint32 Seed)
{
	FSatOrbit O;
	// people like to see their own moons go by: every one passes over home, from another side and a little off the middle
	const FVector Home(0, 0, 1);
	const double Az = Slot * 2.399963 + SatMath::Rand(Seed, 50u) * UE_DOUBLE_TWO_PI;
	const double Off = FMath::DegreesToRadians(9.0 + 5.0 * (Slot % 4)) * (Slot % 2 ? -1.0 : 1.0);
	O.Axis = FVector(FMath::Cos(Az), FMath::Sin(Az), 0) * FMath::Cos(Off) + Home * FMath::Sin(Off);
	O.Start = SatMath::Tangent(Home, O.Axis);
	O.Altitude = 14.0 + 4.0 * Slot;
	O.Turn = (4.4 - 0.35 * Slot) / (34.0 + 5.5 * Slot);    // quick enough to run into things
	return O;
}

FVector FSatOrbit::At(double Angle, double PlanetRadius) const
{
	return (Start * FMath::Cos(Angle) + (Axis ^ Start) * FMath::Sin(Angle)) * (PlanetRadius + Altitude);
}
