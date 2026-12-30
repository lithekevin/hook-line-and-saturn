#include "View/SatFx.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/SatMath.h"
#include "Engine/StaticMesh.h"
#include "Game/SatGameState.h"
#include "GameFramework/PlayerController.h"
#include "View/SatAssets.h"

float ASatFx::ShakeScale = 1.f;

ASatFx::ASatFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Rng.Initialize(20260101);
}

ASatFx* ASatFx::Get(const UObject* Context)
{
	const ASatGameState* G = ASatGameState::Get(Context);
	return G ? G->Fx.Get() : nullptr;
}

void ASatFx::BeginPlay()
{
	Super::BeginPlay();
	struct FDef { const TCHAR* Mesh; const TCHAR* Mat; int32 Reserve; };
	static const FDef Defs[ChNum] = {
		{ TEXT("fx_shard"), TEXT("M_Fx"), 512 }, { TEXT("fx_puff"), TEXT("M_Puff"), 512 }, { TEXT("fx_star"), TEXT("M_Fx"), 256 }, { TEXT("fx_box"), TEXT("M_Fx"), 256 },
		{ TEXT("fx_rope"), TEXT("M_Line"), 256 }, { TEXT("fx_quad"), TEXT("M_GlowDisc"), 128 }, { TEXT("fx_ring"), TEXT("M_GlowFlat"), 32 }, { TEXT("fx_quad"), TEXT("M_GlowRing"), 32 },
		{ TEXT("fx_beam"), TEXT("M_GlowBeam"), 8 }, { TEXT("fx_tail"), TEXT("M_GlowBeam"), 16 }, { TEXT("fx_quad"), TEXT("M_Blob"), 64 },
	};
	for (const FDef& D : Defs)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bDisableCollision = true;
		C->SetCastShadow(false);
		C->SetStaticMesh(USatAssets::Mesh(D.Mesh));
		C->SetMaterial(0, USatAssets::Mat(D.Mat));
		C->SetNumCustomDataFloats(4);
		C->bUseAttachParentBound = false;
		C->SetBoundsScale(1.f);
		C->RegisterComponent();
		Meshes.Add(C);
	}
}

// ---------------------------------------------------------------- lasting effects

void ASatFx::Burst(ESatBit Bit, const FVector& At, const FVector& Up, const FLinearColor& Colour, int32 Count, float Speed, float Size, float Life, float Spread, float Glow)
{
	if (Bits.Num() > 2600) Count /= 3;
	for (int32 i = 0; i < Count; ++i)
	{
		FBit B;
		const FVector Dir = (Up + Rng.GetUnitVector() * Spread * Rng.FRandRange(0.4f, 1.25f)).GetSafeNormal();
		B.P = At + Rng.GetUnitVector() * Size * 0.8;
		B.V = Dir * Speed * Rng.FRandRange(0.45f, 1.2f);
		B.Up = Up;
		B.Q = FQuat(Rng.GetUnitVector(), Rng.FRandRange(0.f, 6.28f));
		B.Spin = Rng.GetUnitVector() * Rng.FRandRange(2.f, 11.f);
		B.C = Colour * Rng.FRandRange(0.82f, 1.15f);
		B.Age = 0.f;
		B.Life = Life * Rng.FRandRange(0.6f, 1.15f);
		B.Size = Size * Rng.FRandRange(0.55f, 1.35f);
		B.Glow = Glow;
		B.Bit = (uint8)Bit;
		const bool bSoft = Bit == ESatBit::Puff;
		B.Drag = bSoft ? 2.6f : Bit == ESatBit::Star ? 2.2f : 0.7f;
		B.Fall = bSoft ? -60.f : Bit == ESatBit::Star ? 120.f : 1100.f;
		Bits.Add(B);
	}
}

void ASatFx::Shock(const FVector& At, const FVector& Up, float From, float To, float Life, const FLinearColor& Colour, float Alpha)
{
	Waves.Add({ At, Up, Colour, 0.f, Life, From, To, Alpha, 0 });
}

void ASatFx::Halo(const FVector& At, const FVector& Axis, float From, float To, float Life, const FLinearColor& Colour, float Alpha)
{
	Waves.Add({ At, Axis, Colour, 0.f, Life, From, To, Alpha, 2 });
}

void ASatFx::Flash(const FVector& At, float Size, float Life, const FLinearColor& Colour, float Alpha)
{
	Waves.Add({ At, FVector::UpVector, Colour, 0.f, Life, Size, Size * 0.4f, Alpha, 1 });
}

void ASatFx::Boom(const FVector& At, const FVector& Up, float Radius, const FLinearColor& Colour, const FLinearColor& Dust)
{
	const float R = Radius * 100.f;
	const float Big = FMath::Clamp(Radius / 6.f, 0.15f, 2.2f);
	Flash(At + Up * R * 0.5, R * 5.f + 200.f, 0.2f, FMath::Lerp(Colour, FLinearColor::White, 0.6f), 0.85f);
	Shock(At, Up, R * 0.6f, R * 4.2f + 400.f, 0.55f + 0.12f * Big, FMath::Lerp(Colour, FLinearColor::White, 0.45f), 1.f);
	Shock(At, Up, R * 0.3f, R * 2.4f + 200.f, 0.38f + 0.1f * Big, FLinearColor::White, 0.8f);
	const int32 Puffs = FMath::RoundToInt32(16 + 16 * Big);
	const FVector A = SatMath::AnyTangent(Up), B = Up ^ A;
	for (int32 i = 0; i < Puffs; ++i)
	{
		// a skirt of dust running outwards along the ground
		const float An = i * UE_TWO_PI / Puffs + Rng.FRandRange(-0.1f, 0.1f);
		const FVector Out = A * FMath::Cos(An) + B * FMath::Sin(An);
		FBit D;
		D.P = At + Out * R * 0.8 + Up * 30.0;
		D.V = Out * (420.f + 260.f * Big) * Rng.FRandRange(0.7f, 1.2f) + Up * Rng.FRandRange(60.f, 220.f);
		D.Up = Up; D.Q = FQuat(Rng.GetUnitVector(), Rng.FRandRange(0.f, 6.28f)); D.Spin = Rng.GetUnitVector() * 1.5;
		D.C = Dust * Rng.FRandRange(0.85f, 1.12f); D.Age = 0.f; D.Life = Rng.FRandRange(0.6f, 1.25f) * (0.8f + 0.25f * Big); D.Size = (34.f + 46.f * Big) * Rng.FRandRange(0.6f, 1.3f);
		D.Glow = 0.f; D.Drag = 2.4f; D.Fall = -40.f; D.Bit = (uint8)ESatBit::Puff;
		Bits.Add(D);
	}
	Burst(ESatBit::Shard, At + Up * R * 0.4, Up, FMath::Lerp(Dust, Colour, 0.35f), FMath::RoundToInt32(12 + 20 * Big), 900.f + 420.f * Big, 26.f + 22.f * Big, 1.3f, 0.95f);
	Burst(ESatBit::Star, At + Up * R * 0.6, Up, FMath::Lerp(Colour, FLinearColor::White, 0.25f), FMath::RoundToInt32(6 + 7 * Big), 1100.f, 15.f + 7.f * Big, 0.7f, 1.2f, 1.6f);

	const double Dist = FVector::Dist(Eye, At) / 100.0;
	Shake(FMath::Clamp(0.30f + 0.28f * Big, 0.f, 0.85f) * FMath::Clamp(1.25f - (float)Dist / (22.f + 14.f * Big), 0.f, 1.f));
}

void ASatFx::Pop(const FVector& At, const FVector& Up, const FString& Text, const FLinearColor& Colour, float Size, int32 Icon, float Life, int32 Row)
{
	if (PopList.Num() > 60) PopList.RemoveAt(0);
	FSatPop P;
	P.At = At; P.Up = Up; P.Text = Text; P.Colour = Colour; P.Size = Size; P.Icon = Icon; P.Life = Life; P.Row = Row;
	PopList.Add(P);
}

FRotator ASatFx::ShakeRotation() const
{
	const float S = Trauma * Trauma * ShakeScale;
	auto N = [this](float Row) { return FMath::PerlinNoise1D((float)Clock * 17.f + Row * 31.7f); };
	return FRotator(N(1) * 3.2f * S, N(2) * 3.2f * S, N(3) * 4.5f * S);
}

// ---------------------------------------------------------------- one frame only

void ASatFx::Put(EChannel C, const FTransform& T, const FLinearColor& Colour, float Fourth)
{
	Channels[C].T.Add(T);
	Channels[C].D.Append({ Colour.R, Colour.G, Colour.B, Fourth });
}

void ASatFx::Segment(const FVector& A, const FVector& B, float Width, const FLinearColor& Colour, float Glow)
{
	const FVector D = B - A;
	const double L = D.Size();
	if (L < 0.5) return;
	Put(ChRope, FTransform(FQuat::FindBetweenNormals(FVector::ForwardVector, D / L), A, FVector(L / 100.0, Width / 100.0, Width / 100.0)), Colour, Glow);
}

void ASatFx::Rope(const FVector& A, const FVector& B, float Sag, const FVector& Up, float Width, const FLinearColor& Colour, float Glow, int32 Pieces)
{
	if (Sag < 1.f) { Segment(A, B, Width, Colour, Glow); return; }
	FVector Last = A;
	for (int32 i = 1; i <= Pieces; ++i)
	{
		const float T = (float)i / Pieces;
		const FVector P = FMath::Lerp(A, B, (double)T) - Up * (Sag * 4.f * T * (1.f - T));
		Segment(Last, P, Width, Colour, Glow);
		Last = P;
	}
}

void ASatFx::Glow(const FVector& At, float Size, const FLinearColor& Colour, float Alpha)
{
	// the quad looks along +X: turn it to the camera
	const FVector To = (Eye - At).GetSafeNormal();
	Put(ChDisc, FTransform(SatMath::Frame(To, SatMath::Tangent(EyeQ.GetUpVector(), To)), At, FVector(1.0, Size / 100.0, Size / 100.0)), Colour, Alpha);
}

void ASatFx::RingFacing(const FVector& At, float Radius, const FLinearColor& Colour, float Alpha)
{
	const FVector To = (Eye - At).GetSafeNormal();
	Put(ChFacing, FTransform(SatMath::Frame(To, SatMath::Tangent(EyeQ.GetUpVector(), To)), At, FVector(1.0, Radius / 50.0, Radius / 50.0)), Colour, Alpha);
}

void ASatFx::RingFlat(const FVector& At, const FVector& Up, float Radius, const FLinearColor& Colour, float Alpha)
{
	Put(ChRing, FTransform(SatMath::Frame(SatMath::AnyTangent(Up), Up), At, FVector(Radius / 100.0, Radius / 100.0, 1.0)), Colour, Alpha);
}

void ASatFx::Cone(const FVector& At, const FVector& Along, float Length, float Width, const FLinearColor& Colour, float Alpha)
{
	Put(ChCone, FTransform(FQuat::FindBetweenNormals(FVector::ForwardVector, Along), At, FVector(Length / 100.0, Width / 22.0, Width / 22.0)), Colour, Alpha);
}

void ASatFx::Tail(const FVector& At, const FVector& Along, float Length, float Width, const FLinearColor& Colour, float Alpha)
{
	Put(ChTail, FTransform(FQuat::FindBetweenNormals(-FVector::ForwardVector, Along), At, FVector(Length / 100.0, Width / 50.0, Width / 50.0)), Colour, Alpha);
}

void ASatFx::Shadow(const FVector& At, const FVector& Up, float Radius, float Alpha)
{
	const FVector T = SatMath::AnyTangent(Up);
	Put(ChShadow, FTransform(SatMath::Frame(Up, T), At + Up * 5.0, FVector(1.0, Radius / 50.0, Radius / 50.0)), FLinearColor(0.02f, 0.02f, 0.05f), Alpha);
}

void ASatFx::Marker(const FVector& Dir, float Radius, const FLinearColor& Colour, float Spin, int32 Dashes, float Glow)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	const FVector A = SatMath::AnyTangent(Dir), B = Dir ^ A;
	const double Ang = Radius / G->Radius();
	const double Len = UE_TWO_PI * Radius / Dashes * 0.58;
	for (int32 i = 0; i < Dashes; ++i)
	{
		const double T = Spin + i * UE_DOUBLE_TWO_PI / Dashes;
		const FVector Out = A * FMath::Cos(T) + B * FMath::Sin(T);
		const FVector D = SatMath::Walk(Dir, Out, Ang);
		const FVector P = D * (FMath::Max(G->Ground(D), G->Sea()) * SatM + 9.0);
		Put(ChBox, FTransform(SatMath::Frame(SatMath::Tangent(D ^ Out, D), D), P, FVector(Len, FMath::Min(0.16 + Radius * 0.012, 0.26), 0.07)), Colour, Glow);
	}
}

// ---------------------------------------------------------------- frame

void ASatFx::Flush(int32 C)
{
	FChannel& Ch = Channels[C];
	UInstancedStaticMeshComponent* M = Meshes[C];
	const int32 N = Ch.T.Num();
	const int32 Have = M->GetInstanceCount();
	if (N > Have)
	{
		// grow in steps, spare ones are hidden by scale
		TArray<FTransform> Extra;
		Extra.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0)), FMath::Max(N - Have, 32));
		M->AddInstances(Extra, false, true, false);
	}
	const int32 Used = FMath::Max(N, Ch.Shown);
	if (Used > 0)
	{
		Ch.Shown = N;
		for (int32 i = N; i < Used; ++i) { Ch.T.Add(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0))); Ch.D.Append({ 0.f, 0.f, 0.f, 0.f }); }
		M->SetCustomData(0, Used - 1, Ch.D, false);
		M->BatchUpdateInstancesTransforms(0, Ch.T, true, true, true);
	}
	Ch.T.Reset();
	Ch.D.Reset();
}

void ASatFx::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	Trauma = FMath::Max(0.f, Trauma - Dt * 1.5f);
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		Eye = PC->PlayerCameraManager->GetCameraLocation();
		EyeQ = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
	}
	const ASatGameState* G = ASatGameState::Get(this);
	const double R = G ? G->Radius() * SatM : 1400.0;

	for (int32 i = Bits.Num() - 1; i >= 0; --i)
	{
		FBit& B = Bits[i];
		B.Age += Dt;
		if (B.Age >= B.Life) { Bits.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		B.V *= FMath::Exp(-B.Drag * (bSpace ? 0.55f : 1.f) * Dt);
		const FVector Up = B.P.GetSafeNormal();
		if (!bSpace) B.V -= Up * B.Fall * Dt;
		B.P += B.V * Dt;
		if (!bSpace && B.Fall > 0.f && B.P.SizeSquared() < R * R * 1.02 && G)
		{
			const double Floor = G->Ground(Up) * SatM + B.Size * 0.3;
			if (B.P.Size() < Floor) { B.P = Up * Floor; B.V = SatMath::Flat(B.V, Up) * 0.5 + Up * FMath::Abs(B.V | Up) * 0.35; B.Spin *= 0.5; }
		}
		const double Ang = B.Spin.Size() * Dt;
		if (Ang > 1e-5) B.Q = FQuat(B.Spin.GetUnsafeNormal(), Ang) * B.Q;
		const float T = B.Age / B.Life;
		const bool bSoft = B.Bit == (uint8)ESatBit::Puff;
		const float S = bSoft ? B.Size * (0.7f + 1.3f * FMath::Sqrt(T)) : B.Size * FMath::Min(1.f, (1.f - T) * 3.f);
		const EChannel Ch = B.Bit == (uint8)ESatBit::Shard ? ChShard : bSoft ? ChPuff : B.Bit == (uint8)ESatBit::Star ? ChStar : ChBox;
		if (bSoft)
		{
			// dust right in front of the eyes would be a grey wall
			const float Near = FMath::Clamp(((float)FVector::Dist(Eye, B.P) - S * 1.2f) / (S * 2.2f + 120.f), 0.f, 1.f);
			if (Near > 0.02f) Put(Ch, FTransform(B.Q, B.P, FVector(S / 100.0)), B.C * (1.f + B.Glow), 0.8f * Near * FMath::Min(1.f, T * 9.f) * FMath::Min(1.f, (1.f - T) * 1.35f));
		}
		else Put(Ch, FTransform(B.Q, B.P, FVector(S / 100.0 * (Ch == ChShard ? 2.0 : 1.0))), B.C, B.Glow);
	}

	for (int32 i = Waves.Num() - 1; i >= 0; --i)
	{
		FWave& W = Waves[i];
		W.Age += Dt;
		if (W.Age >= W.Life) { Waves.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		const float T = W.Age / W.Life;
		const float E = 1.f - FMath::Square(1.f - T);
		const float S = FMath::Lerp(W.From, W.To, E);
		const float Alpha = W.Alpha * (1.f - T) * (1.f - T * 0.4f);
		if (W.Kind == 1) Glow(W.P, S, W.C, Alpha);
		else if (W.Kind == 2) Put(ChFacing, FTransform(SatMath::Frame(W.Up, SatMath::AnyTangent(W.Up)), W.P, FVector(1.0, S / 50.0, S / 50.0)), W.C, Alpha);
		else if (bSpace || !G) RingFlat(W.P, W.Up, S, W.C, Alpha);
		else
		{
			// runs along the ground and round the curve of the planet, thinner and thinner
			const FVector D0 = W.P.GetSafeNormal(), A = SatMath::AnyTangent(D0), B = D0 ^ A;
			const double Ang = S / SatM / G->Radius();
			const float Wide = (2.5f + W.To * 0.0035f) * W.Alpha * FMath::Pow(1.f - T, 0.8f);
			if (Ang > 2.6 || Wide < 0.4f) continue;
			const int32 N = FMath::Clamp(FMath::RoundToInt32(S / 40.f), 24, 64);
			FVector Was;
			for (int32 k = 0; k <= N; ++k)
			{
				const double An = k * UE_DOUBLE_TWO_PI / N;
				const FVector D = SatMath::Walk(D0, A * FMath::Cos(An) + B * FMath::Sin(An), Ang);
				const FVector P = D * (FMath::Max(G->Ground(D), G->Sea()) * SatM + 14.0 + Wide * 0.7);
				// a line right in front of the eyes would look like a wall
				if (k) Segment(Was, P, Wide * FMath::Clamp((float)FVector::Dist(Eye, P) / 1100.f, 0.12f, 1.f), W.C, 1.5f);
				Was = P;
			}
		}
	}

	for (int32 i = PopList.Num() - 1; i >= 0; --i)
	{
		FSatPop& P = PopList[i];
		P.Age += Dt;
		if (P.Age >= P.Life) PopList.RemoveAt(i);
	}

	for (int32 c = 0; c < ChNum; ++c) Flush(c);
}
