// Every material of the game, built in code. The look is stylised: lit by one sun, with ambient light, sheen and
// air glow worked out in the shader, so no global illumination or reflection captures are needed.
#include "SatMaterials.h"

#include "Engine/Texture2D.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"

namespace
{
	UMaterialParameterCollection* Globals = nullptr;

	/** One material made of a single block of HLSL. */
	struct FBuilder
	{
		UPackage* Pkg = nullptr;
		UMaterial* Mat = nullptr;
		UMaterialExpressionCustom* Code = nullptr;
		int32 Row = 0;

		explicit FBuilder(const TCHAR* Name)
		{
			const FString PackageName = FString(TEXT("/Game/Sat/Mat/")) + Name;
			Pkg = CreatePackage(*PackageName);
			Pkg->FullyLoad();
			if (UObject* Old = StaticFindObject(UObject::StaticClass(), Pkg, Name))
			{
				// keep the object, meshes point at it: only empty it
				Mat = Cast<UMaterial>(Old);
				UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			}
			if (!Mat) Mat = NewObject<UMaterial>(Pkg, Name, RF_Public | RF_Standalone);
			Code = Make<UMaterialExpressionCustom>(-400);
			Code->Inputs.Reset();
			Code->AdditionalOutputs.Reset();
			Code->OutputType = CMOT_Float3;
			Code->Description = Name;
		}

		template <typename T> T* Make(int32 X = -900)
		{
			return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat, T::StaticClass(), X, 90 * Row++));
		}

		FBuilder& In(const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
		{
			FCustomInput& I = Code->Inputs.AddDefaulted_GetRef();
			I.InputName = Name;
			I.Input.Connect(Output, From);
			return *this;
		}
		void Instanced() { Mat->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true); }
		FBuilder& Colour() { UMaterialExpression* V = Make<UMaterialExpressionVertexColor>(); In(TEXT("VC"), V, 0); return In(TEXT("VA"), V, 4); }
		FBuilder& UV() { return In(TEXT("UV"), Make<UMaterialExpressionTextureCoordinate>()); }
		FBuilder& World() { return In(TEXT("WP"), Make<UMaterialExpressionWorldPosition>()); }
		FBuilder& Normal() { return In(TEXT("N"), Make<UMaterialExpressionVertexNormalWS>()); }
		FBuilder& View() { return In(TEXT("V"), Make<UMaterialExpressionCameraVectorWS>()); }
		FBuilder& Camera() { return In(TEXT("Cam"), Make<UMaterialExpressionCameraPositionWS>()); }
		FBuilder& Time() { return In(TEXT("T"), Make<UMaterialExpressionTime>()); }
		FBuilder& Global(const TCHAR* Name)
		{
			auto* E = Make<UMaterialExpressionCollectionParameter>();
			E->Collection = Globals;
			E->ParameterName = Name;
			E->ParameterId = Globals->GetParameterId(Name);
			return In(Name, E);
		}
		FBuilder& Light() { return Global(TEXT("SunDir")).Global(TEXT("SunCol")).Global(TEXT("AmbSky")).Global(TEXT("AmbGround")).Global(TEXT("Air")).Global(TEXT("Misc")); }
		FBuilder& Scalar(const TCHAR* Name, float Default, int32 PrimitiveData = -1)
		{
			auto* E = Make<UMaterialExpressionScalarParameter>();
			E->ParameterName = Name;
			E->DefaultValue = Default;
			if (PrimitiveData >= 0) { E->bUseCustomPrimitiveData = true; E->PrimitiveDataIndex = (uint8)PrimitiveData; }
			return In(Name, E);
		}
		FBuilder& Vector(const TCHAR* Name, const FLinearColor& Default, int32 PrimitiveData = -1)
		{
			auto* E = Make<UMaterialExpressionVectorParameter>();
			E->ParameterName = Name;
			E->DefaultValue = Default;
			if (PrimitiveData >= 0) { E->bUseCustomPrimitiveData = true; E->PrimitiveDataIndex = (uint8)PrimitiveData; }
			return In(Name, E);
		}
		FBuilder& Instance3(const TCHAR* Name, int32 Index, const FLinearColor& Default)
		{
			auto* E = Make<UMaterialExpressionPerInstanceCustomData3Vector>();
			E->DataIndex = Index;
			E->ConstDefaultValue = Default;
			return In(Name, E);
		}
		FBuilder& Instance1(const TCHAR* Name, int32 Index, float Default)
		{
			auto* E = Make<UMaterialExpressionPerInstanceCustomData>();
			E->DataIndex = Index;
			E->ConstDefaultValue = Default;
			return In(Name, E);
		}
		FBuilder& Texture(const TCHAR* Name, const TCHAR* Default)
		{
			auto* E = Make<UMaterialExpressionTextureObjectParameter>();
			E->ParameterName = Name;
			E->Texture = LoadObject<UTexture2D>(nullptr, Default);
			if (!E->Texture) E->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			E->SamplerType = SAMPLERTYPE_Color;
			return In(Name, E);
		}
		FBuilder& Out(const TCHAR* Name, ECustomMaterialOutputType Type)
		{
			FCustomOutput& O = Code->AdditionalOutputs.AddDefaulted_GetRef();
			O.OutputName = Name;
			O.OutputType = Type;
			return *this;
		}

		/** Whatever stands between the eye and the angler dissolves, and so does anything right at the lens. */
		void SeeThrough()
		{
			Mat->BlendMode = BLEND_Masked;
			Mat->OpacityMaskClipValue = 0.5f;
			auto* C = Make<UMaterialExpressionCustom>(-400);
			C->Inputs.Reset();
			C->OutputType = CMOT_Float1;
			C->Description = TEXT("SeeThrough");
			auto Link = [C](const TCHAR* Name, UMaterialExpression* E) { FCustomInput& I = C->Inputs.AddDefaulted_GetRef(); I.InputName = Name; I.Input.Connect(0, E); };
			Link(TEXT("WP"), Make<UMaterialExpressionWorldPosition>());
			Link(TEXT("Cam"), Make<UMaterialExpressionCameraPositionWS>());
			auto* F = Make<UMaterialExpressionCollectionParameter>();
			F->Collection = Globals;
			F->ParameterName = TEXT("Focus");
			F->ParameterId = Globals->GetParameterId(TEXT("Focus"));
			Link(TEXT("Focus"), F);
			auto* Tall = Make<UMaterialExpressionScalarParameter>();
			Tall->ParameterName = TEXT("Tall");
			Tall->DefaultValue = 0.f;
			Tall->bUseCustomPrimitiveData = true;
			Tall->PrimitiveDataIndex = 6;
			Link(TEXT("Tall"), Tall);
			C->Code = TEXT(R"(
if (GetShadowReplaceState()) return 1.0;
float3 E = WSDemote(Cam);
float3 D = WSDemote(WP) - E;
float3 A = Focus.xyz - E;
float len = max(length(A), 1.0);
A /= len;
float along = dot(D, A);
float off = length(D - A * along);
float keep = smoothstep(18.0, 55.0, length(D));
if (Focus.w > 0.5)
{
	float wide = lerp(80.0, 140.0, saturate(along / len));
	if (along < len - 95.0) keep = min(keep, smoothstep(wide * 0.75, wide * 1.6, off) * 0.90 + 0.10);
	// plants and rocks right where the angler stands
	if (Tall > 0.5) keep = min(keep, smoothstep(140.0, 320.0, length(WSDemote(WP) - Focus.xyz)) * 0.90 + 0.10);
}
return keep > InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8) * 0.98 + 0.01 ? 1.0 : 0.0;
)");
			Mat->GetEditorOnlyData()->OpacityMask.Connect(0, C);
		}

		bool Finish(const FString& Hlsl)
		{
			Code->Code = Hlsl;
			Code->RebuildOutputs();
			UMaterialEditorOnlyData* D = Mat->GetEditorOnlyData();
			D->EmissiveColor.Connect(0, Code);
			for (int32 i = 0; i < Code->AdditionalOutputs.Num(); ++i)
			{
				const FName O = Code->AdditionalOutputs[i].OutputName;
				if (O == TEXT("OBase")) D->BaseColor.Connect(i + 1, Code);
				if (O == TEXT("OMetal")) D->Metallic.Connect(i + 1, Code);
				if (O == TEXT("ORough")) D->Roughness.Connect(i + 1, Code);
				if (O == TEXT("OSpec")) D->Specular.Connect(i + 1, Code);
				if (O == TEXT("ONormal")) D->Normal.Connect(i + 1, Code);
				if (O == TEXT("OAlpha")) D->Opacity.Connect(i + 1, Code);
			}
			Mat->PreEditChange(nullptr);
			Mat->PostEditChange();
			return SatImport::Save(Pkg, Mat);
		}
	};

	/** Shared by everything that stands in the light. */
	const TCHAR* AmbientCode = TEXT(R"(
float3 P = WSDemote(WP);
float3 Up = normalize(P);
float3 v = normalize(V);
float day = smoothstep(-0.30, 0.28, dot(Up, SunDir.xyz));
float night = lerp(Misc.x, 1.0, day);
)");

	const TCHAR* MainCode = TEXT(R"(
float3 n = normalize(N);
float hi = max(VC.r, VC.b);
// pure magenta in the art means: this player's colour
float team = step(VC.g, 0.14 * hi) * step(abs(VC.r - VC.b), 0.10) * step(0.12, hi);
float3 c = pow(max(VC, 0.0), 2.2);
c = lerp(c, Team.rgb * pow(hi, 2.2), team);
float rough = saturate(UV.x);
float metal = saturate(UV.y);
float lum = dot(c, float3(0.3, 0.59, 0.11));

// golden, and cosmic above that
float g1 = saturate(Gold);
float g2 = saturate(Gold - 1.0);
float3 rich = lerp(float3(0.40, 0.15, 0.012), float3(1.0, 0.70, 0.17), saturate(sqrt(lum) * 1.25));
float ph = lum * 0.8 + dot(n, v) * 0.9 + T * 0.12 + dot(P, float3(0.0011, 0.0017, 0.0013));
float3 rain = 0.5 + 0.5 * cos(6.2831 * (ph + float3(0.0, 0.33, 0.67)));
rich = lerp(rich, lerp(rain * rain, float3(1, 1, 1), 0.10), g2);
c = lerp(c, rich, g1);
metal = lerp(metal, 0.7, g1 * (1.0 - g2));
rough = lerp(rough, 0.30, g1);

float hemi = dot(n, Up) * 0.5 + 0.5;
float3 amb = lerp(AmbGround.rgb, AmbSky.rgb, hemi) * night;
float3 e = c * amb * (1.0 - metal * 0.4);

// a painted reflection: bright horizon, soft sun
float3 r = reflect(-v, n);
float h = dot(r, Up);
float3 env = lerp(AmbGround.rgb * 0.7, AmbSky.rgb * 1.5, smoothstep(-0.15, 0.55, h)) + Air.rgb * exp(-abs(h) * 6.0) * 0.8;
env += SunCol.rgb * pow(saturate(dot(r, SunDir.xyz)), 24.0) * 0.35;
float shine = lerp(0.10 * (1.0 - rough), 1.25, metal);
float rim = pow(1.0 - saturate(dot(n, v)), 3.5);
e += lerp(float3(1, 1, 1), c, metal) * env * shine * (0.4 + 0.6 * rim + metal * 0.6) * night;
e += Air.rgb * rim * (0.16 + 0.30 * saturate(dot(n, SunDir.xyz) + 0.3)) * (0.3 + lum) * night;

e += c * VA * Misc.y;
float sp = pow(saturate(sin(dot(P, float3(0.09, 0.13, 0.11)) + T * 3.0) * sin(dot(P, float3(0.17, -0.07, 0.05)) - T * 2.1)), 14.0);
e += rich * g1 * (rim * 1.1 + sp * 5.0 + 0.12);
e = lerp(e, float3(1.0, 0.93, 0.80) * 1.5, saturate(Flash));

OBase = c;
OMetal = metal * 0.75;
ORough = max(rough, 0.18);
OSpec = 0.35;
return e;
)");

	const TCHAR* PlanetCode = TEXT(R"(
// glowing veins in the deep places: too thin for the vertices, so they are drawn here
float vein = 0.0;
if (VA > 0.02)
{
	float3 g = Up * 11.0 + 0.35 * sin(Up.yzx * 23.0);
	float3 cell = floor(g), f = frac(g);
	f = f * f * (3.0 - 2.0 * f);
	float k[8];
	[unroll] for (int i = 0; i < 8; ++i)
	{
		float3 o = float3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
		k[i] = frac(sin(dot(cell + o, float3(127.1, 311.7, 74.7))) * 43758.5453);
	}
	float no = lerp(lerp(lerp(k[0], k[1], f.x), lerp(k[2], k[3], f.x), f.y), lerp(lerp(k[4], k[5], f.x), lerp(k[6], k[7], f.x), f.y), f.z);
	vein = smoothstep(0.030, 0.006, abs(no - 0.5)) * VA;
}
// low-poly facets without splitting a single vertex
float3 fn = normalize(cross(ddx(P), ddy(P)));
fn = dot(fn, v) < 0.0 ? -fn : fn;
float3 n = normalize(lerp(normalize(N), fn, 0.8));
float tint = frac(sin(dot(floor(fn * 60.0 + 0.5), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float3 c = lerp(pow(max(VC, 0.0), 2.2) * (0.90 + 0.20 * tint), Accent.rgb, vein * 0.8);
float hemi = dot(n, Up) * 0.5 + 0.5;
float3 amb = lerp(AmbGround.rgb, AmbSky.rgb, hemi) * night;
float3 e = c * amb;
float rim = pow(1.0 - saturate(dot(n, v)), 4.0);
e += Air.rgb * rim * Air.a * (0.10 + 0.45 * day);
e += Accent.rgb * vein * Misc.y * 0.55 * (0.75 + 0.25 * sin(T * 1.3 + dot(P, float3(0.004, 0.003, 0.005))));
OBase = c;
ORough = 0.88;
OSpec = 0.2;
ONormal = n;
return e;
)");

	const TCHAR* SkyCode = TEXT(R"(
float3 d = -normalize(V);
float3 C = WSDemote(Cam);
float a = Spin.x;
float3 q = float3(d.x * cos(a) - d.y * sin(a), d.x * sin(a) + d.y * cos(a), d.z);
float2 uv = float2(atan2(q.y, q.x) * 0.15915494 + 0.5, acos(clamp(q.z, -1.0, 1.0)) * 0.31830989);
float3 col = lerp(Texture2DSampleLevel(SkyA, SkyASampler, uv, 0).rgb, Texture2DSampleLevel(SkyB, SkyBSampler, uv, 0).rgb, saturate(Blend)) * Spin.y;

// crisp stars on top of the painting
[unroll] for (int k = 0; k < 2; ++k)
{
	float3 g = q * (k == 0 ? 62.0 : 118.0);
	float3 cell = floor(g);
	float r = frac(sin(dot(cell, float3(127.1, 311.7, 74.7))) * 43758.5453);
	if (r > 0.982)
	{
		float3 o = frac(sin(float3(dot(cell, float3(269.5, 183.3, 246.1)), dot(cell, float3(113.5, 271.9, 124.6)), dot(cell, float3(419.2, 371.9, 168.2)))) * 43758.5453) - 0.5;
		float dist = length(frac(g) - 0.5 - o * 0.6);
		float tw = 0.65 + 0.35 * sin(T * (1.5 + 40.0 * (r - 0.982) * 10.0) + r * 900.0);
		col += smoothstep(0.10, 0.0, dist) * tw * (r - 0.982) / 0.018 * lerp(float3(1.0, 0.85, 0.65), float3(0.75, 0.88, 1.0), frac(r * 77.0)) * 1.6;
	}
}

float sd = dot(d, SunDir.xyz);
float3 sun = SunCol.rgb * (smoothstep(0.99925, 0.99955, sd) * 5.0 + pow(saturate(sd), 700.0) * 0.8 + pow(saturate(sd), 48.0) * 0.10);

// air around the planet, worked out along the ray: glows at the horizon and as a halo from far away
float R = Planet.x;
float tca = max(0.0, -dot(C, d));
float3 near = C + d * tca;
float b = length(near);
float3 un = near / max(b, 1.0);
float alt = max(0.0, b - R) / max(Planet.y, 1.0);
float path = tca > 0.0 ? 1.0 : pow(saturate(1.0 - dot(d, un)), 3.0);
float lit = smoothstep(-0.35, 0.40, dot(un, SunDir.xyz));
float glow = (exp(-alt * 2.4) * 0.55 + exp(-alt * 8.0) * 0.55) * path * Air.a;
col = col * (1.0 - saturate(glow * 0.6)) + Air.rgb * glow * lerp(0.10, 1.0, lit) + sun;
return col;
)");

	const TCHAR* SolidFxCode = TEXT(R"(
float3 n = normalize(N);
float s = smoothstep(-0.35, 0.65, dot(n, SunDir.xyz));
float3 c = Tint;
float3 e = c * lerp(AmbGround.rgb + AmbSky.rgb * 0.5, SunCol.rgb * 0.55 + AmbSky.rgb * 0.6, s) * night * (1.0 - saturate(Glow));
e += c * Glow;
return e;
)");

	/** Dust: thick in the middle, nothing at the edge, and it does not cut into the ground */
	const TCHAR* PuffCode = TEXT(R"(
float3 n = normalize(N);
float s = smoothstep(-0.6, 0.8, dot(n, SunDir.xyz));
float3 e = Tint * lerp(AmbGround.rgb + AmbSky.rgb * 0.55, SunCol.rgb * 0.5 + AmbSky.rgb * 0.6, s) * night;
OAlpha = saturate(Alpha * smoothstep(0.02, 0.92, saturate(dot(n, normalize(V)))) * saturate((SD - PD) / 70.0));
return e;
)");

	const TCHAR* LineCode = TEXT(R"(
float3 n = normalize(N);
float s = 0.55 + 0.45 * saturate(dot(n, normalize(V)));
return Tint * Glow * s;
)");

	FString GlowCode(int32 Shape)
	{
		static const TCHAR* Shapes[] = {
			TEXT("float2 q = UV * 2.0 - 1.0; float r = length(q); float a = pow(saturate(1.0 - r), 1.8);"),                                            // soft disc
			TEXT("float2 q = UV * 2.0 - 1.0; float r = length(q); float a = smoothstep(0.70, 0.90, r) * smoothstep(1.0, 0.93, r);"),                   // ring
			TEXT("float a = pow(saturate(1.0 - UV.x), 1.6) * pow(saturate(1.0 - abs(UV.y * 2.0 - 1.0)), 1.3);"),                                      // streak along U
			TEXT("float f = saturate(abs(dot(normalize(N), normalize(V)))); float a = pow(f, 1.6) * pow(saturate(1.0 - UV.y), 1.5);"),                // volume beam along V
			TEXT("float a = 1.0;"),                                                                                                                    // flat
		};
		return FString(Shapes[Shape]) + TEXT("\nOAlpha = saturate(a * Alpha);\nreturn Tint * a * Alpha;");
	}
}

int32 SatImport::MakeMaterials()
{
	int32 Made = 0;
	{
		const TCHAR* Path = TEXT("/Game/Sat/Mat/MPC_Sat");
		UPackage* Pkg = CreatePackage(Path);
		Pkg->FullyLoad();
		Globals = FindObject<UMaterialParameterCollection>(Pkg, TEXT("MPC_Sat"));
		if (!Globals) Globals = NewObject<UMaterialParameterCollection>(Pkg, TEXT("MPC_Sat"), RF_Public | RF_Standalone);
		auto Add = [](const TCHAR* Name, const FLinearColor& V)
		{
			for (FCollectionVectorParameter& P : Globals->VectorParameters) if (P.ParameterName == Name) { P.DefaultValue = V; return; }
			FCollectionVectorParameter P;
			P.ParameterName = Name;
			P.DefaultValue = V;
			Globals->VectorParameters.Add(P);
		};
		Add(TEXT("SunDir"), FLinearColor(0.5f, 0.3f, 0.8f, 0.f));
		Add(TEXT("SunCol"), FLinearColor(1.f, 0.9f, 0.75f, 1.f));
		Add(TEXT("AmbSky"), FLinearColor(0.22f, 0.28f, 0.42f, 1.f));
		Add(TEXT("AmbGround"), FLinearColor(0.16f, 0.12f, 0.13f, 1.f));
		Add(TEXT("Air"), FLinearColor(0.35f, 0.7f, 0.85f, 0.6f));
		Add(TEXT("Water"), FLinearColor(0.05f, 0.3f, 0.36f, 1.f));
		Add(TEXT("Planet"), FLinearColor(1400.f, 500.f, 0.f, 0.f));   // radius, height of the air, sea radius
		Add(TEXT("Misc"), FLinearColor(0.45f, 3.0f, 0.f, 0.f));        // ambient at night, strength of glowing parts
		Add(TEXT("Accent"), FLinearColor(1.f, 0.5f, 0.2f, 1.f));
		Add(TEXT("Focus"), FLinearColor(0.f, 0.f, 0.f, 0.f));            // the angler's head, a = on
		Globals->PostEditChange();
		if (!Save(Pkg, Globals)) return -1;
		++Made;
	}
	bool bOk = true;
	const FLinearColor White(1, 1, 1, 1);

	{
		FBuilder B(TEXT("M_Sat"));
		B.Instanced();
		B.Colour().UV().World().Normal().View().Time().Light();
		B.Vector(TEXT("Team"), FLinearColor(0.9f, 0.12f, 0.08f, 1.f), 0).Scalar(TEXT("Gold"), 0.f, 4).Scalar(TEXT("Flash"), 0.f, 5);
		B.Out(TEXT("OBase"), CMOT_Float3).Out(TEXT("OMetal"), CMOT_Float1).Out(TEXT("ORough"), CMOT_Float1).Out(TEXT("OSpec"), CMOT_Float1);
		B.SeeThrough();
		bOk &= B.Finish(FString(AmbientCode) + MainCode); ++Made;
	}
	{
		FBuilder B(TEXT("M_Planet"));
		B.Mat->bTangentSpaceNormal = false;
		B.Colour().World().Normal().View().Time().Light().Global(TEXT("Accent"));
		B.Out(TEXT("OBase"), CMOT_Float3).Out(TEXT("ORough"), CMOT_Float1).Out(TEXT("OSpec"), CMOT_Float1).Out(TEXT("ONormal"), CMOT_Float3);
		bOk &= B.Finish(FString(AmbientCode) + PlanetCode); ++Made;
	}
	{
		FBuilder B(TEXT("M_Sky"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->TwoSided = true;
		B.Mat->bIsSky = true;
		B.View().Camera().Time().Global(TEXT("SunDir")).Global(TEXT("SunCol")).Global(TEXT("Air")).Global(TEXT("Planet"));
		B.Texture(TEXT("SkyA"), TEXT("/Game/Sat/Sky/sky_orbit.sky_orbit")).Texture(TEXT("SkyB"), TEXT("/Game/Sat/Sky/sky_orbit.sky_orbit")).Scalar(TEXT("Blend"), 0.f).Vector(TEXT("Spin"), FLinearColor(0.f, 1.f, 0.f, 0.f));
		bOk &= B.Finish(SkyCode); ++Made;
	}
	{
		FBuilder B(TEXT("M_Fx"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Instanced();
		B.World().Normal().View().Light().Instance3(TEXT("Tint"), 0, White).Instance1(TEXT("Glow"), 3, 0.f);
		bOk &= B.Finish(FString(AmbientCode) + SolidFxCode); ++Made;
	}
	{
		FBuilder B(TEXT("M_Puff"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->BlendMode = BLEND_Translucent;
		B.Instanced();
		B.World().Normal().View().Light().Instance3(TEXT("Tint"), 0, White).Instance1(TEXT("Alpha"), 3, 1.f)
			.In(TEXT("SD"), B.Make<UMaterialExpressionSceneDepth>()).In(TEXT("PD"), B.Make<UMaterialExpressionPixelDepth>()).Out(TEXT("OAlpha"), CMOT_Float1);
		bOk &= B.Finish(FString(AmbientCode) + PuffCode); ++Made;
	}
	{
		FBuilder B(TEXT("M_Line"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Instanced();
		B.Normal().View().Instance3(TEXT("Tint"), 0, White).Instance1(TEXT("Glow"), 3, 1.f);
		bOk &= B.Finish(LineCode); ++Made;
	}
	const TCHAR* GlowNames[] = { TEXT("M_GlowDisc"), TEXT("M_GlowRing"), TEXT("M_GlowStreak"), TEXT("M_GlowBeam"), TEXT("M_GlowFlat") };
	for (int32 i = 0; i < 5; ++i)
	{
		FBuilder B(GlowNames[i]);
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->BlendMode = BLEND_Additive;
		B.Mat->TwoSided = true;
		B.Instanced();
		B.UV().Normal().View().Instance3(TEXT("Tint"), 0, White).Instance1(TEXT("Alpha"), 3, 1.f).Out(TEXT("OAlpha"), CMOT_Float1);
		bOk &= B.Finish(GlowCode(i)); ++Made;
	}
	{
		// soft contact shadow under feet and falling things
		FBuilder B(TEXT("M_Blob"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->BlendMode = BLEND_Translucent;
		B.Mat->TwoSided = true;
		B.Instanced();
		B.UV().Instance3(TEXT("Tint"), 0, FLinearColor::Black).Instance1(TEXT("Alpha"), 3, 0.4f).Out(TEXT("OAlpha"), CMOT_Float1);
		bOk &= B.Finish(TEXT("float r = length(UV * 2.0 - 1.0);\nOAlpha = smoothstep(1.0, 0.25, r) * Alpha;\nreturn Tint;")); ++Made;
	}
	{
		// see-through preview of a machine about to be placed
		FBuilder B(TEXT("M_Ghost"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->BlendMode = BLEND_Translucent;
		B.Instanced();
		B.World().Normal().View().Time().Vector(TEXT("Colour"), FLinearColor(0.3f, 1.f, 0.5f, 1.f), 0).Out(TEXT("OAlpha"), CMOT_Float1);
		bOk &= B.Finish(TEXT("float3 P = WSDemote(WP);\nfloat rim = pow(1.0 - saturate(dot(normalize(N), normalize(V))), 1.6);\nfloat band = 0.75 + 0.25 * sin(length(P) * 0.22 - T * 5.0);\nOAlpha = saturate(0.22 + rim * 0.6) * band;\nreturn Colour.rgb * (0.5 + rim * 1.4);")); ++Made;
	}
	{
		FBuilder B(TEXT("M_Water"));
		B.Mat->SetShadingModel(MSM_Unlit);
		B.Mat->BlendMode = BLEND_Translucent;
		B.World().View().Time().Light().Global(TEXT("Water")).In(TEXT("SD"), B.Make<UMaterialExpressionSceneDepth>()).In(TEXT("PD"), B.Make<UMaterialExpressionPixelDepth>()).Out(TEXT("OAlpha"), CMOT_Float1);
		bOk &= B.Finish(FString(AmbientCode) + TEXT(R"(
float3 q = P * 0.011;
float w1 = sin(q.x * 1.7 + T * 0.9) + sin(q.y * 2.1 - T * 1.1) + sin(q.z * 1.9 + T * 0.7);
float w2 = sin(q.x * 4.3 - T * 1.6 + q.y * 2.0) + sin(q.z * 5.1 + T * 1.3 - q.x);
float near = saturate(1.7 - PD / 8000.0);                  // from far away the sea is smooth
float3 n = normalize(Up + near * 0.10 * float3(cos(q.x * 1.7 + T * 0.9), cos(q.y * 2.1 - T * 1.1), cos(q.z * 1.9 + T * 0.7)) + near * 0.05 * float3(cos(q.y * 5.0 + T), cos(q.z * 5.0 - T), cos(q.x * 5.0 + T)));
float depth = max(0.0, SD - PD);
float fres = pow(1.0 - saturate(dot(n, v)), 3.0);
float3 r = reflect(-v, n);
float3 c = lerp(Water.rgb * 1.5, Water.rgb * 0.55, saturate(depth / 260.0));
float lit = night * (0.35 + 0.65 * saturate(dot(n, SunDir.xyz) + 0.25));
float3 e = c * (AmbSky.rgb * 1.3 + SunCol.rgb * 0.6 * saturate(dot(n, SunDir.xyz) + 0.2)) * night * 1.5;
e += (AmbSky.rgb * 0.9 + Air.rgb * 0.5) * fres * night;
e += SunCol.rgb * pow(saturate(dot(r, SunDir.xyz)), 180.0) * 2.2;
float foam = smoothstep(26.0 + 9.0 * w2 * near, 6.0, depth) + smoothstep(2.35, 2.7, w1 + w2 * 0.35) * 0.25 * near;
e = lerp(e, float3(0.9, 0.97, 1.0) * lit, saturate(foam) * 0.75);
OAlpha = saturate(0.62 + saturate(depth / 300.0) * 0.3 + fres * 0.3 + foam * 0.3);
return e;
)")); ++Made;
	}
	return bOk ? Made : -1;
}
