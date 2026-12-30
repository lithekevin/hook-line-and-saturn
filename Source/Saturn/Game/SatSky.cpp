#include "Game/SatSky.h"

#include "Core/SatSwing.h"
#include "Engine/World.h"
#include "Game/SatGameMode.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "View/SatShot.h"

namespace
{
	/** How far round the planet something can be and still be seen by somebody under it */
	double Horizon(double R, double Height) { return FMath::Acos(FMath::Clamp(R / (R + FMath::Max(Height, 1.0)), 0.0, 1.0)); }
}

ASatSky::ASatSky()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30.f);
	SetMinNetUpdateFrequency(20.f);
	NetPriority = 2.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Rng.GenerateNewSeed();
	for (int32 s = 0; s < 4; ++s) { BallWas[s] = FVector::ZeroVector; TurnWas[s] = TurnStep[s] = FQuat::Identity; }
}

void ASatSky::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Bodies.Owner = this;
}

void ASatSky::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatSky, Bodies);
	DOREPLIFETIME(ASatSky, Whopper);
}

void ASatSky::BeginPlay() { Super::BeginPlay(); }

ASatSky* ASatSky::Get(const UObject* Context)
{
	const ASatGameState* G = ASatGameState::Get(Context);
	return G ? G->Sky.Get() : nullptr;
}

FSatBody* ASatSky::Find(int32 Id)
{
	if (Id == 0) return nullptr;
	for (FSatBody& B : Bodies.Items) if (B.Id == Id) return &B;
	return nullptr;
}

// ---------------------------------------------------------------- reading

void ASatSky::Refresh(FSatBody& B) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || B.WorthSerial == G->StateSerial) return;
	B.WorthSerial = G->StateSerial;
	// a mooring post takes about sixteen good hits from somebody who is ready for it
	if (B.Is(SatBody::Anchor)) { B.Heft = FSatRules::WhopperHeft(G->Run, G->Crew()) * 16.0; return; }
	B.Heft = FSatRules::Worth(G->Run, B.Species, (ESatVariant)B.Variant, B.Tier, B.Roll).Heft * (B.Is(SatBody::Giant) ? FSatRules::GiantHeft : B.Is(SatBody::Comet | SatBody::Debris) ? 0.4 : 1.0);
}

double ASatSky::HeftOf(const FSatBody& B) const { Refresh(const_cast<FSatBody&>(B)); return B.Heft; }

FString ASatSky::NameOf(const FSatBody& B) const
{
	if (B.Is(SatBody::Anchor)) { const ASatGameState* G = ASatGameState::Get(this); return FString::Printf(TEXT("%s, mooring post"), G ? FSatData::Sector(G->Run.Sector).WhopperName : TEXT("Whopper")); }
	if (B.Is(SatBody::Meteor)) return TEXT("Meteor");
	if (B.Is(SatBody::Comet)) return B.Variant ? TEXT("Golden Comet") : TEXT("Comet");
	const FString N = FSatRules::BodyName(B.Species, (ESatVariant)B.Variant, B.Tier);
	return B.Is(SatBody::Giant) ? TEXT("Giant ") + N : N;
}

FLinearColor ASatSky::ColourOf(const FSatBody& B) const
{
	if (B.Is(SatBody::Anchor)) return FLinearColor(1.f, 0.72f, 0.18f);
	if (B.Variant == (uint8)ESatVariant::Golden) return FLinearColor(1.f, 0.74f, 0.16f);
	if (B.Variant == (uint8)ESatVariant::Cosmic) { const ASatGameState* G = ASatGameState::Get(this); return FLinearColor::MakeFromHSV8((uint8)FMath::Fmod((G ? G->Now() : 0.0) * 60.0 + B.Id * 40.0, 255.0), 130, 255); }
	return FLinearColor::FromSRGBColor(FSatData::Class(FSatData::Species(B.Species).Class).Colour);
}

double ASatSky::PowerOf(int32 Slot) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = G ? G->PlayerInSlot(Slot) : nullptr;
	if (!P) return G ? G->Stats[ESatStat::Power] : 0.0;
	const bool bWind = P->TradeKind() == ESatTrade::Angler && P->AbilityOn(G->Now());
	return P->Stats()[ESatStat::Power] * (bWind ? 3.0 : 1.0);
}

int32 ASatSky::LineOf(int32 Slot) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = G ? G->PlayerInSlot(Slot) : nullptr;
	return FMath::Clamp(FMath::RoundToInt32(P ? P->Stats()[ESatStat::Line] : 5.0), 1, 45);
}

bool ASatSky::Target(const FSatBody& B, double Now) const
{
	if (B.Is(SatBody::Anchor)) return B.Hp > 0.f && Whopper.Phase == ESatWhop::Fight;
	if (B.State == ESatBodyState::Free) return Now < B.Until - 0.3;
	return B.State == ESatBodyState::Falling && B.Is(SatBody::Meteor | SatBody::Debris) && Now < B.T0 + B.Dur - 0.12;
}

double ASatSky::DamageOf(const FSatBody& B, int32 Slot, float Force, int32 Things) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return 0.0;
	double D = FSatRules::Damage(PowerOf(Slot), Force, Things, HeftOf(B));
	const bool bCrit = G->Stats.Has(ESatFlag::Crits) && Force >= SatSwing::CritForce;
	if (bCrit) D *= 3.0 * G->Stats[ESatStat::CritPower];
	if (G->Frenzy()) D = B.Is(SatBody::Giant | SatBody::Anchor) ? D * 3.0 : FMath::Max(D, 1.0);
	return B.Is(SatBody::Anchor) ? FMath::Min(D, SatSwing::PostMost(Force, bCrit, G->Frenzy(), G->Crew())) : D;
}

bool ASatSky::Sticks(const FSatBody& B) const
{
	if (B.Is(SatBody::Anchor | SatBody::Giant | SatBody::Meteor)) return false;
	if (B.Is(SatBody::Comet | SatBody::Debris)) return true;
	const ESatKind K = KindOf(B);
	return K != ESatKind::Bomb && K != ESatKind::Splinters && K != ESatKind::Shatters;
}

double ASatSky::Pace(uint32 Seed, uint16 Bits) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double Sector = G ? FSatData::Sector(G->Run.Sector).SpeedMul : 1.0, Room = G ? G->Room() : 1.0;
	return SatMath::Rand(Seed, 9, 2.1f, 3.4f) * Sector * Room * (Bits & SatBody::Comet ? 5.0 : Bits & SatBody::Giant ? 0.75 : 1.0);
}

double ASatSky::Halfway(const FSatBody& B) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double R = G ? G->Radius() : 14.0, H = R + B.Dur;
	return (Horizon(R, B.Dur) + 0.10) * H / Pace(B.Flock, B.Bits);
}

FVector ASatSky::Where(const FSatBody& B, double T) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return FVector(0, 0, 40);
	if (B.Is(SatBody::Anchor)) return AnchorAt(B.Species, T);
	switch (B.State)
	{
	case ESatBodyState::Held: return B.View / SatM;
	case ESatBodyState::Falling:
	{
		const double U = FMath::Clamp((T - B.T0) / FMath::Max((double)B.Dur, 0.03), 0.0, 1.0);
		const FVector P0 = FVector(B.P0) / SatM;
		const FVector D0 = P0.GetSafeNormal(), L = FVector(B.Land).GetSafeNormal();
		const double R0 = P0.Size(), R1 = G->Ground(L) + B.Radius * 0.30;
		const FVector D = SatMath::Walk(D0, SatMath::Tangent(L, D0), SatMath::Angle(D0, L) * U);
		const double Fall = B.Is(SatBody::Meteor | SatBody::Debris) ? FMath::Lerp(U, U * U, 0.35) : U * U;
		return D * FMath::Lerp(R0, R1, Fall);
	}
	default:
	{
		// a shoal follows a great circle that passes over Land halfway through
		const double R = G->Radius(), H = R + B.Dur;
		const FVector Via = FVector(B.Land).GetSafeNormal();
		const FVector Way = SatMath::AnyTangent(Via).RotateAngleAxis(SatMath::Rand(B.Flock, 8) * 360.0, Via);
		const double A = (T - B.T0 - Halfway(B)) * Pace(B.Flock, B.Bits) / H;
		const FVector Up = Via * FMath::Cos(A) + Way * FMath::Sin(A);
		const FVector Along = Way * FMath::Cos(A) - Via * FMath::Sin(A), Side = Up ^ Along;
		FVector O = FVector(B.Off) / SatM;
		const ESatClass C = FSatData::Species(B.Species).Class;
		const double Turn = C == ESatClass::Life ? 0.0 : C == ESatClass::Metal ? 0.22 : C == ESatClass::Ice ? 0.10 : 0.0;
		if (Turn > 0.0) { const double S = FMath::Sin(T * Turn), K = FMath::Cos(T * Turn); O = FVector(O.X * K - O.Y * S, O.X * S + O.Y * K, O.Z); }
		// everybody bobs a little; living things swim
		const double Phase = SatMath::Rand(B.Seed, 3) * UE_DOUBLE_TWO_PI, Room = G->Room();
		const double Swim = C == ESatClass::Life ? 1.0 : 0.0;
		O.Z += (0.28 + 0.55 * Swim) * Room * FMath::Sin(T * (0.9 + 0.8 * Swim) + Phase);
		O.Y += (0.15 + 1.1 * Swim) * Room * FMath::Sin(T * (0.55 + 0.35 * Swim) + Phase * 1.7);
		const FVector P = Up * H + Along * O.X + Side * O.Y + Up * O.Z;
		const double Out = SatMath::Smooth(-2.0f, 0.f, (float)(T - B.Until)) * 60.0;
		if (B.Is(SatBody::FromP0))
		{
			// blown up out of a crater, or knocked off somebody's line
			const FVector P0 = FVector(B.P0) / SatM;
			const double Age = T - (B.T0 + Halfway(B)), K = SatMath::Smooth(0.f, 1.7f, (float)Age);
			if (K < 1.0)
			{
				const FVector D0 = P0.GetSafeNormal(), D1 = P.GetSafeNormal();
				const double Rise = 1.0 - FMath::Square(1.0 - FMath::Clamp(Age / 1.7, 0.0, 1.0));
				return SatMath::Walk(D0, SatMath::Tangent(D1, D0), SatMath::Angle(D0, D1) * K) * FMath::Lerp(P0.Size(), P.Size(), Rise);
			}
		}
		return P + Up * Out;
	}
	}
}

double ASatSky::AltitudeOf(const FSatBody& B) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return 0.0;
	const FVector P = B.View / SatM;
	return P.Size() - G->Ground(P.GetSafeNormal()) - B.Radius;
}

void ASatSky::Held(int32 Slot, TArray<FSatBody*, TInlineAllocator<64>>& Out)
{
	Out.Reset();
	const double Now = ASatGameState::Get(this) ? ASatGameState::Get(this)->Now() : 0.0;
	for (FSatBody& B : Bodies.Items) if ((B.State == ESatBodyState::Held && B.Holder == Slot + 1) || (B.State == ESatBodyState::Free && B.PredAt > 0.0 && Now - B.PredAt < 0.7 && B.Holder == Slot + 1)) Out.Add(&B);
	Out.Sort([](const FSatBody& A, const FSatBody& B) { return A.State != B.State ? A.State == ESatBodyState::Held : A.Order != B.Order ? A.Order < B.Order : A.Id < B.Id; });
}

FVector ASatSky::Seat(int32 Order, double CubesBefore, double Own)
{
	if (Order <= 0) return FVector::ZeroVector;
	const double Z = 1.0 - 2.0 * FMath::Frac(Order * 0.6180339887 + 0.32), S = FMath::Sqrt(FMath::Max(0.0, 1.0 - Z * Z)), A = Order * 2.399963;
	return FVector(S * FMath::Cos(A), S * FMath::Sin(A), Z) * (0.94 * FMath::Pow(CubesBefore * 1.25, 1.0 / 3.0) + Own * 0.34);
}

const FSatMoon* ASatSky::MoonIn(int32 Slot) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	return G ? G->Run.Moons.FindByPredicate([Slot](const FSatMoon& M) { return M.Slot == Slot; }) : nullptr;
}

float ASatSky::MoonRadius(int32 Slot) const
{
	const FSatMoon* M = MoonIn(Slot);
	const ASatGameState* G = ASatGameState::Get(this);
	return M ? (float)((1.5 + 0.055 * FMath::Min<int32>(M->Things, 30)) * (G ? G->Room() : 1.0)) * FSatData::Species(M->Species).Size : 1.f;
}

FVector ASatSky::MoonAt(int32 Slot, double T) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return FVector(0, 0, 60);
	FSatOrbit O = FSatOrbit::Moon(Slot, (uint32)G->WorldSeed);
	O.Altitude = O.Altitude * G->Room() + MoonRadius(Slot);
	if (Whopper.Phase != ESatWhop::None)
	{
		// something enormous is coming: everybody makes room for it
		const float Gone = SatMath::Smooth(0.f, 6.f, (float)(T - Whopper.T0));
		O.Altitude = FMath::Lerp(O.Altitude, O.Altitude * 0.5 + WhopperRadius() * 2.6 + 50.0, Whopper.Phase == ESatWhop::Coming ? Gone : Whopper.Phase == ESatWhop::Leaving ? 1.f - Gone : 1.f);
	}
	const FSatMoon* M = MoonIn(Slot);
	// a new one rises right over home
	const FVector P = O.At((T - (M ? M->Since + 5.0 : 0.0)) * O.Turn, G->Radius());
	if (M)
	{
		const float K = SatMath::Smooth(0.f, 5.f, (float)(T - M->Since));
		if (K < 1.f && !FVector(M->From).IsNearlyZero())
		{
			const FVector P0 = FVector(M->From) / SatM;
			const FVector D0 = P0.GetSafeNormal(), D1 = P.GetSafeNormal();
			return SatMath::Walk(D0, SatMath::Tangent(D1, D0), SatMath::Angle(D0, D1) * K) * FMath::Lerp(P0.Size(), P.Size(), (double)K);
		}
	}
	return P;
}

float ASatSky::WhopperRadius() const { const ASatGameState* G = ASatGameState::Get(this); return G ? FSatData::Sector(G->Run.Sector).WhopperRadius : 15.f; }

FVector ASatSky::WhopperAt(double T) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || Whopper.Phase == ESatWhop::None) return FVector(0, 0, 9000);
	const double R = G->Radius(), W = WhopperRadius();
	const double Far = R + W * 1.45 + 34.0, Close = R + W + 11.0;
	double D = FMath::Lerp(Far, Close, (double)Whopper.Near);
	const double In = T - Whopper.T0;
	if (Whopper.Phase == ESatWhop::Coming) D += (1.0 - SatMath::Smooth(0.f, 8.f, (float)In)) * (W * 7.0 + 260.0);
	if (Whopper.Phase == ESatWhop::Leaving) D += FMath::Square(In * 0.35) * (W * 3.0 + 120.0);
	if (Whopper.Phase == ESatWhop::Falling && In > SatNova::FallCut)
	{
		// the camera has cut to space: from further out, so that it really falls
		const double U = FMath::Clamp((In - SatNova::FallCut) / (SatNova::Fall - SatNova::FallCut), 0.0, 1.0);
		D = FMath::Lerp(R + W * 2.7 + 46.0, R + W * 0.5, FMath::Pow(U, 2.4));
	}
	const FVector Up = FVector(Whopper.Dir).GetSafeNormal();
	const FVector A = SatMath::AnyTangent(Up), B = Up ^ A;
	const double Sway = Whopper.Phase == ESatWhop::Falling ? 0.0 : 1.0;
	return Up * D + (A * FMath::Sin(T * 0.37) + B * FMath::Cos(T * 0.29)) * (2.0 + W * 0.05) * Sway + Up * FMath::Sin(T * 0.6) * 1.5 * Sway;
}

FVector ASatSky::AnchorAt(int32 Index, double T) const
{
	const FVector C = WhopperAt(T);
	const FVector Down = -FVector(Whopper.Dir).GetSafeNormal();
	const FVector A = SatMath::AnyTangent(Down), B = Down ^ A;
	const int32 N = FMath::Max<int32>(1, Whopper.Anchors);
	const double An = Index * UE_DOUBLE_TWO_PI / N + Whopper.Turn + (T - Whopper.TurnT) * Whopper.Spin;
	const double Tilt = Index % 2 ? 0.62 : 0.86;
	const FVector D = (Down * FMath::Cos(Tilt) + (A * FMath::Cos(An) + B * FMath::Sin(An)) * FMath::Sin(Tilt)).GetSafeNormal();
	return C + D * WhopperRadius() * 0.97;
}

// ---------------------------------------------------------------- server: what drifts past

FSatBody& ASatSky::Add(int32 Species, ESatVariant Variant, int32 Tier, uint16 Bits)
{
	const ASatGameState* G = ASatGameState::Get(this);
	FSatBody& B = Bodies.Items.AddDefaulted_GetRef();
	B.Id = NextId++;
	B.Seed = B.Flock = (uint32)Rng.RandRange(1, 0x7ffffff0);
	B.Species = (uint8)Species;
	B.Variant = (uint8)Variant;
	B.Tier = (uint8)FMath::Clamp(Tier, 0, 40);
	B.Bits = Bits;
	B.Roll = FMath::Pow(3.f, Rng.FRandRange(-0.38f, 0.40f));
	B.T0 = G ? G->Now() : 0.0;
	if (G && !(Bits & SatBody::Anchor)) B.Radius = FSatRules::Girth(G->Run, Species, B.Tier, B.Roll, (Bits & SatBody::Giant) != 0);
	return B;
}

const ASatPawn* ASatSky::SomePawn()
{
	const ASatGameState* G = ASatGameState::Get(this);
	TArray<const ASatPawn*, TInlineAllocator<4>> All;
	for (int32 s = 0; s < SatMaxPlayers; ++s) if (const ASatPawn* P = G->PawnInSlot(s)) All.Add(P);
	return All.Num() ? All[Rng.RandRange(0, All.Num() - 1)] : nullptr;
}

ASatSky::FCourse ASatSky::PickCourse(const ASatPawn* Who, float Front, double Head)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double R = G->Radius(), Room = G->Room();
	const float Az = Rng.FRand() < Front ? Rng.FRandRange(-52.f, 52.f) : Rng.FRandRange(0.f, 360.f);
	const double El = FMath::DegreesToRadians(FMath::Lerp(15.0, 56.0, FMath::Pow(Rng.FRand(), 0.95f)));
	const double Far = (18.0 + 15.0 * Rng.FRand()) * Room;
	const bool bRides = Who && Who->On;
	FCourse C;
	FVector P, Flat;
	auto Aim = [&](double Later)
	{
		P = Who ? Who->Place() : ASatPawn::Berth(0, R);
		FVector F = Who ? Who->Fwd : FVector(0, 0, 1);
		double Tall = R;
		if (bRides)
		{
			// whoever rides a moon is further up, and somewhere else by the time it gets there
			const FVector M = MoonAt(Who->On - 1, G->Now() + Later), Up = M.GetSafeNormal();
			F = FQuat::FindBetweenNormals(P, Up) * F;
			P = Up;
			Tall = M.Size() + MoonRadius(Who->On - 1);
		}
		Flat = SatMath::Tangent(F, P).RotateAngleAxis(Az, P);
		const FVector At = P * (Tall + 2.5) + (Flat * FMath::Cos(El) + P * FMath::Sin(El)) * Far;
		C.Via = At.GetSafeNormal();
		C.Height = FMath::Max(At.Size() - R, 9.0 * Room);
	};
	Aim(0.0);
	// it should cross the view, not come straight at it
	const FVector Across = SatMath::Tangent(P ^ Flat, C.Via);
	double Best = -1.0;
	for (int32 i = 0; i < 9; ++i)
	{
		const uint32 S = (uint32)Rng.RandRange(1, 0x7ffffff0);
		const FVector Way = SatMath::AnyTangent(C.Via).RotateAngleAxis(SatMath::Rand(S, 8) * 360.0, C.Via);
		const double Fit = FMath::Abs(Way | Across) + 0.25 * Rng.FRand();
		if (Fit > Best) { Best = Fit; C.Seed = S; }
	}
	if (bRides && Head < 1.0)
	{
		FSatBody B;
		B.Flock = C.Seed;
		B.Dur = (float)C.Height;
		Aim(Halfway(B) * (1.0 - Head));
	}
	return C;
}

void ASatSky::SpawnShoal(const FSatShoal& S, const FCourse& C, double T0, ESatVariant Variant, const FVector* From)
{
	const ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	const ESatClass Class = FSatData::Species(S.Species).Class;
	const double Sp = 2.55 * FSatRules::Girth(G->Run, S.Species, S.Tier, 1.f, false);
	const uint16 Bits = (S.bGiant ? SatBody::Giant : 0) | (S.bComet ? SatBody::Comet : 0) | (From ? SatBody::FromP0 : 0);
	const bool bShoalGold = Variant == ESatVariant::Normal && G->Stats.Has(ESatFlag::GoldenShoals) && S.Count > 1 && Rng.FRand() < 0.05f;
	int32 Bombs = 0, Told = 0;
	for (int32 i = 0; i < S.Count; ++i)
	{
		ESatVariant V = Variant != ESatVariant::Normal ? Variant : bShoalGold ? ESatVariant::Golden : FSatRules::PickVariant(G->Run, G->Stats, Rng);
		uint16 Mine = Bits;
		if (Bombs < 3 + S.Count / 8 && Rng.FRand() < S.Bombs) { Mine |= SatBody::Bomb; V = ESatVariant::Normal; ++Bombs; }
		FSatBody& B = Add(S.Species, V, S.Tier, Mine);
		B.Flock = C.Seed;
		B.Land = C.Via;
		B.Dur = (float)C.Height;
		B.T0 = T0;
		const double Mid = i - (S.Count - 1) * 0.5;
		auto Jit = [this](double A) { return (double)Rng.FRandRange(-1.f, 1.f) * A; };
		FVector O = FVector::ZeroVector;
		switch (Class)
		{
		case ESatClass::Rock: O = FVector(Mid * Sp * 0.78 + Jit(Sp * 0.3), Jit(Sp * 1.15), Jit(Sp * 0.95)); break;
		case ESatClass::Ice: O = SatMath::RandDir(B.Seed, 5) * (Sp * 1.15 * FMath::Pow((i + 0.6) / 1.4, 0.42)); break;
		case ESatClass::Metal:
		{
			const double A = i * UE_DOUBLE_TWO_PI / S.Count, Rr = FMath::Max(Sp * 1.1, Sp * S.Count / UE_DOUBLE_TWO_PI * 0.95);
			O = FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, Jit(Sp * 0.6));
			break;
		}
		case ESatClass::Crystal: O = FVector(Mid * Sp * 1.05, Jit(Sp * 0.2), FMath::Sin(i * 1.15) * Sp * 0.75); break;
		case ESatClass::Life: { const int32 K = (i + 1) / 2; O = FVector(-K * Sp * 0.72 + S.Count * Sp * 0.18, (i % 2 ? 1.0 : -1.0) * K * Sp * 0.78, Jit(Sp * 0.45)); break; }
		default: O = FVector(Mid * Sp * 1.6, Jit(Sp * 0.4), 0.0); break;
		}
		if (S.Count == 1) O = FVector::ZeroVector;
		B.Off = O * SatM;
		B.Until = T0 + 2.0 * Halfway(B) + 1.0;
		if (From) B.P0 = *From * SatM;
		Bodies.MarkItemDirty(B);
		if (V != ESatVariant::Normal && Told++ == 0 && Mode) Mode->OnGolden(B.Id, V);
	}
}

double ASatSky::Crowd() const { const ASatGameState* G = ASatGameState::Get(this); return 1.0 + 0.75 * FMath::Max(0, (G ? G->Crew() : 1) - 1); }

void ASatSky::SpawnNext(double Head, float Front)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const FSatShoal S = FSatRules::PickShoal(G->Run, G->Meta, G->Stats, Rng, OnlyClass);
	const ASatPawn* Who = SomePawn();
	// what is meant for a moon would otherwise be strung out all along the way ahead of it
	if (Who && Who->On) Head = FMath::Max(Head, (double)Rng.FRandRange(0.5f, 0.95f));
	const FCourse C = PickCourse(Who, Front, Head);
	// Head 0: it comes up over the horizon. 1: it is already overhead.
	FSatBody Probe;
	Probe.Flock = C.Seed; Probe.Dur = (float)C.Height; Probe.Bits = (S.bGiant ? SatBody::Giant : 0) | (S.bComet ? SatBody::Comet : 0);
	SpawnShoal(S, C, G->Now() - Halfway(Probe) * Head, ESatVariant::Normal);
}

void ASatSky::Fill()
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	const int32 Want = FMath::RoundToInt32(G->Stats[ESatStat::Sky] * FMath::Sqrt(FSatRules::ShoalSize(G->Stats)) * Crowd());
	const bool bFresh = Bodies.Items.Num() == 0;
	if (bFresh)
	{
		// whoever lands here has something to grab in the first look around: a belt of rocks right ahead, scrap to the side
		const double R = G->Radius(), Room = G->Room();
		const ASatPawn* Who = G->PawnInSlot(0);
		const FVector D = Who ? Who->Place() : ASatPawn::Berth(0, R), F = SatMath::Tangent(Who ? Who->Fwd : FVector(0, 0, 1), D);
		const double Az[3] = { -4.0, 38.0, -44.0 }, El[3] = { 24.0, 30.0, 36.0 }, Far[3] = { 22.0, 25.0, 26.0 };
		static const ESatClass First[3] = { ESatClass::Rock, ESatClass::Metal, ESatClass::Rock };
		for (int32 i = 0; i < 3; ++i)
		{
			FSatShoal S;
			S.Tier = FMath::Max(0, G->Run.Tier());
			S.Species = FSatRules::PickSpecies(G->Run, G->Meta, G->Stats, S.Tier, Rng, OnlyClass >= 0 ? OnlyClass : (int32)First[i]);
			if (FSatData::Species(S.Species).Kind == ESatKind::Bomb) S.Species = FSatData::FindSpecies(TEXT("satellite"));
			S.Count = i == 0 ? 11 : 8;
			const FVector Flat = F.RotateAngleAxis(Az[i], D);
			const double E = FMath::DegreesToRadians(El[i]);
			const FVector At = D * (R + 2.5) + (Flat * FMath::Cos(E) + D * FMath::Sin(E)) * (Far[i] * Room);
			FCourse C;
			C.Via = At.GetSafeNormal();
			C.Height = FMath::Max(At.Size() - R, 8.0);
			double Best = -1.0;
			for (int32 k = 0; k < 24; ++k)
			{
				const uint32 Sd = (uint32)Rng.RandRange(1, 0x7ffffff0);
				const FVector Way = SatMath::AnyTangent(C.Via).RotateAngleAxis(SatMath::Rand(Sd, 8) * 360.0, C.Via);
				const double Fit = FMath::Abs(Way | SatMath::Tangent(D ^ Flat, C.Via)) - 0.12 * SatMath::Rand(Sd, 9);
				if (Fit > Best) { Best = Fit; C.Seed = Sd; }
			}
			FSatBody Probe;
			Probe.Flock = C.Seed; Probe.Dur = (float)C.Height;
			SpawnShoal(S, C, G->Now() + 3.5 + i * 1.5 - Halfway(Probe), ESatVariant::Normal);
		}
	}
	for (int32 i = 0; i < 40 && Bodies.Items.Num() < Want; ++i) SpawnNext(Rng.FRandRange(0.25f, 1.1f), bFresh ? 0.35f : 0.5f);
}

void ASatSky::Clear(bool bKeepWhopper)
{
	const ASatGameState* G = ASatGameState::Get(this);
	for (FSatLoad& L : Loads) L = FSatLoad();
	if (G) for (int32 s = 0; s < SatMaxPlayers; ++s) if (ASatPawn* P = G->PawnInSlot(s)) P->ForgetHaul();
	for (FSatBody& B : Bodies.Items) if (B.Mesh) { GiveMesh(B.Mesh); B.Mesh = nullptr; }
	Bodies.Items.Reset();
	Bodies.MarkArrayDirty();
	Slams.Reset();
	Fuses.Reset();
	EventLeft = 0;
	if (!bKeepWhopper) Whopper = FSatWhopper();
	AutoReady.Reset();
}

void ASatSky::Wish(const FVector& Near)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	FSatShoal S;
	S.Tier = FMath::Max(0, G->Run.Tier());
	do S.Species = FSatRules::PickSpecies(G->Run, G->Meta, G->Stats, S.Tier, Rng); while (FSatData::Species(S.Species).Kind == ESatKind::Bomb);
	S.Count = FMath::Clamp(FMath::RoundToInt32(G->Stats[ESatStat::Line] * 0.9), 4, 12);
	const ASatPawn* Who = nullptr;
	for (int32 s = 0; s < SatMaxPlayers; ++s) if (const ASatPawn* P = G->PawnInSlot(s)) if (!Who || (P->Place() | Near) > (Who->Place() | Near)) Who = P;
	const FCourse C = PickCourse(Who, 1.f, 0.62);
	FSatBody Probe;
	Probe.Flock = C.Seed; Probe.Dur = (float)C.Height;
	SpawnShoal(S, C, G->Now() - Halfway(Probe) * 0.62, Rng.FRand() < 0.05f ? ESatVariant::Cosmic : ESatVariant::Golden);
}

void ASatSky::StartEvent(ESatEvent E)
{
	EventKind = E;
	EventWait = 0.f;
	EventLeft = E == ESatEvent::Migration ? 7 : E == ESatEvent::Junk ? 5 : E == ESatEvent::Golden ? 2 : E == ESatEvent::Comet ? 9 : 0;
}

void ASatSky::Mark(int32 Id)
{
	const FSatBody* X = Find(Id);
	if (!X || X->State != ESatBodyState::Free || X->Is(SatBody::Anchor)) return;
	const uint32 Flock = X->Flock;
	for (FSatBody& B : Bodies.Items) if (B.Flock == Flock && B.State == ESatBodyState::Free && !B.Is(SatBody::Marked)) { B.Bits |= SatBody::Marked; Bodies.MarkItemDirty(B); }
}

void ASatSky::DropMeteor(const FVector& Near, float Spread, bool bDebris)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	const int32 Tier = FMath::Max(0, G->Run.Tier() - (Rng.FRand() < 0.5f ? 1 : 0));
	FSatBody& B = Add(FMath::Clamp(Tier / 5, 0, 4), !bDebris && Rng.FRand() < 0.04f ? ESatVariant::Golden : ESatVariant::Normal, Tier, bDebris ? SatBody::Debris : SatBody::Meteor);
	const FVector T = SatMath::AnyTangent(Near).RotateAngleAxis(Rng.FRandRange(0.f, 360.f), Near);
	const FVector L = SatMath::Walk(Near, T, FMath::Sqrt(Rng.FRand()) * Spread / G->Radius());
	const FVector T2 = SatMath::AnyTangent(L).RotateAngleAxis(Rng.FRandRange(0.f, 360.f), L);
	B.State = ESatBodyState::Falling;
	B.Land = L;
	B.Roll = 1.f;
	B.P0 = SatMath::Walk(L, T2, 34.0 / G->Radius()) * (G->Radius() + 52.0) * SatM;
	B.Dur = bDebris ? 2.5f : 3.0f;
	Bodies.MarkItemDirty(B);
}

// ---------------------------------------------------------------- server: hits

void ASatSky::AddTo(FSatHaul& H, const FSatRun& Run, const FSatBody& B, double Times)
{
	if (B.Is(SatBody::Giant)) Times *= FSatRules::GiantWorth;
	if (B.Is(SatBody::Comet)) Times *= FSatRules::CometWorth;
	if (B.Is(SatBody::Debris)) Times *= 0.5;
	if (B.Is(SatBody::Marked)) Times *= 1.4;
	if (FSatData::Species(B.Species).Kind == ESatKind::Odd) Times *= FSatRules::OddWorth;
	H.Add(FSatRules::Worth(Run, B.Species, (ESatVariant)B.Variant, B.Tier, B.Roll), Times);
}

double ASatSky::FeverPart(int32 Slot) const
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = G ? G->PlayerInSlot(Slot) : nullptr;
	const FSatStats& S = P ? P->Stats() : G->Stats;
	return S[ESatStat::Fever] / (SatSwing::LinesPerFrenzy(G->Run.Decade()) * FMath::Max(1, LineOf(Slot)) * FMath::Pow((double)FMath::Max(1, G->Crew()), 0.7));
}

void ASatSky::Hit(ASatPawn* By, const FSatHit& H)
{
	ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	const ASatPlayerState* P = By ? By->Player() : nullptr;
	FSatBody* B = Find(H.Id);
	if (!G || !Mode || !P || !B || P->Slot < 0 || P->Slot >= SatMaxPlayers) return;
	const double Now = G->Now();
	// a little late is fine: the owner of the line saw it there
	if (!Target(*B, Now - 0.15)) return;
	const FVector At = Where(*B, Now);
	if (!B->Is(SatBody::Anchor) && FVector::Dist(At, By->Feet()) - B->Radius > By->LineReach() * 1.5 + 25.0) return;
	const int32 Slot = P->Slot;
	FSatLoad& L = Loads[Slot];

	if (B->State == ESatBodyState::Falling && B->Is(SatBody::Meteor))
	{
		// a meteor bursts and rains down
		++MeteorsCaught;
		const FSatBody Copy = *B;
		if (B->Mesh) { GiveMesh(B->Mesh); B->Mesh = nullptr; }
		Bodies.Items.RemoveAt((int32)(B - Bodies.Items.GetData()));
		Bodies.MarkArrayDirty();
		MulticastPuff(At * SatM, 1, Copy.Radius);
		Mode->OnMeteor(Copy, true, At.GetSafeNormal());
		return;
	}
	const float Force = FMath::Clamp(H.Force / 100.f, 0.1f, 2.f);
	const double D = DamageOf(*B, Slot, Force, L.Things);
	const bool bCrit = G->Stats.Has(ESatFlag::Crits) && Force >= SatSwing::CritForce;
	++L.Hits;
	const double Food = FSatData::Species(B->Species).Class == ESatClass::Life && !B->Is(SatBody::Anchor) ? 4.0 : 1.0;
	G->AddFever(Food * FMath::Min(1.0, 0.35 + D) * FeverPart(Slot));
	Mode->OnHit(Slot, bCrit);
	B->Hp -= (float)D;
	const int32 Id = B->Id;
	if (B->Hp > 0.001f || B->Is(SatBody::Anchor)) { B->Hp = FMath::Max(B->Hp, 0.f); Bodies.MarkItemDirty(*B); }
	else Loose(By, *B, H);
	// Static: the eighth hit jumps on
	if (G->Stats.Has(ESatFlag::Lightning) && L.Hits % 8 == 0 && H.How != FSatHit::Magnet) { Bolt(At, Slot, 6); }
	(void)Id;
}

void ASatSky::Loose(ASatPawn* By, FSatBody& B, const FSatHit& H)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const int32 Slot = By->Player()->Slot;
	const double Now = G->Now();
	FSatLoad& L = Loads[Slot];
	B.Hp = 0.f;
	switch (KindOf(B))
	{
	case ESatKind::Bomb: if (!B.Is(SatBody::Giant | SatBody::Comet | SatBody::Debris)) { Bodies.MarkItemDirty(B); Fuses.Add({ B.Id, Slot, Now }); return; } break;
	case ESatKind::Splinters:
	case ESatKind::Shatters: if (!B.Is(SatBody::Giant | SatBody::Comet | SatBody::Debris)) { Bodies.MarkItemDirty(B); Fuses.Add({ B.Id, Slot, Now }); return; } break;
	default: break;
	}
	if (!Sticks(B) || !By->HasLine() || L.Things >= SatSwing::Most) { Knock(B, Slot); return; }
	B.P0 = Where(B, Now) * SatM;
	B.State = ESatBodyState::Held;
	B.Holder = (uint8)(Slot + 1);
	B.Order = (uint8)FMath::Min(L.Things, 250);
	B.T0 = Now;
	Bodies.MarkItemDirty(B);
	if (L.Things == 0) L.Since = Now;
	++L.Things;
	++L.Kinds[(int32)FSatData::Species(B.Species).Class];
	L.Last = B.Id;
}

void ASatSky::Knock(FSatBody& B, int32 Slot, const FVector* Near, float Delay)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	const FVector At = Where(B, Now), D = At.GetSafeNormal();
	const double R = G->Radius(), Alt = FMath::Max(0.0, At.Size() - G->Ground(D));
	const FVector T = SatMath::AnyTangent(D).RotateAngleAxis(Rng.FRandRange(0.f, 360.f), D);
	FVector Land = SatMath::Walk(D, T, Rng.FRandRange(0.5f, 4.5f) * G->Room() / R);
	if (Near) Land = SatMath::Walk(SatMath::Turn(Land, *Near, 16.0 / R), T, 2.0 / R);
	B.P0 = At * SatM;
	B.State = ESatBodyState::Falling;
	B.Bits |= SatBody::Knocked;
	B.Holder = (uint8)(Slot + 1);
	B.Land = Land;
	B.Hp = 0.f;
	B.T0 = Now + Delay;
	B.Dur = (float)FMath::Clamp(0.75 + Alt / (30.0 * G->Room()), 0.85, 1.9) * (B.Is(SatBody::Giant) ? 1.35f : 1.f);
	Bodies.MarkItemDirty(B);
}

int32 ASatSky::Blast(const FVector& At, double Radius, int32 Slot, double Force, int32 Except)
{
	++Blasts;
	const ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	int32 N = 0;
	for (FSatBody& B : Bodies.Items)
	{
		if (B.Id == Except || B.State != ESatBodyState::Free || B.Hp <= 0.f || !Target(B, Now)) continue;
		const double Far = FVector::Dist(Where(B, Now), At) - B.Radius;
		if (Far > Radius) continue;
		const double Near = 1.0 - 0.45 * FMath::Clamp(Far / Radius, 0.0, 1.0);
		B.Hp -= (float)DamageOf(B, Slot, 1.f, 1) * (float)(Force * Near);
		if (B.Hp > 0.001f || B.Is(SatBody::Anchor)) { B.Hp = FMath::Max(B.Hp, 0.f); Bodies.MarkItemDirty(B); continue; }
		B.Hp = 0.f;
		++N;
		const ESatKind K = KindOf(B);
		const bool bGoesOff = !B.Is(SatBody::Giant | SatBody::Comet | SatBody::Debris) && (K == ESatKind::Bomb || K == ESatKind::Splinters || K == ESatKind::Shatters);
		if (bGoesOff) { Bodies.MarkItemDirty(B); Fuses.Add({ B.Id, Slot, Now + (K == ESatKind::Bomb ? 0.16 : 0.07) + Rng.FRandRange(0.f, 0.05f) }); }
		else Knock(B, Slot, nullptr, (float)(Far / FMath::Max(Radius, 1.0)) * 0.12f);
	}
	return N;
}

void ASatSky::Explode(int32 Id, int32 Slot)
{
	ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	FSatBody* X = Find(Id);
	if (!X || !Mode || X->State != ESatBodyState::Free) return;
	const FSatBody B = *X;
	const FVector At = Where(B, G->Now());
	const ESatKind K = KindOf(B);
	if (X->Mesh) { GiveMesh(X->Mesh); X->Mesh = nullptr; }
	Bodies.Items.RemoveAt((int32)(X - Bodies.Items.GetData()));
	Bodies.MarkArrayDirty();
	// what it was worth goes with the haul, or comes down as chunks
	const ASatPawn* By = Slot >= 0 && Slot < SatMaxPlayers ? G->PawnInSlot(Slot) : nullptr;
	if (By && By->HasLine())
	{
		FSatLoad& L = Loads[Slot];
		AddTo(L.Bank, G->Run, B);
		L.Bank.Extra += K == ESatKind::Shatters ? SatSwing::PerCrystal : K == ESatKind::Splinters ? 0.05 : 0.10;
		++L.Bank.Things;
		++L.Kinds[(int32)FSatData::Species(B.Species).Class];
		L.Species = B.Species; L.Variant = B.Variant; L.Tier = B.Tier;
		Mode->Book(B);
	}
	else Mode->OnKnocked(B, At.GetSafeNormal());
	const double Room = G->Room();
	if (K == ESatKind::Bomb)
	{
		const double R = 10.5 * Room * G->Stats[ESatStat::Blast];
		MulticastPuff(At * SatM, 4, (float)R);
		Mode->OnBomb(Slot);
		G->AddFever(1.5 * FeverPart(FMath::Max(Slot, 0)));
		Blast(At, R, Slot, 4.0, B.Id);
	}
	else if (K == ESatKind::Splinters)
	{
		MulticastPuff(At * SatM, 5, B.Radius);
		Blast(At, 5.6 * Room, Slot, 0.8, B.Id);
	}
	else MulticastPuff(At * SatM, 6, B.Radius);
}

void ASatSky::Bolt(const FVector& From, int32 Slot, int32 Jumps)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	TArray<FVector_NetQuantize> Path;
	Path.Add(From * SatM);
	TArray<int32, TInlineAllocator<8>> Done;
	FVector At = From;
	for (int32 j = 0; j < Jumps; ++j)
	{
		int32 Best = 0;
		double BestD = 17.0 * G->Room();
		for (const FSatBody& B : Bodies.Items)
		{
			if (B.State != ESatBodyState::Free || B.Hp <= 0.f || Done.Contains(B.Id) || !Target(B, Now)) continue;
			const double D = FVector::Dist(Where(B, Now), At) - B.Radius;
			if (D < BestD) { BestD = D; Best = B.Id; }
		}
		if (!Best) break;
		Done.Add(Best);
		At = Where(*Find(Best), Now);
		Path.Add(At * SatM);
	}
	if (Done.Num() == 0) return;
	MulticastBolt(Path, 0);
	for (int32 i = 0; i < Done.Num(); ++i) Blast(FVector(Path[i + 1]) / SatM, 0.4, Slot, 2.2);
}

// ---------------------------------------------------------------- server: slams

void ASatSky::Drop(ASatPawn* By, const FVector& InDir, float Whip, ESatDrop Why)
{
	ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = By ? By->Player() : nullptr;
	if (!G || !P || P->Slot < 0 || P->Slot >= SatMaxPlayers) return;
	const int32 Slot = P->Slot;
	const FSatLoad L = Loads[Slot];
	Loads[Slot] = FSatLoad();
	By->BankThings = 0;
	By->BankExtra = 0.f;
	TArray<FSatBody*, TInlineAllocator<64>> Mine;
	for (FSatBody& B : Bodies.Items) if (B.State == ESatBodyState::Held && B.Holder == Slot + 1) Mine.Add(&B);
	if (Mine.Num() == 0 && L.Bank.Things == 0) return;
	const double Now = G->Now(), R = G->Radius();
	const bool bTorn = Why == ESatDrop::Torn || Why == ESatDrop::Lost;

	FSatSlam S;
	S.Slot = Slot;
	S.Haul = L.Bank;
	S.Haul.Things = Mine.Num();
	S.Haul.Line = LineOf(Slot);
	S.Haul.Grade = bTorn ? ESatGrade::Torn : SatSwing::Grade(Mine.Num(), S.Haul.Line);
	S.Haul.PerThing = bTorn ? 0.0 : P->Stats()[ESatStat::PerThing];
	if (bTorn) S.Haul.Extra = 0.0;
	S.Haul.Whip = bTorn ? 0.f : By->On ? 1.f : FMath::Clamp(Whip, 0.f, 1.f);     // from a moon it falls far enough
	S.Haul.bFrenzy = G->Frenzy();
	double Cubes = 0.0, Top = -1.0;
	S.Card.Species = L.Species; S.Card.Variant = L.Variant; S.Card.Tier = L.Tier;
	for (const FSatBody* B : Mine)
	{
		const bool bTopper = G->Stats.Has(ESatFlag::Topper) && !bTorn && B->Id == L.Last && Mine.Num() > 1;
		AddTo(S.Haul, G->Run, *B, bTopper ? 5.0 : 1.0);
		Cubes += FMath::Cube((double)B->Radius);
		const double V = FSatRules::Worth(G->Run, B->Species, (ESatVariant)B->Variant, B->Tier, B->Roll).Loot.Sum() * (B->Is(SatBody::Comet) ? 5.0 : 1.0);
		if (V > Top) { Top = V; S.Card.Species = B->Species; S.Card.Variant = B->Variant; S.Card.Tier = B->Tier; }
		S.Ids.Add(B->Id);
	}
	S.Radius = (float)FMath::Max(1.2 * G->Room(), SatSwing::Radius(Cubes));

	// where it comes down: under the haul, but never out of sight and never on the one who swings it
	FVector Dir = InDir.GetSafeNormal();
	if (Why != ESatDrop::Whip)
	{
		const FVector Here = By->Place();
		const FVector Ball = By->Ball.IsNearlyZero() ? Here : By->Ball.GetSafeNormal();
		const FVector Way = SatMath::Tangent((Ball - Here).SizeSquared() > 1e-5 ? Ball - Here : By->Fwd, Here);
		const double Far = FMath::Clamp(SatMath::Angle(Ball, Here) * R, 5.5 + S.Radius * 1.25, 15.0 * G->Room() + S.Radius);
		Dir = SatMath::Walk(Here, Way, Far / R);
	}
	// a Crusher Bowl close by catches it
	for (const FSatPlaced& M : G->Run.Placed)
		if (M.Machine() == ESatMachine::Crusher && !M.HeldBy && !bTorn && SatMath::Angle(Dir, FVector(M.Dir).GetSafeNormal()) * R < 6.5 + S.Radius * 0.4) { S.Haul.bCrusher = true; Dir = FVector(M.Dir).GetSafeNormal(); break; }
	S.Dir = Dir;

	const FVector Mid = By->Ball;
	const double Alt = FMath::Max(0.0, Mid.Size() - G->Ground(Mid.GetSafeNormal()));
	const float Dur = Why == ESatDrop::Whip ? 0.04f : bTorn ? 1.15f : By->On ? (float)FMath::Min(0.5 + Alt / (100.0 * G->Room()), 1.0) : (float)FMath::Clamp(0.36 + Alt / (72.0 * G->Room()), 0.42, 0.72) * (1.f - 0.45f * S.Haul.Whip);
	S.At = Now + Dur;
	for (FSatBody* B : Mine)
	{
		const FVector At = B->View / SatM;
		FVector Side = At - Mid;
		Side -= Dir * (Side | Dir);
		const double Spread = FMath::Min(Side.Size(), (double)S.Radius) * (bTorn ? 2.6 : 1.15);
		B->P0 = B->View;
		B->State = ESatBodyState::Falling;
		B->T0 = Now;
		B->Dur = Dur;
		B->Land = Spread > 0.05 ? SatMath::Walk(Dir, SatMath::Tangent(Side, Dir), Spread / R) : Dir;
		Bodies.MarkItemDirty(*B);
	}
	S.Card.Slot = (uint8)Slot;
	S.Card.Things = (uint8)Mine.Num();
	S.Card.Line = (uint8)S.Haul.Line;
	S.Card.Grade = (uint8)S.Haul.Grade;
	S.Card.Whip = S.Haul.Whip;
	S.Card.Radius = S.Radius;
	for (int32 i = 0; i < 6; ++i) S.Card.Kinds[i] = L.Kinds[i];
	if (S.Haul.bCrusher) S.Card.Flags |= FSatCatch::Bowl;
	if (S.Haul.bFrenzy) S.Card.Flags |= FSatCatch::Frenzy;
	Slams.Add(MoveTemp(S));
	if (bTorn && Why == ESatDrop::Torn) if (ASatGameMode* M = GetWorld()->GetAuthGameMode<ASatGameMode>()) M->OnSnap(By);
}

void ASatSky::TickSlams()
{
	ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	const double Now = G->Now();
	for (int32 i = Slams.Num() - 1; i >= 0; --i)
	{
		if (Now < Slams[i].At) continue;
		FSatSlam S = MoveTemp(Slams[i]);
		Slams.RemoveAt(i);
		// friends who slam within two seconds of each other share a bonus
		for (int32 o = 0; o < SatMaxPlayers; ++o) if (o != S.Slot && Now - LastSlam[o] < 2.0) S.Haul.bTogether = true;
		LastSlam[S.Slot] = Now;
		TArray<FSatBody, TInlineAllocator<64>> Got;
		for (int32 k = Bodies.Items.Num() - 1; k >= 0; --k)
		{
			if (!S.Ids.Contains(Bodies.Items[k].Id)) continue;
			if (Bodies.Items[k].Mesh) { GiveMesh(Bodies.Items[k].Mesh); Bodies.Items[k].Mesh = nullptr; }
			Got.Add(Bodies.Items[k]);
			Bodies.Items.RemoveAt(k);
		}
		if (Got.Num()) Bodies.MarkArrayDirty();
		if (Mode) Mode->OnSlam(S, Got);

		const bool bFull = S.Haul.Grade >= ESatGrade::Full;
		const double R = G->Radius(), Room = G->Room();
		if (bFull && G->Stats.Has(ESatFlag::Quake) && Whopper.Phase == ESatWhop::None)
		{
			MulticastPuff(S.Dir * G->Ground(S.Dir) * SatM, 8, (float)(16.0 * Room + S.Radius * 2.0));
			// a column above the crater, all the way up
			for (double H = 8.0; H < 46.0; H += 9.0) Blast(S.Dir * (R + H * Room), 8.5 * Room + S.Radius, S.Slot, 1.6);
		}
		if (bFull && G->Stats.Has(ESatFlag::Geyser) && Whopper.Phase == ESatWhop::None && Bodies.Items.Num() < 230)
		{
			FSatShoal N = FSatRules::PickShoal(G->Run, G->Meta, G->Stats, Rng, OnlyClass >= 0 ? OnlyClass : Rng.RandRange(0, 2));
			N.Count = FMath::Clamp(S.Haul.Line, 5, 14);
			const ASatPawn* P = G->PawnInSlot(S.Slot);
			FCourse C = PickCourse(P, 1.f, 1.0);
			C.Via = SatMath::Turn(S.Dir, C.Via, 8.0 * Room / R);
			C.Height = Rng.FRandRange(13.f, 19.f) * Room;
			const FVector From = S.Dir * G->Ground(S.Dir);
			FSatBody Probe;
			Probe.Flock = C.Seed; Probe.Dur = (float)C.Height;
			SpawnShoal(N, C, Now + 0.15 - Halfway(Probe), ESatVariant::Normal, &From);
			MulticastPuff(From * SatM, 9, S.Radius);
		}
	}
}

void ASatSky::Hoover(ASatPawn* By)
{
	const ASatGameState* G = ASatGameState::Get(this);
	const ASatPlayerState* P = By ? By->Player() : nullptr;
	if (!G || !P || P->Slot >= SatMaxPlayers) return;
	const double Now = G->Now(), Room = G->Room();
	const FVector At = By->HasLine() ? By->Ball : By->HeadCm() / SatM + By->AimDir() * 24.0 * Room;
	TArray<TPair<double, int32>, TInlineAllocator<128>> Near;
	for (const FSatBody& B : Bodies.Items)
	{
		if (B.State != ESatBodyState::Free || B.Hp <= 0.f || B.Is(SatBody::Giant | SatBody::Anchor) || !Sticks(B) || !Target(B, Now)) continue;
		const double Gap = FVector::Dist(Where(B, Now), At) - B.Radius;
		if (Gap < 20.0 * Room && DamageOf(B, P->Slot, 1.5f, Loads[P->Slot].Things) >= B.Hp) Near.Add({ Gap, B.Id });
	}
	Near.Sort([](const TPair<double, int32>& X, const TPair<double, int32>& Y) { return X.Key < Y.Key; });
	// as much as anybody could wish for, and then some
	const int32 Most = FMath::Min(SatSwing::NeedMad(LineOf(P->Slot)) + 2 - Loads[P->Slot].Things, Near.Num());
	for (int32 i = 0; i < Most; ++i)
	{
		FSatBody* B = Find(Near[i].Value);
		if (!B) continue;
		FSatHit H;
		H.Id = B->Id;
		H.How = FSatHit::Magnet;
		H.Way = (At - Where(*B, Now)).GetSafeNormal();
		Loose(By, *B, H);
	}
	MulticastPuff(At * SatM, 7, (float)(12.0 * Room));
}

bool ASatSky::Moor(ASatPawn* By)
{
	ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	const ASatPlayerState* P = By ? By->Player() : nullptr;
	if (!G || !Mode || !P || P->Slot >= SatMaxPlayers || !G->Stats.Has(ESatFlag::Moor)) return false;
	const int32 Berths = FSatRules::Berths(G->Stats);
	if (Berths <= 0) return false;
	const FSatBody* Best = nullptr;
	double BestPower = 0.0;
	int32 N = 0;
	for (const FSatBody& B : Bodies.Items) if (B.State == ESatBodyState::Held && B.Holder == P->Slot + 1) ++N;
	FSatMoon M;
	for (const FSatBody& B : Bodies.Items)
	{
		if (B.State != ESatBodyState::Held || B.Holder != P->Slot + 1) continue;
		FSatMoon T;
		T.Species = B.Species; T.Variant = B.Variant; T.Tier = B.Tier; T.Roll = B.Roll; T.Things = (uint8)FMath::Min(N, 250);
		const double V = FSatRules::MoonPower(T, G->Stats);
		if (V > BestPower) { BestPower = V; Best = &B; M = T; }
	}
	if (!Best) return false;
	if (const int32 Need = FMath::Max(3, LineOf(P->Slot) / 2); N < Need) { Mode->Tell(By, FString::Printf(TEXT("A moon needs at least %d things on the line"), Need)); return false; }
	int32 Slot = -1;
	if (G->Run.Moons.Num() < Berths) { for (int32 s = 0; s < 8 && Slot < 0; ++s) if (!MoonIn(s)) Slot = s; }
	else
	{
		// full: the weakest one has to go, if this one is better
		int32 Weakest = 0;
		for (int32 i = 1; i < G->Run.Moons.Num(); ++i) if (FSatRules::MoonPower(G->Run.Moons[i], G->Stats) < FSatRules::MoonPower(G->Run.Moons[Weakest], G->Stats)) Weakest = i;
		if (BestPower <= FSatRules::MoonPower(G->Run.Moons[Weakest], G->Stats)) { Mode->Tell(By, TEXT("Every berth is taken by something better. Bring a bigger haul, or drop a moon")); return false; }
		Slot = G->Run.Moons[Weakest].Slot;
	}
	if (Slot < 0) return false;
	const FString Name = NameOf(*Best);
	M.Slot = (uint8)Slot;
	M.Since = G->Now();
	M.From = By->Ball * SatM;
	for (int32 k = Bodies.Items.Num() - 1; k >= 0; --k)
	{
		FSatBody& B = Bodies.Items[k];
		if (B.State != ESatBodyState::Held || B.Holder != P->Slot + 1) continue;
		if (B.Mesh) { GiveMesh(B.Mesh); B.Mesh = nullptr; }
		Bodies.Items.RemoveAt(k);
	}
	Bodies.MarkArrayDirty();
	Loads[P->Slot] = FSatLoad();
	if (MoonIn(Slot)) DropMoon(Slot, By->Place());
	G->Run.Moons.Add(M);
	G->Refresh();
	Mode->OnMoored(By, M, FString::Printf(TEXT("%d things tied into one: %s"), N, *Name));
	return true;
}

bool ASatSky::DropMoon(int32 Slot, const FVector& Near)
{
	ASatGameState* G = ASatGameState::Get(this);
	if (!G) return false;
	const int32 i = G->Run.Moons.IndexOfByPredicate([Slot](const FSatMoon& M) { return M.Slot == Slot; });
	if (i == INDEX_NONE) return false;
	const FSatMoon M = G->Run.Moons[i];
	const FVector At = MoonAt(Slot, G->Now());
	const float R = MoonRadius(Slot);
	G->Run.Moons.RemoveAt(i);
	FSatBody& B = Add(M.Species, (ESatVariant)M.Variant, M.Tier, SatBody::Moon);
	B.Roll = M.Roll;
	B.Radius = R;
	B.Order = M.Things;
	B.P0 = At * SatM;
	B.View = At * SatM;
	B.State = ESatBodyState::Falling;
	B.Land = SatMath::Turn(At.GetSafeNormal(), Near, 30.0 / G->Radius());
	B.Dur = 2.4f;
	B.Until = 1.0 + 0.12 * M.Interest;    // what the wait was worth
	Bodies.MarkItemDirty(B);
	G->Refresh();
	return true;
}

void ASatSky::Landed(FSatBody& B)
{
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	if (!Mode || B.Is(SatBody::Debris)) return;
	if (B.Is(SatBody::Meteor)) Mode->OnMeteor(B, false, FVector(B.Land));
	else if (B.Is(SatBody::Moon)) Mode->OnMoonDown(B);
	else if (B.Is(SatBody::Knocked)) Mode->OnKnocked(B, FVector(B.Land).GetSafeNormal());
}

// ---------------------------------------------------------------- server: helpers

void ASatSky::Conkers()
{
	ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	if (Now - LastConker < 2.5) return;
	for (int32 a = 0; a < SatMaxPlayers; ++a)
		for (int32 b = a + 1; b < SatMaxPlayers; ++b)
		{
			if (Loads[a].Things < 2 || Loads[b].Things < 2) continue;
			const ASatPawn* A = G->PawnInSlot(a), *B = G->PawnInSlot(b);
			if (!A || !B || !A->HasLine() || !B->HasLine()) continue;
			if (FVector::Dist(A->Ball, B->Ball) > A->BallRadius + B->BallRadius + 1.4 * G->Room()) continue;
			if ((A->BallVel - B->BallVel).Size() < 7.0 * G->Room()) continue;
			LastConker = Now;
			const FVector At = (A->Ball + B->Ball) * 0.5;
			const double R = 19.0 * G->Room();
			MulticastPuff(At * SatM, 7, (float)R);
			Loads[a].Bank.Extra += 0.5;
			Loads[b].Bank.Extra += 0.5;
			G->AddFever(0.10);
			if (ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>()) Mode->OnConkers(a, b);
			Blast(At, R, a, 3.0);
			return;
		}
}

void ASatSky::TickHelpers(float Dt)
{
	ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	if (Whopper.Phase != ESatWhop::None) return;

	// moons run into things
	MoonLeft -= Dt;
	if (MoonLeft <= 0.0 && G->Run.Moons.Num())
	{
		MoonLeft = 0.12;
		for (const FSatMoon& M : G->Run.Moons)
		{
			const FVector At = MoonAt(M.Slot, Now);
			const double R = MoonRadius(M.Slot) + 1.0 * G->Room();
			for (FSatBody& B : Bodies.Items)
			{
				if (B.State != ESatBodyState::Free || B.Hp <= 0.f || B.Is(SatBody::Anchor) || FVector::DistSquared(Where(B, Now), At) > FMath::Square(R + B.Radius)) continue;
				Blast(At, R, -1, 5.0);
				break;
			}
		}
	}

	// autocasters shoot one thing after the other
	const int32 Level = G->Run.Level(ESatMachine::Autocaster);
	if (Level > 0)
		for (const FSatPlaced& M : G->Run.Placed)
		{
			if (M.Machine() != ESatMachine::Autocaster || M.HeldBy) continue;
			double& Ready = AutoReady.FindOrAdd(M.Id, Now + 2.0);
			if (Now < Ready) continue;
			const FVector D = FVector(M.Dir).GetSafeNormal();
			const FVector At = D * (G->Ground(D) + 3.0);
			FSatBody* Best = nullptr;
			double BestDist = 60.0 * G->Room();
			for (FSatBody& B : Bodies.Items)
			{
				if (B.State != ESatBodyState::Free || B.Hp <= 0.f || B.Variant || B.Is(SatBody::Anchor | SatBody::Marked | SatBody::Giant | SatBody::Comet | SatBody::Bomb) || B.Tier > FMath::Max(0, G->Run.Tier())) continue;
				const FVector P = Where(B, Now);
				const double Dist = FVector::Dist(P, At);
				if (Dist < BestDist && ((P - At).GetSafeNormal() | D) > 0.12) { BestDist = Dist; Best = &B; }
			}
			if (!Best) { Ready = Now + 0.8; continue; }
			Ready = Now + 5.0 / (1.0 + 0.06 * (Level - 1));
			MulticastBolt({ FVector_NetQuantize(At * SatM), FVector_NetQuantize(Where(*Best, Now) * SatM) }, 1);
			Best->Bits |= SatBody::Quiet;
			Knock(*Best, -1, &D);
		}

	// drones pick things off and let them drop near somebody
	const double Rate = G->Stats[ESatStat::DroneRate] * (0.6 + 0.4 * G->Crew());
	if (Rate > 0.0 && G->Stats.Has(ESatFlag::Drones))
	{
		DroneBank = FMath::Min(DroneBank + Rate * Dt, 2.0);
		if (DroneBank >= 1.0)
			if (const ASatPawn* P = SomePawn())
			{
				FSatBody* Best = nullptr;
				double BestDist = 45.0 * G->Room();
				for (FSatBody& B : Bodies.Items)
				{
					if (B.State != ESatBodyState::Free || B.Hp <= 0.f || B.Is(SatBody::Anchor | SatBody::Giant | SatBody::Comet | SatBody::Bomb) || B.Tier > FMath::Max(0, G->Run.Tier())) continue;
					const double Dist = FVector::Dist(Where(B, Now), P->Feet());
					if (Dist < BestDist) { BestDist = Dist; Best = &B; }
				}
				if (Best)
				{
					DroneBank -= 1.0;
					const FVector D = SatMath::Walk(P->Place(), SatMath::Tangent(P->Fwd, P->Place()), 6.0 / G->Radius());
					MulticastBolt({ FVector_NetQuantize(Where(*Best, Now) * SatM) }, 2);
					Knock(*Best, P->Player() ? P->Player()->Slot : -1, &D, 0.5f);
				}
			}
	}
}

void ASatSky::TickHauls(float Dt)
{
	const ASatGameState* G = ASatGameState::Get(this);
	for (int32 s = 0; s < SatMaxPlayers; ++s)
	{
		ASatPawn* P = G->PawnInSlot(s);
		FSatLoad& L = Loads[s];
		if (P) { P->BankThings = (uint8)FMath::Min(L.Bank.Things, 250); P->BankExtra = (float)L.Bank.Extra; }
		if (L.Things == 0 && L.Bank.Things == 0) { L.Torn = 0.f; continue; }
		if (!P)
		{
			// gone in the middle of a swing
			for (FSatBody& B : Bodies.Items) if (B.State == ESatBodyState::Held && B.Holder == s + 1) Knock(B, -1);
			L = FSatLoad();
			continue;
		}
		// the owner says when it lets go; this is for lines that got lost on the way
		L.Torn = P->HasLine() ? 0.f : L.Torn + Dt;
		if (L.Torn > 1.5f) Drop(P, P->Place(), 0.f, ESatDrop::Lost);
	}
}

// ---------------------------------------------------------------- server: Whopper

bool ASatSky::StartWhopper()
{
	ASatGameState* G = ASatGameState::Get(this);
	if (!G || Whopper.Phase != ESatWhop::None) return false;
	FVector Mid = FVector::ZeroVector;
	FVector Look = FVector::ZeroVector;
	for (int32 s = 0; s < SatMaxPlayers; ++s) if (const ASatPawn* P = G->PawnInSlot(s)) { Mid += P->Place(); Look += P->Fwd; }
	FVector Up = Mid.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	// a crew that is all over the planet: to where somebody is, close to the others. They fly over, see ASatPawn::Gather
	double Widest = 0.0, Least = 1e9;
	for (int32 s = 0; s < SatMaxPlayers; ++s) if (const ASatPawn* P = G->PawnInSlot(s)) Widest = FMath::Max(Widest, SatMath::Angle(P->Place(), Up));
	if (Widest > 0.5)
		for (int32 s = 0; s < SatMaxPlayers; ++s)
			if (const ASatPawn* P = G->PawnInSlot(s))
			{
				double Sum = 0.0;
				for (int32 o = 0; o < SatMaxPlayers; ++o) if (const ASatPawn* Q = G->PawnInSlot(o)) Sum += SatMath::Angle(P->Place(), Q->Place());
				if (Sum < Least) { Least = Sum; Mid = P->Place(); Look = P->Fwd; }
			}
	if (Widest > 0.5) Up = Mid.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Whopper.Phase = ESatWhop::Coming;
	Whopper.T0 = G->Now();
	Whopper.Dir = SatMath::Walk(Up, SatMath::Tangent(Look, Up), 0.42);
	Whopper.Near = 0.f;
	Whopper.Heave = 0.f;
	constexpr int32 Posts[SatNumSectors] = { 2, 3, 3, 4, 5 };
	Whopper.Anchors = (uint8)(Posts[FMath::Clamp<int32>(G->Run.Sector, 0, SatNumSectors - 1)] + G->Crew());
	Whopper.Turn = 0.f;
	Whopper.TurnT = G->Now();
	Whopper.Spin = 0.05f;
	Whopper.Left = Whopper.Anchors;
	Whopper.Ends = G->Now() + 8.0 + 240.0;
	EventLeft = 0;
	// everybody else gets out of its way
	for (FSatBody& B : Bodies.Items) if (B.State == ESatBodyState::Free) { B.Until = FMath::Min(B.Until, G->Now() + 2.0 + Rng.FRandRange(0.f, 1.5f)); Bodies.MarkItemDirty(B); }
	return true;
}

void ASatSky::HeaveHit(float Amount)
{
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G || Whopper.Phase != ESatWhop::Heave) return;
	Whopper.Heave = FMath::Min(1.f, Whopper.Heave + Amount / (6.f * FMath::Pow((float)G->Crew(), 0.85f)));
}

void ASatSky::EndWhopper(bool bWon)
{
	const ASatGameState* G = ASatGameState::Get(this);
	for (FSatBody& B : Bodies.Items) if (B.Is(SatBody::Anchor) && B.Mesh) { GiveMesh(B.Mesh); B.Mesh = nullptr; }
	Bodies.Items.RemoveAll([](const FSatBody& B) { return B.Is(SatBody::Anchor); });
	Bodies.MarkArrayDirty();
	if (!bWon) { Whopper.Phase = ESatWhop::Leaving; Whopper.T0 = G->Now(); }
}

void ASatSky::TickWhopper(float Dt)
{
	ASatGameState* G = ASatGameState::Get(this);
	ASatGameMode* Mode = GetWorld()->GetAuthGameMode<ASatGameMode>();
	if (Whopper.Phase == ESatWhop::None || !Mode) return;
	const double Now = G->Now(), In = Now - Whopper.T0;
	switch (Whopper.Phase)
	{
	case ESatWhop::Coming:
		if (In > 8.0)
		{
			Whopper.Phase = ESatWhop::Fight;
			Whopper.T0 = Now;
			for (int32 i = 0; i < Whopper.Anchors; ++i)
			{
				FSatBody& B = Add(i, ESatVariant::Normal, 0, SatBody::Anchor);
				B.Radius = FMath::Clamp(WhopperRadius() * 0.085f, 1.3f, 5.5f);
				Bodies.MarkItemDirty(B);
			}
			VolleyLeft = 9.f;
			Mode->OnWhopper(ESatNews::WhopperCome);
		}
		break;
	case ESatWhop::Fight:
	{
		float Sum = 0.f;
		int32 Left = 0;
		for (int32 i = Bodies.Items.Num() - 1; i >= 0; --i)
		{
			FSatBody& B = Bodies.Items[i];
			if (!B.Is(SatBody::Anchor)) continue;
			if (B.Hp <= 0.f)
			{
				const FVector At = AnchorAt(B.Species, Now);
				if (B.Mesh) { GiveMesh(B.Mesh); B.Mesh = nullptr; }
				MulticastPuff(At * SatM, 2, B.Radius);
				Mode->OnAnchor(At.GetSafeNormal());
				Bodies.Items.RemoveAt(i);
				Bodies.MarkArrayDirty();
				continue;
			}
			Sum += B.Hp;
			++Left;
		}
		if (Left < Whopper.Left && Left > 0)
		{
			// with every post it loses it turns faster, the other way round, and throws something
			Whopper.Turn = (float)FMath::Fmod(Whopper.Turn + (Now - Whopper.TurnT) * Whopper.Spin, UE_DOUBLE_TWO_PI);
			Whopper.TurnT = Now;
			Whopper.Spin = (Whopper.Spin > 0.f ? -1.f : 1.f) * (0.08f + 0.30f * (1.f - (float)Left / FMath::Max<int32>(1, Whopper.Anchors)));
			VolleyLeft = FMath::Min(VolleyLeft, 1.2f);
		}
		Whopper.Left = (uint8)Left;
		Whopper.Near = SatMath::Ease(Whopper.Near, 1.f - Sum / FMath::Max<int32>(1, Whopper.Anchors), 1.5f, Dt);
		if (Left == 0) { Whopper.Phase = ESatWhop::Heave; Whopper.T0 = Now; Whopper.Ends = FMath::Max(Whopper.Ends, Now + 45.0); Mode->OnWhopper(ESatNews::WhopperAnchor); break; }
		VolleyLeft -= Dt;
		if (VolleyLeft <= 0.f)
		{
			VolleyLeft = Rng.FRandRange(7.f, 10.5f);
			for (int32 s = 0; s < SatMaxPlayers; ++s)
				if (const ASatPawn* P = G->PawnInSlot(s))
					for (int32 k = 0; k < 3; ++k) DropMeteor(P->Place(), k == 0 ? 1.5f : 9.f, true);
			MulticastPuff(WhopperAt(Now) * SatM, 3, WhopperRadius());
		}
		if (Now > Whopper.Ends) { EndWhopper(false); Mode->OnWhopper(ESatNews::WhopperGone); }
		break;
	}
	case ESatWhop::Heave:
		Whopper.Near = SatMath::Ease(Whopper.Near, 0.9f + 0.1f * Whopper.Heave, 2.f, Dt);
		Whopper.Heave = FMath::Max(0.f, Whopper.Heave - 0.012f * Dt);
		if (Whopper.Heave >= 0.999f) { Whopper.Phase = ESatWhop::Falling; Whopper.T0 = Now; Mode->OnWhopper(ESatNews::WhopperDown); }
		else if (Now > Whopper.Ends) { EndWhopper(false); Mode->OnWhopper(ESatNews::WhopperGone); }
		break;
	case ESatWhop::Falling:
		if (In > 5.0 && !G->Nova.bActive) Mode->OnWhopperLanded();
		break;
	case ESatWhop::Leaving:
		if (In > 9.0) Whopper = FSatWhopper();
		break;
	default: break;
	}
}

// ---------------------------------------------------------------- frame

void ASatSky::ServerTick(float Dt)
{
	ASatGameState* G = ASatGameState::Get(this);
	const double Now = G->Now();
	const bool bCalm = Whopper.Phase == ESatWhop::None;
	const bool bFight = Whopper.Phase == ESatWhop::Fight;

	// things that go off
	for (int32 n = 0; n < 24; ++n)
	{
		const int32 i = Fuses.IndexOfByPredicate([Now](const FFuse& F) { return Now >= F.At; });
		if (i == INDEX_NONE) break;
		const FFuse F = Fuses[i];
		Fuses.RemoveAtSwap(i);
		Explode(F.Id, F.Slot);
	}
	TickHauls(Dt);
	Conkers();
	TickSlams();

	// what came down, and what nobody can see any more
	SweepLeft -= Dt;
	const bool bSweep = SweepLeft <= 0.f;
	if (bSweep) SweepLeft = 0.4f;
	bool bGone = false;
	for (int32 i = Bodies.Items.Num() - 1; i >= 0; --i)
	{
		const FSatBody& X = Bodies.Items[i];
		const bool bFalls = X.State == ESatBodyState::Falling && Now >= X.T0 + X.Dur;
		const bool bLand = bFalls && X.Is(SatBody::Knocked | SatBody::Meteor | SatBody::Debris | SatBody::Moon);
		bool bLeave = bFalls && !bLand && Now > X.T0 + X.Dur + 1.0;   // its slam got lost
		if (X.State == ESatBodyState::Free && !X.Is(SatBody::Anchor))
		{
			bLeave = Now > X.Until;
			if (bSweep && !bLeave && X.Hp > 0.f)
			{
				const FVector D = Where(X, Now).GetSafeNormal();
				double Least = 9.0;
				const double Seen = Horizon(G->Radius(), X.Dur) + 0.25, Way = Now - X.T0 - Halfway(X);
				for (int32 s = 0; s < SatMaxPlayers; ++s)
					if (const ASatPawn* P = G->PawnInSlot(s))
					{
						Least = FMath::Min(Least, SatMath::Angle(P->Place(), D));
						// whoever rides a moon may be on the way there
						if (P->On && Way < 0.0) Least = FMath::Min(Least, SatMath::Angle(MoonAt(P->On - 1, Now - Way).GetSafeNormal(), FVector(X.Land).GetSafeNormal()));
					}
				bLeave = Least < 9.0 && ((Least > Seen && Way > 0.0) || Least > Seen + 0.9);
			}
		}
		if (!bLand && !bLeave) continue;
		if (bLand && GetNetMode() != NM_DedicatedServer && !X.bBoomed) BoomHere(Bodies.Items[i]);
		if (Bodies.Items[i].Mesh) { GiveMesh(Bodies.Items[i].Mesh); Bodies.Items[i].Mesh = nullptr; }
		FSatBody L = Bodies.Items[i];
		Bodies.Items.RemoveAt(i);
		bGone = true;
		if (bLand) Landed(L);
	}
	if (bGone) Bodies.MarkArrayDirty();

	TickWhopper(Dt);
	if (!G->bPlaying && G->Nova.bActive) return;

	// more of everything
	SpawnLeft -= Dt;
	if (SpawnLeft <= 0.f && (bCalm || bFight) && !G->Nova.bActive)
	{
		int32 Free = 0, Seen = 0;
		for (const FSatBody& B : Bodies.Items) if (B.State == ESatBodyState::Free && !B.Is(SatBody::Anchor)) { ++Free; if (FMath::Abs(Now - B.T0 - Halfway(B)) < Halfway(B) * 0.7) ++Seen; }
		const bool bFrenzy = G->Frenzy();
		const int32 Want = bFight ? FMath::RoundToInt32(26 * FMath::Sqrt(Crowd())) : FMath::Min(340, FMath::RoundToInt32(G->Stats[ESatStat::Sky] * Crowd() * (bFrenzy ? 1.5 : 1.0)));
		// and whoever empties it faster than it fills gets help: a bare sky is no fun
		SpawnLeft = (bFrenzy ? 0.14f : FMath::Lerp(0.15f, 0.45f, SatMath::Smooth(0.3f, 0.85f, (float)Free / FMath::Max(1, Want)))) / (float)FMath::Sqrt(Crowd());
		// a sky that has just been swept clean fills up from above, otherwise things come over the horizon
		if (Free < Want) SpawnNext(Seen < Want * (bFrenzy ? 0.9 : 0.5) ? Rng.FRandRange(0.45f, 0.95f) : 0.f, bFrenzy ? 0.85f : 0.55f);
	}
	// special guests
	if (EventLeft > 0 && bCalm)
	{
		EventWait -= Dt;
		if (EventWait <= 0.f)
		{
			FSatShoal S = FSatRules::PickShoal(G->Run, G->Meta, G->Stats, Rng, EventKind == ESatEvent::Junk ? (int32)ESatClass::Metal : EventKind == ESatEvent::Migration ? (FSatRules::ClassSeen(G->Run, G->Meta, 4) ? (int32)ESatClass::Life : 0) : EventKind == ESatEvent::Comet ? (int32)ESatClass::Ice : 0);
			S.Tier = FMath::Max(0, G->Run.Tier());
			ESatVariant V = ESatVariant::Normal;
			float Head = 0.35f;
			EventWait = 1.4f;
			switch (EventKind)
			{
			case ESatEvent::Migration: S.Count = 13; EventWait = 0.9f; break;
			case ESatEvent::Junk: S.Count = 9; S.Bombs = 0.34; if (FSatData::Species(S.Species).Kind == ESatKind::Bomb) S.Species = FSatData::FindSpecies(TEXT("satellite")); break;
			case ESatEvent::Golden: S.Count = 6; V = ESatVariant::Golden; EventWait = 3.f; if (S.Species == FSatData::FindSpecies(TEXT("fridge"))) S.Species = 0; break;
			case ESatEvent::Comet: S.Count = 1; S.bComet = true; S.bGiant = false; Head = 0.0f; EventWait = 1.6f; break;
			default: break;
			}
			const FCourse C = PickCourse(SomePawn(), 0.9f, Head);
			FSatBody Probe;
			Probe.Flock = C.Seed; Probe.Dur = (float)C.Height; Probe.Bits = S.bComet ? SatBody::Comet : 0;
			SpawnShoal(S, C, Now - Halfway(Probe) * Head, V);
			--EventLeft;
		}
	}
	TickHelpers(Dt);
}

void ASatSky::Tick(float Dt)
{
	Super::Tick(Dt);
	const ASatGameState* G = ASatGameState::Get(this);
	if (!G) return;
	Dt = FMath::Min(Dt, 0.1f);
	if (HasAuthority()) ServerTick(Dt);
	if (GetNetMode() != NM_DedicatedServer) ViewTick(Dt);
}
