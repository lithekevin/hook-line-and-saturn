#include "Game/SatGameState.h"

#include "Engine/World.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerState.h"
#include "Game/SatLoot.h"
#include "Game/SatSky.h"
#include "Net/UnrealNetwork.h"
#include "View/SatFx.h"
#include "View/SatMachines.h"
#include "View/SatPlanet.h"

ASatGameState::ASatGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetNetUpdateFrequency(12.f);
	SetMinNetUpdateFrequency(8.f);
	Run.Reset(0);
	Meta.Reset();
}

void ASatGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatGameState, Run);
	DOREPLIFETIME(ASatGameState, Meta);
	DOREPLIFETIME(ASatGameState, Craters);
	DOREPLIFETIME(ASatGameState, WorldSeed);
	DOREPLIFETIME(ASatGameState, Event);
	DOREPLIFETIME(ASatGameState, EventStart);
	DOREPLIFETIME(ASatGameState, EventEnd);
	DOREPLIFETIME(ASatGameState, Streak);
	DOREPLIFETIME(ASatGameState, StreakEnd);
	DOREPLIFETIME(ASatGameState, OverdriveEnd);
	DOREPLIFETIME(ASatGameState, Fever);
	DOREPLIFETIME(ASatGameState, FrenzyEnd);
	DOREPLIFETIME(ASatGameState, Nova);
	DOREPLIFETIME(ASatGameState, bPlaying);
	DOREPLIFETIME(ASatGameState, JoinCode);
	DOREPLIFETIME(ASatGameState, WorldName);
	DOREPLIFETIME(ASatGameState, Sky);
}

ASatGameState* ASatGameState::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	return W ? W->GetGameState<ASatGameState>() : nullptr;
}

void ASatGameState::BeginPlay()
{
	Super::BeginPlay();
	SmoothNow = GetServerWorldTimeSeconds();
	Refresh();
	SnapRadius();
	if (GetNetMode() != NM_DedicatedServer)
	{
		FActorSpawnParameters P;
		P.Owner = this;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		Planet = GetWorld()->SpawnActor<ASatPlanet>(P);
		Machines = GetWorld()->SpawnActor<ASatMachines>(P);
		Fx = GetWorld()->SpawnActor<ASatFx>(P);
		Loot = GetWorld()->SpawnActor<ASatLoot>(P);
	}
}

void ASatGameState::SnapRadius()
{
	ViewRadius = WantedRadius();
	RefreshTerrain();
}

// the planet behind the title is a small one: it has to fit on the screen with everything on it
double ASatGameState::WantedRadius() const { return bPlaying ? FSatRules::PlanetRadius(Run.Mass) : 21.0; }

void ASatGameState::Tick(float Dt)
{
	Super::Tick(Dt);
	// the engine corrects the shared clock in small jumps, this hides them
	const double Server = GetServerWorldTimeSeconds();
	SmoothNow += Dt;
	const double Error = Server - SmoothNow;
	if (FMath::Abs(Error) > 1.0) SmoothNow = Server;
	else SmoothNow += Error * FMath::Min(1.0, Dt * 0.8);

	const double Target = WantedRadius();
	ViewRadius = FMath::Abs(Target - ViewRadius) < 1e-4 ? Target : SatMath::Ease(ViewRadius, Target, 1.1f, Dt);
	Terrain.Radius = ViewRadius;

	RateLeft -= Dt;
	if (RateLeft <= 0.f) { RateLeft = 0.2f; UpdateRates(); }
	Pings.RemoveAll([this](const FSatPing& P) { return SmoothNow - P.Time > 6.0; });
}

void ASatGameState::AddPing(int32 Slot, int32 Body, const FVector& Dir)
{
	Pings.RemoveAll([Slot](const FSatPing& P) { return P.Slot == Slot; });
	Pings.Add({ Slot, Body, Dir, SmoothNow });
}

void ASatGameState::UpdateRates()
{
	const double Fast = SmoothNow < OverdriveEnd ? 6.0 : 1.0;
	for (int32 i = 0; i < SatNumRes; ++i) LiveRate.V[i] = Stats.Rate[i] * Fast;
	LiveMassRate = Stats.MassRate * Fast;
	// machines close to an engineer run at double speed
	for (const FSatPlaced& P : Run.Placed)
	{
		const FSatMachineDef& D = FSatData::Machine(P.Machine());
		if (D.Makes < 0) continue;
		for (APlayerState* S : PlayerArray)
		{
			const ASatPlayerState* Who = Cast<ASatPlayerState>(S);
			const ASatPawn* Pn = Who && Who->TradeKind() == ESatTrade::Engineer ? Who->GetPawn<ASatPawn>() : nullptr;
			if (Pn && Pn->On == 0 && SatMath::Angle(Pn->Dir, FVector(P.Dir).GetSafeNormal()) * ViewRadius < 14.0) { LiveRate.V[D.Makes] += FSatRules::MachineRate(Run, Stats, P) * Fast; break; }
		}
	}
}

double ASatGameState::FallAge() const { return Sky && Sky->Whopper.Phase == ESatWhop::Falling && !Nova.bActive ? FMath::Max(0.0, SmoothNow - Sky->Whopper.T0) : -1.0; }

double ASatGameState::Sea() const
{
	const float D = (float)Run.Decade();
	if (D < 3.5f) return 0.0;
	return ViewRadius * (1.0 + FMath::Lerp(-0.055, -0.010, (double)SatMath::Smooth(3.5f, 8.5f, D)));
}

float ASatGameState::Green() const
{
	const float Houses = FMath::Min(3, Run.CountPlaced(ESatMachine::Greenhouse)) / 3.f;
	return FMath::Clamp(0.85f * SatMath::Smooth(2.5f, 9.f, (float)Run.Decade()) + 0.15f * Houses, 0.f, 1.f);
}

FVector ASatGameState::SunDir() const
{
	const FVector Axis = FVector(0.35, -0.2, 0.92).GetSafeNormal();
	const FVector Start = FVector(0.62, 0.30, 0.55).GetSafeNormal();
	return Start.RotateAngleAxis(SmoothNow * 360.0 / 660.0, Axis);
}

uint32 ASatGameState::HashOfRun() const
{
	uint32 H = GetTypeHash(Run.Chart) ^ GetTypeHash(Meta.Nebula) * 3u ^ Run.Sector ^ (uint32)Run.Tier() * 977u ^ Run.Crew * 7919u;
	for (uint16 U : Run.Upgrades) H = HashCombineFast(H, U);
	for (uint16 M : Run.Machines) H = HashCombineFast(H, M);
	for (uint16 B : Run.Brightness) H = HashCombineFast(H, B);
	for (const FSatPlaced& P : Run.Placed) H = HashCombineFast(H, P.Id * 31u + P.Type + P.HeldBy * 101u + GetTypeHash(FVector(P.Dir)));
	for (const FSatMoon& M : Run.Moons) H = HashCombineFast(H, M.Species * 7u + M.Slot * 131u + M.Variant * 11u + (uint32)M.Tier * 17u);
	H = HashCombineFast(H, (uint32)Meta.StarsTotal() * 13u + Meta.Feats + Meta.Novas);
	return H;
}

void ASatGameState::Refresh()
{
	FSatRules::Compute(Run, Meta, Stats);
	for (int32 i = 0; i < SatNumTrades; ++i) TradeStats[i] = FSatRules::ForTrade(Stats, (ESatTrade)i);
	const uint32 H = HashOfRun();
	if (H != LastHash) { LastHash = H; ++StateSerial; }
	UpdateRates();
}

void ASatGameState::RefreshTerrain()
{
	Terrain.Seed = (uint32)WorldSeed + Run.Sector * 1013u;
	Terrain.Radius = ViewRadius;
	Terrain.SetCraters(Craters, FMath::Max(SmoothNow, GetServerWorldTimeSeconds()));
	++TerrainSerial;
}

void ASatGameState::OnRep_Run() { Refresh(); }
void ASatGameState::OnRep_Meta() { Refresh(); }
void ASatGameState::OnRep_Craters() { RefreshTerrain(); }

ASatPlayerState* ASatGameState::PlayerInSlot(int32 Slot) const
{
	for (APlayerState* P : PlayerArray) if (ASatPlayerState* S = Cast<ASatPlayerState>(P)) if (S->Slot == Slot && !S->IsInactive()) return S;
	return nullptr;
}

ASatPawn* ASatGameState::PawnInSlot(int32 Slot) const
{
	const ASatPlayerState* S = PlayerInSlot(Slot);
	return S ? S->GetPawn<ASatPawn>() : nullptr;
}

int32 ASatGameState::Crew() const
{
	int32 N = 0;
	for (APlayerState* P : PlayerArray) if (P && !P->IsInactive() && !P->IsOnlyASpectator()) ++N;
	return FMath::Clamp(N, 1, SatMaxPlayers);
}

void ASatGameState::AddFever(double Amount)
{
	if (!HasAuthority() || !bPlaying || Nova.bActive || Frenzy() || Amount <= 0.0) return;
	// a bigger crew hits more often
	Fever += (float)(Amount / FMath::Pow((double)Crew(), 0.75));
	if (Fever < 1.f) return;
	Fever = 0.f;
	FrenzyEnd = SmoothNow + Stats[ESatStat::FrenzyTime];
	++Meta.TotalFrenzies;
	News(ESatNews::Frenzy, FString(), Stats[ESatStat::FrenzyTime]);
}

void ASatGameState::News_Implementation(ESatNews Kind, const FString& Text, double Value) { OnNews.Broadcast(Kind, Text, Value); }
