#include "View/SatPlanet.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/SatData.h"
#include "Engine/Texture2D.h"
#include "Game/SatGameState.h"
#include "Game/SatLoot.h"
#include "Game/SatPawn.h"
#include "Game/SatSky.h"
#include "Test/SatScript.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "ProceduralMeshComponent.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"
#include "View/SatShot.h"

// ---------------------------------------------------------------- icosphere

const FSatIcosphere& FSatIcosphere::Get(int32 Level)
{
	static FSatIcosphere Levels[8];
	static FCriticalSection Lock;
	FScopeLock Guard(&Lock);
	Level = FMath::Clamp(Level, 0, 7);
	if (Levels[Level].Points.Num() == 0)
	{
		FSatIcosphere S;
		const float T = (1.f + FMath::Sqrt(5.f)) * 0.5f;
		for (const FVector3f& P : { FVector3f(-1, T, 0), FVector3f(1, T, 0), FVector3f(-1, -T, 0), FVector3f(1, -T, 0), FVector3f(0, -1, T), FVector3f(0, 1, T), FVector3f(0, -1, -T), FVector3f(0, 1, -T), FVector3f(T, 0, -1), FVector3f(T, 0, 1), FVector3f(-T, 0, -1), FVector3f(-T, 0, 1) }) S.Points.Add(P.GetSafeNormal());
		S.Triangles = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
		for (int32 L = 0; L < Level; ++L)
		{
			TMap<uint64, int32> Middle;
			Middle.Reserve(S.Triangles.Num() / 2);
			auto Mid = [&S, &Middle](int32 A, int32 B)
			{
				const uint64 Key = ((uint64)FMath::Min(A, B) << 32) | (uint32)FMath::Max(A, B);
				if (const int32* Known = Middle.Find(Key)) return *Known;
				const int32 I = S.Points.Add((S.Points[A] + S.Points[B]).GetSafeNormal());
				Middle.Add(Key, I);
				return I;
			};
			TArray<int32> Next;
			Next.Reserve(S.Triangles.Num() * 4);
			for (int32 i = 0; i < S.Triangles.Num(); i += 3)
			{
				const int32 A = S.Triangles[i], B = S.Triangles[i + 1], C = S.Triangles[i + 2];
				const int32 X = Mid(A, B), Y = Mid(B, C), Z = Mid(C, A);
				Next.Append({ A, X, Z, B, Y, X, C, Z, Y, X, Y, Z });
			}
			S.Triangles = MoveTemp(Next);
		}
		// Unreal wants clockwise triangles seen from outside
		for (int32 i = 0; i < S.Triangles.Num(); i += 3)
		{
			const FVector3f &A = S.Points[S.Triangles[i]], &B = S.Points[S.Triangles[i + 1]], &C = S.Points[S.Triangles[i + 2]];
			if ((((B - A) ^ (C - A)) | A) > 0) Swap(S.Triangles[i + 1], S.Triangles[i + 2]);
		}
		Levels[Level] = MoveTemp(S);
	}
	return Levels[Level];
}

// ---------------------------------------------------------------- set-up

namespace
{
	enum EDecorKind { Rock, Crystal, Icicle, Grass, Flower, Bush, Tree, Mushroom, Coral };

	/** Which sectors like which trees */
	const TCHAR* const DecorNames[] = {
		TEXT("rock_a"), TEXT("rock_b"), TEXT("rock_c"), TEXT("crystal_a"), TEXT("crystal_b"), TEXT("icicle_a"), TEXT("grass_a"), TEXT("grass_b"),
		TEXT("flower_a"), TEXT("flower_b"), TEXT("flower_c"), TEXT("bush_a"), TEXT("tree_pine"), TEXT("tree_round"), TEXT("tree_palm"), TEXT("mushroom_a"), TEXT("coral_a"), TEXT("coral_b"),
	};
	struct FDecorRule { int32 Kind; float Min, Max, Range; bool bShadow; float Density; };
	// density in pieces per square metre before the conditions in Grow
	const FDecorRule DecorRules[] = {
		{ Rock, 0.5f, 1.3f, 85.f, true, 0.030f }, { Rock, 0.5f, 1.2f, 85.f, true, 0.024f }, { Rock, 0.4f, 1.0f, 60.f, true, 0.030f },
		{ Crystal, 0.6f, 1.4f, 85.f, true, 0.018f }, { Crystal, 0.6f, 1.3f, 85.f, true, 0.014f }, { Icicle, 0.6f, 1.3f, 70.f, true, 0.030f },
		{ Grass, 0.7f, 1.3f, 34.f, false, 0.85f }, { Grass, 0.7f, 1.3f, 34.f, false, 0.55f },
		{ Flower, 0.8f, 1.25f, 34.f, false, 0.10f }, { Flower, 0.8f, 1.25f, 34.f, false, 0.09f }, { Flower, 0.8f, 1.25f, 34.f, false, 0.08f }, { Bush, 0.7f, 1.3f, 65.f, true, 0.035f },
		{ Tree, 0.75f, 1.35f, 130.f, true, 0.032f }, { Tree, 0.75f, 1.3f, 130.f, true, 0.026f }, { Tree, 0.8f, 1.25f, 130.f, true, 0.020f }, { Mushroom, 0.7f, 1.6f, 50.f, true, 0.024f },
		{ Coral, 0.7f, 1.5f, 75.f, true, 0.040f }, { Coral, 0.7f, 1.4f, 75.f, true, 0.034f },
	};
	constexpr int32 NumDecor = UE_ARRAY_COUNT(DecorNames);
	static_assert(NumDecor == UE_ARRAY_COUNT(DecorRules), "decor tables");

	FLinearColor Lin(const FColor& C) { return FLinearColor::FromSRGBColor(C); }
}

ASatPlanet::ASatPlanet()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Grower = CreateDefaultSubobject<USceneComponent>(TEXT("Grower"));
	Grower->SetupAttachment(Root);
	auto Shell = [this](const TCHAR* Name, USceneComponent* Parent)
	{
		UProceduralMeshComponent* C = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bUseAsyncCooking = false;
		return C;
	};
	Ground = Shell(TEXT("Ground"), Grower);
	Sea = Shell(TEXT("Sea"), Root);
	Sea->SetCastShadow(false);
	Dome = Shell(TEXT("Dome"), Root);
	Dome->SetCastShadow(false);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetIntensity(4.6f);
	Sun->DynamicShadowDistanceMovableLight = 16000.f;
	Sun->DynamicShadowCascades = 3;
	Sun->CascadeDistributionExponent = 2.4f;
	Sun->ShadowBias = 0.45f;
	Sun->bUseTemperature = false;
	Sun->SetSpecularScale(0.6f);

	Fire = CreateDefaultSubobject<UPointLightComponent>(TEXT("Fire"));
	Fire->SetupAttachment(Root);
	Fire->SetMobility(EComponentMobility::Movable);
	Fire->SetCastShadows(false);
	Fire->SetIntensityUnits(ELightUnits::Unitless);
	Fire->bUseInverseSquaredFalloff = false;
	Fire->LightFalloffExponent = 3.f;
	Fire->SetAttenuationRadius(1100.f);
	Fire->SetLightColor(FLinearColor(1.f, 0.55f, 0.22f));

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(Root);
	Post->bUnbound = true;
	FPostProcessSettings& S = Post->Settings;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.55f;
	S.bOverride_BloomThreshold = true; S.BloomThreshold = 0.9f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.25f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	S.bOverride_LensFlareIntensity = true; S.LensFlareIntensity = 0.f;
	S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.45f;
	S.bOverride_AmbientOcclusionRadius = true; S.AmbientOcclusionRadius = 70.f;
	S.bOverride_ToneCurveAmount = true; S.ToneCurveAmount = 0.7f;
	S.bOverride_ExpandGamut = true; S.ExpandGamut = 0.f;
	S.bOverride_BlueCorrection = true; S.BlueCorrection = 0.f;
	S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.06, 1.06, 1.06, 1.0);
	S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::None;
}

void ASatPlanet::BeginPlay()
{
	Super::BeginPlay();
	auto Sphere = [](UProceduralMeshComponent* C, int32 Level, UMaterialInterface* Mat)
	{
		const FSatIcosphere& S = FSatIcosphere::Get(Level);
		TArray<FVector> V, N;
		V.Reserve(S.Points.Num());
		for (const FVector3f& P : S.Points) { V.Add(FVector(P) * 100.0); N.Add(FVector(P)); }
		C->CreateMeshSection(0, V, S.Triangles, N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		C->SetMaterial(0, Mat);
	};
	Sphere(Sea, 5, USatAssets::Mat(TEXT("M_Water")));
	SkyMat = UMaterialInstanceDynamic::Create(USatAssets::Mat(TEXT("M_Sky")), this);
	Sphere(Dome, 3, SkyMat);
	Dome->SetWorldScale3D(FVector(6000.0));
	Sea->SetVisibility(false);

	auto Instanced = [this](const FString& Mesh, bool bShadow)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetStaticMesh(USatAssets::Mesh(Mesh));
		C->SetCastShadow(bShadow);
		C->bDisableCollision = true;
		C->RegisterComponent();
		return C;
	};
	for (int32 i = 0; i < NumDecor; ++i)
	{
		Decor.Add(Instanced(DecorNames[i], DecorRules[i].bShadow));
		// what is taller than a boot dissolves around the angler
		if (DecorRules[i].Kind != Grass && DecorRules[i].Kind != Flower) Decor.Last()->SetCustomPrimitiveDataFloat(6, 1.f);
	}
	DecorAt.Init(0.0, NumDecor);
	Clouds = Instanced(TEXT("cloud_a"), true);
	PlaceProps();
}

void ASatPlanet::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bBuilding) Pending.Wait();
	if (bDecorBusy) DecorPending.Wait();
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- ground

FColor ASatPlanet::Paint(const FPaintJob& J, const FVector3f& Dir, float Rel, float Steep)
{
	const FSatPalette& P = FSatData::Sector(J.Sector).Palette;
	const uint32 Seed = J.Terrain.Seed;
	const float Patch = SatMath::Noise(Dir * 4.3f, Seed + 501u) * 0.6f + SatMath::Noise(Dir * 9.7f, Seed + 502u) * 0.4f;
	const float H = FMath::Clamp(Rel / 0.05f, -1.f, 1.f);
	FLinearColor C = FMath::Lerp(Lin(P.Low), Lin(P.Mid), SatMath::Smooth(-0.75f, 0.10f, H + Patch * 0.35f));
	C = FMath::Lerp(C, Lin(P.High), SatMath::Smooth(0.20f, 0.85f, H + Patch * 0.3f));
	float Glow = 0.f;
	// grass creeps over gentle ground as the planet comes alive
	const float Green = J.Green;
	const float Lawn = SatMath::Smooth(0.52f - Green * 0.95f, 0.74f - Green * 0.95f, Patch * 0.5f + 0.18f - Steep * 1.3f - FMath::Max(0.f, H - 0.45f) * 0.9f);
	if (Green > 0.02f && Lawn > 0.f)
	{
		const float Mix = SatMath::Smooth(-0.3f, 0.4f, SatMath::Noise(Dir * 13.1f, Seed + 77u));
		C = FMath::Lerp(C, FMath::Lerp(Lin(P.Grass), Lin(P.Leaf), Mix * 0.55f), Lawn * 0.95f);
	}
	// beaches
	if (J.Sea > 0.0)
	{
		const float Over = (float)((J.Terrain.Radius * (1.0 + Rel)) - J.Sea);
		const float Beach = 1.f - SatMath::Smooth(0.25f, 0.85f, Over);
		C = FMath::Lerp(C, Lin(P.High) * 0.95f, Beach * 0.85f);
	}
	for (const FSatTerrain::FCrater& K : J.Terrain.Craters)
	{
		const float Dot = Dir | K.Dir;
		if (Dot < K.CosOuter) continue;
		const float D = FMath::Acos(FMath::Min(Dot, 1.f)) / K.Angle;
		const float In = (1.f - SatMath::Smooth(0.75f, 1.35f, D)) * FMath::Clamp(K.Depth / (K.Angle * 0.17f), 0.f, 1.f);
		C = FMath::Lerp(C, Lin(P.Crater), In * 0.8f);
		C = FMath::Lerp(C, Lin(FSatData::Class((ESatClass)K.Class).Colour), In * 0.22f * (1.f - SatMath::Smooth(0.f, 0.6f, D)));
	}
	// how much the glowing veins show, the shader draws them
	Glow = SatMath::Smooth(-0.15f, -0.65f, H) * (1.f - Lawn);
	FColor Out = C.ToFColorSRGB();
	Out.A = (uint8)FMath::Clamp(Glow * 255.f, 0.f, 255.f);
	return Out;
}

void ASatPlanet::StartBuild()
{
	const ASatGameState* G = ASatGameState::Get(this);
	bBuilding = true;
	BuiltSerial = G->TerrainSerial;
	BuiltGreen = G->Green();
	BuiltSector = G->Run.Sector;
	const double Radius = G->Radius();
	const int32 Level = Radius < 26.0 ? 5 : 6;
	// a copy: the game goes on while this is worked out on other threads
	const FPaintJob Job{ G->Terrain, G->Green(), G->Sea(), G->Run.Sector };
	Pending = Async(EAsyncExecution::ThreadPool, [Job, Radius, Level]() -> TSharedPtr<FBuilt>
	{
		const FSatIcosphere& S = FSatIcosphere::Get(Level);
		TSharedPtr<FBuilt> B = MakeShared<FBuilt>();
		const int32 N = S.Points.Num();
		B->Level = Level;
		B->Radius = Radius;
		B->Verts.SetNumUninitialized(N);
		B->Normals.SetNumZeroed(N);
		B->Colours.SetNumUninitialized(N);
		TArray<float> Rel;
		Rel.SetNumUninitialized(N);
		ParallelFor(N, [&](int32 i)
		{
			Rel[i] = Job.Terrain.Rel(S.Points[i]);
			B->Verts[i] = FVector(S.Points[i]) * (Radius * (1.0 + Rel[i]) * SatM);
		}, EParallelForFlags::BackgroundPriority);
		for (int32 i = 0; i < S.Triangles.Num(); i += 3)
		{
			const int32 A = S.Triangles[i], C = S.Triangles[i + 1], D = S.Triangles[i + 2];
			const FVector F = (B->Verts[D] - B->Verts[A]) ^ (B->Verts[C] - B->Verts[A]);
			B->Normals[A] += F; B->Normals[C] += F; B->Normals[D] += F;
		}
		ParallelFor(N, [&](int32 i)
		{
			B->Normals[i].Normalize();
			const float Steep = 1.f - (float)(B->Normals[i] | FVector(S.Points[i]));
			B->Colours[i] = Paint(Job, S.Points[i], Rel[i], Steep);
		}, EParallelForFlags::BackgroundPriority);
		return B;
	});
}

void ASatPlanet::FinishBuild()
{
	bBuilding = false;
	const TSharedPtr<FBuilt> B = Pending.Get();
	Pending.Reset();
	if (!B) return;
	const TArray<FVector2D> NoUV;
	const TArray<FProcMeshTangent> NoTangents;
	if (B->Level != BuiltLevel || Ground->GetNumSections() == 0)
	{
		Ground->CreateMeshSection(0, B->Verts, FSatIcosphere::Get(B->Level).Triangles, B->Normals, NoUV, B->Colours, NoTangents, false);
		Ground->SetMaterial(0, USatAssets::Mat(TEXT("M_Planet")));
	}
	else Ground->UpdateMeshSection(0, B->Verts, B->Normals, NoUV, B->Colours, NoTangents);
	BuiltLevel = B->Level;
	BuiltRadius = B->Radius;
	LastVerts = B->Verts.Num();
	bDecorStale = true;
}

// ---------------------------------------------------------------- plants and rocks

void ASatPlanet::Grow(const FDecorJob& J, int32 Index, TArray<FTransform>& Out)
{
	const FDecorRule& Rule = DecorRules[Index];
	const double R = J.Radius;
	const FSatTerrain& Terrain = J.Terrain;
	const float Green = J.Green;
	const int32 Sector = J.Sector;
	const double SeaR = J.Sea;
	const FVector& Eye = J.Eye;
	const uint32 Seed = Terrain.Seed * 31u + Index * 7u + 5u;
	const FVector3f EyeDir = FVector3f(Eye.GetSafeNormal());
	// a high camera sees further round the planet
	const double High = FMath::Max(0.0, Eye.Size() / SatM - R);
	// nobody can make out a blade of grass from up there
	const double Seen = Rule.Kind == Grass || Rule.Kind == Flower ? FMath::Clamp(1.4 - High / 85.0, 0.0, 1.0) : 1.0;
	const int32 Count = FMath::Min(200000, FMath::RoundToInt32(Seen * Rule.Density * 4.0 * UE_DOUBLE_PI * R * R));
	const float Reach = (float)FMath::Min(3.15, (Rule.Range + High * 1.2) / R);
	const float CosReach = FMath::Cos(Reach);

	Out.Reserve(512);
	for (int32 i = 0; i < Count && Out.Num() < 14000; ++i)
	{
		const FVector3f Dir = SatMath::Scatter(i, Seed);
		if ((Dir | EyeDir) < CosReach) continue;
		if (Dir.Z > 0.5f && FMath::Acos(FMath::Min(Dir.Z, 1.f)) * R < 6.5) continue;   // keep the home yard clear
		const float Patch = SatMath::Noise(Dir * 4.3f, Terrain.Seed + 501u) * 0.6f + SatMath::Noise(Dir * 9.7f, Terrain.Seed + 502u) * 0.4f;
		const float Luck = SatMath::Rand(Seed, i * 3u + 1u);
		float Chance = 0.f;
		switch (Rule.Kind)
		{
		case Rock: Chance = 0.9f - Green * 0.6f; break;
		case Crystal: Chance = (Patch < -0.10f ? 0.9f : 0.05f) * (Sector == 3 ? 2.f : 0.8f) * (1.f - Green * 0.4f); break;
		case Icicle: Chance = Sector == 2 ? 0.5f : FMath::Abs(Dir.X) > 0.8f ? 0.45f : 0.f; break;
		case Grass: Chance = Patch * 0.5f + 0.18f > 0.62f - Green * 0.95f ? 0.95f : 0.f; break;
		case Flower: Chance = Patch * 0.5f + 0.18f > 0.72f - Green * 0.95f ? 0.7f : 0.f; break;
		case Bush: Chance = Patch * 0.5f + 0.18f > 0.70f - Green * 0.62f ? 0.8f : 0.f; break;
		case Tree:
		{
			const int32 Which = Index - 12;    // pine, round, palm
			const float Likes[5][3] = { { 0.7f, 0.9f, 0.1f }, { 0.35f, 0.1f, 0.5f }, { 0.9f, 0.1f, 0.2f }, { 0.05f, 0.35f, 0.9f }, { 0.6f, 0.8f, 0.5f } };
			// groves with open meadows in between: the sky has to stay in sight
			Chance = Green > 0.3f && Patch * 0.5f + 0.18f > 0.80f - Green * 0.56f ? Likes[Sector][Which] : 0.f;
			break;
		}
		case Mushroom: Chance = Patch < 0.05f && Green > 0.15f ? 0.6f : 0.f; break;
		case Coral: Chance = Sector == 2 ? 0.75f : 0.f; break;
		default: break;
		}
		if (Luck > Chance) continue;
		const float Rel = Terrain.Rel(Dir);
		if (SeaR > 0.0 && R * (1.0 + Rel) < SeaR + (Rule.Kind == Coral ? -5.0 : 0.25)) continue;
		bool bHole = false;
		for (const FSatTerrain::FCrater& K : Terrain.Craters) if ((Dir | K.Dir) > FMath::Cos(K.Angle * 1.1f) && K.Depth > K.Angle * 0.03f) { bHole = true; break; }
		if (bHole) continue;
		const FVector D(Dir);
		bool bBuilt = false;
		for (const FVector4& P : J.Taken) if (SatMath::Angle(D, FVector(P)) * R < P.W + (Rule.Kind == Grass ? 0.2 : 0.9)) { bBuilt = true; break; }
		if (bBuilt) continue;
		const FVector N = Terrain.Normal(D);
		const bool bUpright = Rule.Kind == Tree || Rule.Kind == Bush || Rule.Kind == Mushroom;
		const FVector Up = (bUpright ? FMath::Lerp(D, N, 0.25) : FMath::Lerp(D, N, 0.85)).GetSafeNormal();
		if ((N | D) < (Rule.Kind == Rock || Rule.Kind == Crystal ? 0.75 : 0.88)) continue;
		const FVector Fwd = SatMath::AnyTangent(Up).RotateAngleAxis(SatMath::Rand(Seed, i * 3u + 2u) * 360.0, Up);
		const float Size = FMath::Lerp(Rule.Min, Rule.Max, SatMath::Rand(Seed, i * 3u + 3u));
		Out.Add(FTransform(SatMath::Frame(Fwd, Up), D * (R * (1.0 + Rel) * SatM - 3.0), FVector(Size)));
	}
}

uint32 ASatPlanet::DecorState() const
{
	// what plants depend on: ground, sector, how green it is, and where machines stand
	const ASatGameState* G = ASatGameState::Get(this);
	uint32 H = HashCombine(HashCombine(GetTypeHash(G->TerrainSerial), G->Run.Sector + 7u), (uint32)FMath::RoundToInt32(G->Green() * 60.f));
	for (const FSatPlaced& P : G->Run.Placed) H = HashCombine(H, HashCombine(GetTypeHash(FVector(P.Dir)), P.Type + 1u));
	return H;
}

void ASatPlanet::UpdateDecor(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager || BuiltRadius <= 0.0) return;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const double R = G->Radius();
	if (bDecorBusy && DecorPending.IsReady())
	{
		bDecorBusy = false;
		DecorNew = DecorPending.Get();
		DecorPending.Reset();
		DecorLeft = DecorNew ? NumDecor : 0;
	}
	// a few kinds per frame are handed over, so walking never hitches
	for (int32 k = 0; k < 2 && DecorLeft > 0; ++k)
	{
		const int32 i = NumDecor - DecorLeft--;
		Decor[i]->ClearInstances();
		DecorAt[i] = DecorNew->Radius;
		Decor[i]->SetRelativeScale3D(FVector(R / DecorAt[i]));
		if (DecorNew->Kinds[i].Num()) Decor[i]->AddInstances(DecorNew->Kinds[i], false, false, false);
	}
	// what stands there already rides along while the planet swells
	for (int32 i = 0; i < NumDecor; ++i)
	{
		if (DecorAt[i] <= 0.0 || Decor[i]->GetInstanceCount() == 0) continue;
		const double Want = R / DecorAt[i];
		if (Want < 0.7 || Want > 1.5) Decor[i]->ClearInstances();
		else if (FMath::Abs(Decor[i]->GetRelativeScale3D().X / Want - 1.0) > 0.0004) Decor[i]->SetRelativeScale3D(FVector(Want));
	}
	const bool bMoved = SatMath::Angle(Eye.GetSafeNormal(), DecorEye.GetSafeNormal()) * R > 5.0 || FMath::Abs(Eye.Size() - DecorEye.Size()) > 900.0;
	const bool bGrown = FMath::Abs(R / FMath::Max(DecorRadius, 0.1) - 1.0) > 0.03;
	if (!bDecorBusy && DecorLeft <= 0 && (bDecorStale || bMoved || bGrown || DecorKey != DecorState()))
	{
		bDecorBusy = true;
		bDecorStale = false;
		DecorEye = Eye;
		DecorRadius = R;
		DecorKey = DecorState();
		TSharedRef<FDecorJob> Job = MakeShared<FDecorJob>();
		Job->Terrain = G->Terrain;
		Job->Green = G->Green();
		Job->Sector = G->Run.Sector;
		Job->Sea = G->Sea();
		Job->Radius = R;
		Job->Eye = Eye;
		for (const FSatPlaced& P : G->Run.Placed) Job->Taken.Add(FVector4(FVector(P.Dir).GetSafeNormal(), FSatData::Machine(P.Machine()).Radius));
		// a hundred thousand spots to look at on a large planet: not while somebody waits for a picture
		DecorPending = Async(EAsyncExecution::ThreadPool, [Job]() -> TSharedPtr<FDecorList>
		{
			TSharedPtr<FDecorList> L = MakeShared<FDecorList>();
			L->Radius = Job->Radius;
			L->Kinds.SetNum(NumDecor);
			ParallelFor(NumDecor, [&](int32 i) { Grow(*Job, i, L->Kinds[i]); }, EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced);
			return L;
		});
	}

	// clouds once there is air to hold them
	const float Want = 26.f * SatMath::Smooth(5.f, 10.f, (float)G->Run.Decade());
	const int32 N = FMath::RoundToInt32(Want);
	if (Clouds->GetInstanceCount() != N)
	{
		Clouds->ClearInstances();
		TArray<FTransform> Fresh;
		Fresh.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.01)), N);
		if (N) Clouds->AddInstances(Fresh, false, true, false);
	}
	if (N)
	{
		TArray<FTransform> T;
		T.SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			FSatOrbit O;
			O.Axis = FMath::Lerp(FVector(0, 0, 1), SatMath::RandDir(77, i), 0.35).GetSafeNormal();
			O.Start = SatMath::AnyTangent(O.Axis);
			// spread over all latitudes: tilt the start off the equator
			const FVector D0 = SatMath::Walk(O.Start, O.Axis, SatMath::Rand(78, i, -1.2f, 1.2f));
			const FVector D = D0.RotateAngleAxis(FMath::RadiansToDegrees(SatMath::Rand(79, i) * 6.283 + G->Now() * 0.016), O.Axis);
			const double Alt = SatMath::Rand(80, i, 9.f, 13.f);
			const FVector Fwd = SatMath::Tangent(O.Axis ^ D, D);
			T[i] = FTransform(SatMath::Frame(Fwd, D), D * ((G->Radius() + Alt) * SatM), FVector(SatMath::Rand(81, i, 0.8f, 1.7f)));
		}
		Clouds->BatchUpdateInstancesTransforms(0, T, true, true, true);
	}
}

void ASatPlanet::PlaceProps()
{
	// the yard around the lighthouse: angle, metres, turn, name
	struct FProp { double Angle, Dist, Turn; const TCHAR* Mesh; };
	static const FProp Yard[] = {
		{ 20.f, 5.2f, 200.f, TEXT("prop_deckchair") }, { 48.f, 5.6f, 235.f, TEXT("prop_deckchair") }, { 34.f, 4.1f, 0.f, TEXT("prop_campfire") },
		{ 100.f, 3.9f, 15.f, TEXT("prop_barrel") }, { 112.f, 4.4f, 80.f, TEXT("prop_barrel") }, { 124.f, 3.8f, 30.f, TEXT("prop_crate") }, { 133.f, 4.6f, 10.f, TEXT("prop_crate") },
		{ 180.f, 5.4f, 180.f, TEXT("prop_sign") }, { 215.f, 4.6f, 40.f, TEXT("prop_flag") }, { 245.f, 4.8f, 250.f, TEXT("prop_mailbox") },
		{ 285.f, 5.0f, 110.f, TEXT("prop_bench") }, { 312.f, 5.4f, 0.f, TEXT("prop_lantern") }, { 160.f, 5.6f, 0.f, TEXT("prop_lantern") }, { 340.f, 6.2f, 60.f, TEXT("prop_anchor") }, { 262.f, 6.2f, 0.f, TEXT("prop_bollard") }, { 72.f, 6.2f, 0.f, TEXT("prop_bollard") },
	};
	for (const FProp& P : Yard)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetStaticMesh(USatAssets::Mesh(P.Mesh));
		C->RegisterComponent();
		Props.Add(C);
		PropAt.Add(FVector(P.Angle, P.Dist, P.Turn));
	}
}

// ---------------------------------------------------------------- light and sky

void ASatPlanet::UpdateLight(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const FSatSectorDef& Sector = FSatData::Sector(G->Run.Sector);
	const FSatPalette& P = Sector.Palette;
	const FVector Dir = G->SunDir();
	Sun->SetWorldRotation((-Dir).Rotation());
	const FLinearColor SunCol = Lin(P.Sun);
	Sun->SetLightColor(SunCol);

	UMaterialParameterCollection* M = USatAssets::Globals();
	auto Set = [this, M](const TCHAR* Name, const FLinearColor& V) { UKismetMaterialLibrary::SetVectorParameterValue(this, M, Name, V); };
	const FLinearColor Amb = Lin(P.Ambient), Air = Lin(P.Air);
	const float Thick = bHidden ? 0.f : 0.30f + 0.75f * SatMath::Smooth(0.f, 11.f, (float)G->Run.Decade());
	Set(TEXT("Misc"), FLinearColor(0.45f, 3.f + 26.f * Heat, 0.f, 0.f));
	Set(TEXT("SunDir"), FLinearColor(Dir.X, Dir.Y, Dir.Z, 0.f));
	Set(TEXT("SunCol"), SunCol);
	Set(TEXT("AmbSky"), Amb * 1.15f + Air * 0.10f + FLinearColor(0.05f, 0.05f, 0.06f));
	Set(TEXT("AmbGround"), Amb * 0.45f + Lin(P.Mid) * 0.16f + FLinearColor(0.02f, 0.02f, 0.03f));
	Set(TEXT("Air"), FLinearColor(Air.R, Air.G, Air.B, Thick));
	Set(TEXT("Water"), Lin(P.Water));
	Set(TEXT("Accent"), Lin(P.Accent));
	const APlayerController* Mine = GetWorld()->GetFirstPlayerController();
	const ASatPawn* Me = Mine ? Cast<ASatPawn>(Mine->GetPawn()) : nullptr;
	const FVector Head = Me ? Me->HeadCm() - Me->Dir * 30.0 : FVector::ZeroVector;
	Set(TEXT("Focus"), FLinearColor((float)Head.X, (float)Head.Y, (float)Head.Z, Me && G->bPlaying && !G->Nova.bActive && G->FallAge() < SatNova::FallCut && !USatScript::bCamera ? 1.f : 0.f));
	Set(TEXT("Planet"), FLinearColor(bHidden ? 1.f : (float)(G->Radius() * SatM), (float)((4.0 + 0.10 * G->Radius()) * SatM), (float)(G->Sea() * SatM), 0.f));

	const FString Name = G->bPlaying ? FString(TEXT("sky_")) + Sector.Id : FString(TEXT("sky_title"));
	if (Name != SkyShown)
	{
		SkyShown = Name;
		if (UTexture2D* T = USatAssets::Sky(Name)) { SkyMat->SetTextureParameterValue(TEXT("SkyA"), T); SkyMat->SetTextureParameterValue(TEXT("SkyB"), T); }
	}
	SkyMat->SetVectorParameterValue(TEXT("Spin"), FLinearColor((float)(G->Now() * 0.0016), 0.80f, 0.f, 0.f));

	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager) Dome->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation());

	const FVector FireDir = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(34.0, FVector(0, 0, 1)), 4.1 / G->Radius());
	Fire->SetWorldLocation(FireDir * ((G->Ground(FireDir) + 1.0) * SatM));
	const float Night = 1.f - SatMath::Smooth(-0.25f, 0.25f, (float)(FireDir | Dir));
	Fire->SetIntensity((2.2f + 5.0f * Night) * (0.88f + 0.12f * FMath::Sin((float)G->Now() * 11.f) * FMath::Sin((float)G->Now() * 7.3f)));
}

// ---------------------------------------------------------------- supernova

void ASatPlanet::ShowPlanet(bool bShow)
{
	bHidden = !bShow;
	Grower->SetVisibility(bShow, true);
	for (UInstancedStaticMeshComponent* C : Decor) C->SetVisibility(bShow);
	for (UStaticMeshComponent* C : Props) C->SetVisibility(bShow);
	Clouds->SetVisibility(bShow);
	Fire->SetVisibility(bShow);
	const ASatGameState* G = ASatGameState::Get(this);
	for (AActor* A : { (AActor*)G->Machines.Get(), (AActor*)G->Sky.Get(), (AActor*)G->Loot.Get() }) if (A) A->SetActorHiddenInGame(!bShow);
	if (G->Fx) G->Fx->bSpace = !bShow;
}

void ASatPlanet::TickNova(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double T = G->NovaAge();
	if (T < 0.0)
	{
		if (!bNova) return;
		bNova = bBoomed = false;
		Heat = 0.f;
		SetVeil(FLinearColor::White, 0.f);
		ShowPlanet(true);
		return;
	}
	ASatFx* Fx = G->Fx;
	USatAudio* Au = USatAudio::Get(this);
	if (!Fx || !Au) return;
	const FSatNova& N = G->Nova;
	const FSatPalette& Pal = FSatData::Sector(N.Sector).Palette;
	const double R = G->Radius() * SatM;
	const uint32 Sd = (uint32)G->WorldSeed + 977u;
	const FLinearColor Hot(1.f, 0.60f, 0.22f), Pale(1.f, 0.90f, 0.72f);
	if (!bNova)
	{
		bNova = true;
		Beams = 0;
		if (T < 1.0)
		{
			Au->Ui(TEXT("nova_charge"), 0.9f);
			if (N.bWhopper && G->Sky)
			{
				const FVector L = FVector(G->Sky->Whopper.Dir).GetSafeNormal();
				const float W = FSatData::Sector(N.Sector).WhopperRadius * 100.f;
				Fx->Boom(L * R, L, W * 0.0055f, Pale, Lin(Pal.Mid));
				// seen from space: a flash over the horizon, waves running round the planet, and a good part of the ground in the air
				Fx->Flash(L * (R + W * 0.8), W * 24.f, 0.5f, FLinearColor::White, 1.f);
				Fx->Flash(L * (R + W * 0.8), W * 13.f, 1.7f, Hot, 1.f);
				Fx->Halo(L * R * 0.96, L, W * 0.8f, (float)R * 1.5f + W, 1.5f, Pale, 0.9f);
				Fx->Halo(L * R * 0.80, L, W * 0.6f, (float)R * 2.1f + W, 2.3f, Hot, 0.6f);
				const int32 Spokes = 72;
				for (int32 i = 0; i < Spokes; ++i)
				{
					const FVector Rim = L.RotateAngleAxis(FMath::RadiansToDegrees(W / R) * 0.75, SatMath::AnyTangent(L)).RotateAngleAxis(i * 360.0 / Spokes, L);
					const FVector Out = -SatMath::Tangent(L, Rim);
					// a curtain that rises to one to three times the size of the thing and falls back
					const float High = FMath::Sqrt(2200.f * W * SatMath::Rand(Sd, 40 + i, 0.8f, 3.2f));
					Fx->Burst(ESatBit::Shard, Rim * R, (Rim + Out * 0.42).GetSafeNormal(), Lin(i % 3 ? Pal.Mid : Pal.Crater) * 1.25f, 4, High * 1.25f, W * SatMath::Rand(Sd, 140 + i, 0.05f, 0.13f), 4.4f, 0.16f);
					// dust that rolls away over the ground
					Fx->Burst(ESatBit::Puff, Rim * (R + W * 0.12), (Out + Rim * 0.22).GetSafeNormal(), FMath::Lerp(Lin(Pal.Mid), FLinearColor(0.9f, 0.82f, 0.72f), 0.45f), 2, W * SatMath::Rand(Sd, 240 + i, 3.0f, 10.0f), W * SatMath::Rand(Sd, 340 + i, 0.30f, 0.62f), 3.2f, 0.12f);
					if (i % 2) Fx->Burst(ESatBit::Star, Rim * R, (Rim + Out * 0.7).GetSafeNormal(), Pale, 2, W * 5.f, W * 0.05f, 1.6f, 0.5f, 2.5f);
				}
				Fx->Shake(1.f);
				Au->Ui(TEXT("impact_xl"), 1.f);
			}
		}
	}
	if (T < SatNova::Boom)
	{
		const float U = (float)(T / SatNova::Boom);
		Heat = U * U;
		Fx->Shake(Dt * (1.1f + 1.7f * U));
		// the landing itself whites out the picture for a moment
		const float Blink = N.bWhopper ? 0.62f * FMath::Square(FMath::Max(0.f, 1.f - (float)T / 0.45f)) : 0.f;
		SetVeil(Blink > 0.f ? FLinearColor(1.f, 0.97f, 0.90f) : FLinearColor(1.f, 0.86f, 0.66f), FMath::Max(Blink, 0.16f * U * U * U));
		// light breaks out of the ground, one crack after the other
		const int32 Most = 26;
		for (int32 i = 0; i < Most; ++i)
		{
			const float Born = 0.7f + 3.9f * FMath::Sqrt((float)i / Most);
			if (T < Born) break;
			const float Age = (float)T - Born, Open = 1.f - FMath::Exp(-Age * 2.2f);
			const FVector D = SatMath::RandDir(Sd, i);
			const float Flick = 0.8f + 0.2f * FMath::Sin((float)T * 21.f + i * 1.7f);
			const float Thin = SatMath::Rand(Sd, 300 + i, 0.6f, 1.3f);
			const FLinearColor Col = FMath::Lerp(Hot, Pale, 0.3f + 0.7f * U);
			Fx->Cone(D * R * 0.93, D, (float)R * (0.35f + 1.9f * Open * Thin), (float)R * 0.17f * Thin * Open, Col, 0.62f * Flick * Open);
			Fx->Glow(D * R * 1.01, (float)R * 0.40f * Thin * Open * Flick, Col, 0.85f);
			if (i >= Beams)
			{
				Beams = i + 1;
				Fx->Burst(ESatBit::Shard, D * R, D, Lin(i % 3 ? Pal.Mid : Pal.Crater), 9, (float)R * 0.55f, (float)R * 0.022f, 2.4f, 0.5f);
				Fx->Burst(ESatBit::Star, D * R, D, Pale, 5, (float)R * 0.7f, (float)R * 0.012f, 1.4f, 0.5f, 2.f);
				Au->Play(i % 2 ? TEXT("impact_m") : TEXT("impact_l"), D * R, 0.35f, 0.8f + 0.5f * U);
			}
		}
		Fx->Glow(FVector::ZeroVector, (float)R * (3.0f + 1.7f * U), Hot, 0.18f + 0.55f * U * U);
		return;
	}

	const float A = (float)(T - SatNova::Boom);
	if (!bBoomed)
	{
		bBoomed = true;
		Heat = 0.f;
		ShowPlanet(false);
		SetVeil(FLinearColor::White, 0.f);
		if (A < 1.f)
		{
			Au->Ui(TEXT("nova_boom"), 1.f);
			const FColor Bits[5] = { Pal.Low, Pal.Mid, Pal.High, Pal.Crater, Pal.Grass };
			for (int32 i = 0; i < 130; ++i)
			{
				const FVector D = SatMath::RandDir(Sd, 500 + i);
				Fx->Burst(ESatBit::Shard, D * R * 0.8, D, Lin(Bits[i % 5]) * 1.4f, 4, (float)R * SatMath::Rand(Sd, 700 + i, 0.4f, 1.5f), (float)R * 0.026f, 7.f, 0.35f, 0.12f);
				if (i % 2) Fx->Burst(ESatBit::Star, D * R * 0.6, D, i % 4 == 1 ? Pale : Hot, 3, (float)R * SatMath::Rand(Sd, 900 + i, 0.7f, 2.3f), (float)R * 0.016f, 6.f, 0.4f, 2.4f);
			}
			Fx->Flash(FVector::ZeroVector, (float)R * 11.f, 2.6f, Pale, 1.f);
			// rings at different tilts, none of them edge on
			FVector Cam(0, 0, 1);
			if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation().GetSafeNormal();
			for (int32 k = 0; k < 3; ++k) Fx->Halo(FVector::ZeroVector, (Cam * FMath::Cos(0.40 + 0.33 * k) + SatMath::Tangent(SatMath::RandDir(Sd, 40 + k), Cam) * FMath::Sin(0.40 + 0.33 * k)).GetSafeNormal(), (float)R * 0.8f, (float)R * (5.f + 2.f * k), 3.0f + 0.5f * k, k == 1 ? Hot : Pale, 0.75f);
			Fx->Shake(1.f);
		}
	}

	// what is left: a small hot star in a cloud of colours
	const float E = 1.f - FMath::Exp(-A * 0.55f);
	static const FLinearColor Gas[6] = { FLinearColor(0.46f, 0.12f, 0.62f), FLinearColor(0.90f, 0.22f, 0.16f), FLinearColor(0.05f, 0.42f, 0.48f), FLinearColor(1.f, 0.46f, 0.10f), FLinearColor(0.16f, 0.20f, 0.75f), FLinearColor(0.75f, 0.16f, 0.42f) };
	for (int32 i = 0; i < 15; ++i)
	{
		const FVector D = SatMath::RandDir(Sd, 60 + i);
		const float Out = SatMath::Rand(Sd, 80 + i, 0.4f, 2.5f) * (E + 0.012f * FMath::Min(A, 60.f));
		const float Big = SatMath::Rand(Sd, 100 + i, 1.9f, 4.0f) * (0.3f + 0.7f * E);
		Fx->Glow(D.RotateAngleAxis(A * 0.9f, FVector(0.3, 0.2, 0.93)) * R * Out, (float)R * Big, Gas[i % 6], (0.20f + 0.05f * FMath::Sin(A * 0.4f + i)) * FMath::Min(1.f, A * 2.f));
	}
	Fx->Glow(FVector::ZeroVector, (float)R * (0.75f + 0.05f * FMath::Sin(A * 2.f)), Pale, 0.8f);
	Fx->Glow(FVector::ZeroVector, (float)R * 0.26f, FLinearColor(1.f, 1.f, 1.f), 1.f);
	Fx->RingFacing(FVector::ZeroVector, (float)R * (0.9f + 3.1f * E), Gas[2] * 1.6f, 0.30f * (1.f - 0.5f * E));
	Fx->RingFacing(FVector::ZeroVector, (float)R * (0.6f + 2.1f * E), Gas[1] * 1.3f, 0.26f * (1.f - 0.4f * E));
	if (N.bWhopper && N.Sector == SatNumSectors - 1)
	{
		// the last one leaves its rings behind
		const FVector Axis = FVector(0.35, 0.25, 0.9).GetSafeNormal();
		for (int32 k = 0; k < 7; ++k) Fx->RingFlat(FVector::ZeroVector, Axis, (float)R * (0.95f + 0.17f * k + (k > 3 ? 0.10f : 0.f)) * (0.2f + 0.8f * E), FMath::Lerp(FLinearColor(1.f, 0.72f, 0.34f), FLinearColor(0.95f, 0.85f, 0.66f), (k % 3) * 0.5f), 0.55f);
	}
	if (FMath::FRand() < Dt * 16.f)
	{
		const FVector D = FMath::VRand();
		Fx->Burst(ESatBit::Star, D * R * FMath::FRandRange(0.3f, 2.6f), D, Gas[FMath::RandRange(0, 5)] * 1.5f + FLinearColor(0.2f, 0.2f, 0.2f), 1, (float)R * 0.03f, (float)R * 0.013f, 3.2f, 0.8f, 2.2f);
	}
}

void ASatPlanet::SetVeil(const FLinearColor& Colour, float Amount)
{
	FPostProcessSettings& S = Post->Settings;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = Amount * 5.f;
	S.bOverride_SceneColorTint = Amount > 0.f;
	S.SceneColorTint = FMath::Lerp(FLinearColor::White, Colour, Amount);
}

void ASatPlanet::Tick(float Dt)
{
	Super::Tick(Dt);
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	if (bBuilding && Pending.IsReady()) FinishBuild();
	const bool bStale = BuiltSerial != G->TerrainSerial || FMath::Abs(G->Radius() / FMath::Max(BuiltRadius, 0.1) - 1.0) > 0.02 || FMath::Abs(BuiltGreen - G->Green()) > 0.012f || BuiltSector != G->Run.Sector;
	if (!bBuilding && bStale) StartBuild();
	if (BuiltRadius > 0.0) Grower->SetWorldScale3D(FVector(G->Radius() / BuiltRadius));

	const double SeaR = G->Sea();
	Sea->SetVisibility(SeaR > 0.0 && !bHidden);
	if (SeaR > 0.0) Sea->SetWorldScale3D(FVector(SeaR));

	// the yard only moves when the ground under it does
	const bool bYard = PropSerial != G->TerrainSerial || FMath::Abs(PropRadius - G->Radius()) > 0.002;
	if (bYard) { PropSerial = G->TerrainSerial; PropRadius = G->Radius(); }
	for (int32 i = 0; bYard && i < Props.Num(); ++i)
	{
		const FVector Out = FVector(1, 0, 0).RotateAngleAxis(PropAt[i].X, FVector(0, 0, 1));
		const FVector D = SatMath::Walk(FVector(0, 0, 1), Out, PropAt[i].Y / G->Radius());
		const FVector Fwd = SatMath::Tangent(Out, D).RotateAngleAxis(PropAt[i].Z, D);
		Props[i]->SetWorldLocationAndRotation(D * ((G->Ground(D)) * SatM - 2.0), SatMath::Frame(Fwd, D));
	}
	TickNova(Dt);
	UpdateLight(Dt);
	if (!bHidden) UpdateDecor(Dt);
}
