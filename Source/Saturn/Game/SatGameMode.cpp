#include "Game/SatGameMode.h"

#include "Core/SatSettings.h"
#include "Engine/World.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"
#include "Saturn.h"
#include "View/SatMachines.h"

namespace Feats
{
	enum { Bite, Boot, Full, Full50, Gold, Cosmic, Pancake, Suzette, Conkers, Ridiculous, HoleInOne, Industry, Moonlight, DanceCard, Astronomer, Atlas, Roll, Rush, Spring, Weather, Contractor,
		BigGame, Teapot, Collector, Completionist, Halley, Pluto, Mars, Saturn, Shepherd };
}

ASatGameMode::ASatGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	GameStateClass = ASatGameState::StaticClass();
	PlayerControllerClass = ASatPlayerController::StaticClass();
	PlayerStateClass = ASatPlayerState::StaticClass();
	DefaultPawnClass = ASatPawn::StaticClass();
	HUDClass = nullptr;
	bUseSeamlessTravel = false;
	bPauseable = false;
	Rng.GenerateNewSeed();
}

// ---------------------------------------------------------------- setting up

void ASatGameMode::InitGame(const FString& Map, const FString& Options, FString& Error)
{
	Super::InitGame(Map, Options, Error);
	bTest = UGameplayStatics::HasOption(Options, TEXT("test"));
	SaveSlot = UGameplayStatics::HasOption(Options, TEXT("world")) ? FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("world"), 0), 0, SatSave::NumSlots - 1) : -1;
	World.Run.Reset(0);
	World.Meta.Reset();
	World.WorldSeed = Rng.RandRange(1, 1 << 28);
	World.Name = TEXT("Little planet");
	if (UGameplayStatics::HasOption(Options, TEXT("seed"))) World.WorldSeed = UGameplayStatics::GetIntOption(Options, TEXT("seed"), 1);
	if (SaveSlot >= 0 && !bTest) SatSave::Load(SaveSlot, World);
	SatSave::Clean(World);
}

void ASatGameMode::InitGameState()
{
	Super::InitGameState();
	ASatGameState* S = G();
	S->Run = World.Run;
	S->Meta = World.Meta;
	S->WorldSeed = World.WorldSeed;
	S->WorldName = World.Name;
	S->bPlaying = SaveSlot >= 0 || bTest;
	if (!S->bPlaying)
	{
		// the title screen shows a planet that has already come a long way
		S->Run.Mass = S->Run.BestMass = 3e11;
		S->WorldSeed = 5;
		// somebody has been busy here
		struct FThing { ESatMachine M; double Angle, Dist; float Yaw; };
		static const FThing Yard[] = {
			{ ESatMachine::Drill, 2.0, 11.0, 0.f }, { ESatMachine::Condenser, 318.0, 9.5, 30.f }, { ESatMachine::Greenhouse, 282.0, 14.5, 0.f }, { ESatMachine::Scrapper, 236.0, 9.5, 40.f },
			{ ESatMachine::Crusher, 196.0, 14.5, 0.f }, { ESatMachine::Kiln, 152.0, 10.0, 200.f }, { ESatMachine::Press, 108.0, 14.0, 0.f }, { ESatMachine::Autocaster, 62.0, 11.0, 0.f }, { ESatMachine::Condenser, 34.0, 17.0, 0.f }, { ESatMachine::Drill, 330.0, 18.0, 90.f } };
		for (const FThing& T : Yard)
		{
			FSatPlaced X;
			X.Id = S->Run.NextId++;
			X.Type = (uint8)T.M;
			X.Yaw = T.Yaw;
			X.Dir = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(T.Angle, FVector(0, 0, 1)), T.Dist / S->WantedRadius());
			S->Run.Placed.Add(X);
		}
		for (int32 i = 0; i < SatNumChart; ++i) if (FSatData::Star(i).Flags >> (int32)ESatFlag::Sheep & 1ull) S->Run.Chart |= 1ull << i;
	}
	S->Run.Crew = 1;
	Rank = FSatData::RankOf(S->Run.BestMass);
	S->Refresh();
	S->SnapRadius();
	FActorSpawnParameters P;
	P.Owner = S;
	P.ObjectFlags |= RF_Transient;
	S->Sky = GetWorld()->SpawnActor<ASatSky>(P);
}

void ASatGameMode::StartPlay()
{
	Super::StartPlay();
	ASatGameState* S = G();
	NextEvent = 150.0 + Rng.FRandRange(-20.f, 25.f);
	if (S->bPlaying && World.Stamp > 0)
	{
		// machines kept going while nobody was there
		const double Away = (double)(FDateTime::UtcNow().ToUnixTimestamp() - World.Stamp);
		if (Away > 120.0)
		{
			double Mass = 0.0;
			const FSatPurse Got = FSatRules::OfflineGains(S->Run, S->Stats, Away, Mass);
			if (Got.Sum() > 0.0) for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (ASatPlayerController* P = Cast<ASatPlayerController>(It->Get()); P && P->IsLocalController()) P->ClientAway(Away, Got, Mass);
			S->Refresh();
			S->SnapRadius();
		}
	}
	S->Sky->Fill();
	LastSave = GetWorld()->GetTimeSeconds();
}

void ASatGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& Id, FString& Error)
{
	Super::PreLogin(Options, Address, Id, Error);
	if (!Error.IsEmpty()) return;
	if (UGameplayStatics::ParseOption(Options, TEXT("ver")) != SAT_NET_VERSION) Error = TEXT("This crew plays a different version of the game.");
	else if (GetNumPlayers() >= SatMaxPlayers) Error = TEXT("This planet is full: four anglers at most.");
	else if (const ASatGameState* S = G(); S && !S->bPlaying) Error = TEXT("Nobody is home yet.");
}

FString ASatGameMode::InitNewPlayer(APlayerController* C, const FUniqueNetIdRepl& Id, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(C, Id, Options, Portal);
	if (ASatPlayerState* P = C->GetPlayerState<ASatPlayerState>())
	{
		FString Name = USatSettings::CleanName(UGameplayStatics::ParseOption(Options, TEXT("Name")));
		// never the name of the Windows account: only what was typed in the game
		if (C->IsLocalController()) Name = USatSettings::Get()->NiceName();
		if (Name.IsEmpty()) Name = TEXT("Angler");
		P->SetPlayerName(Name);
		// first free seat
		uint8 Taken = 0;
		for (APlayerState* O : GameState->PlayerArray) if (const ASatPlayerState* S = Cast<ASatPlayerState>(O); S && S != P && !S->IsInactive() && S->Slot < SatMaxPlayers) Taken |= 1 << S->Slot;
		// two can knock at the same moment while only one seat is left
		if (Taken == (1 << SatMaxPlayers) - 1) return TEXT("This planet is full: four anglers at most.");
		P->Slot = 0;
		while (P->Slot < SatMaxPlayers - 1 && (Taken >> P->Slot & 1)) ++P->Slot;
		P->Trade = (uint8)FMath::Clamp(C->IsLocalController() ? USatSettings::Get()->Trade : UGameplayStatics::GetIntOption(Options, TEXT("trade"), 0), 0, SatNumTrades - 1);
		const int32 Hat = C->IsLocalController() ? USatSettings::Get()->Hat : UGameplayStatics::GetIntOption(Options, TEXT("hat"), 0);
		P->Hat = (uint8)(Hat >= 0 && Hat < SatNumHats && (World.Meta.Hats >> Hat & 1) ? Hat : 0);
	}
	return Error;
}

void ASatGameMode::RestartPlayer(AController* C)
{
	if (!C || C->IsPendingKillPending()) return;
	const ASatPlayerState* P = C->GetPlayerState<ASatPlayerState>();
	if (C->GetPawn() || !P) return;
	FActorSpawnParameters Sp;
	Sp.Owner = C;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Sp.ObjectFlags |= RF_Transient;
	ASatPawn* Pawn = GetWorld()->SpawnActor<ASatPawn>(ASatPawn::StaticClass(), FTransform::Identity, Sp);
	if (!Pawn) return;
	Pawn->PlaceAt(ASatPawn::Berth(P->Slot, G()->Radius()));
	Pawn->Move.Dir = Pawn->Dir;
	Pawn->Move.Aim = Pawn->Fwd;
	C->Possess(Pawn);
	if (ASatPlayerController* S = Cast<ASatPlayerController>(C)) S->ClientPutAt(Pawn->Dir);
}

void ASatGameMode::PostLogin(APlayerController* C)
{
	Super::PostLogin(C);
	CountCrew();
	if (G()->bPlaying && !C->IsLocalController()) G()->News(ESatNews::Joined, Who(C), 0.0);
}

void ASatGameMode::Logout(AController* C)
{
	if (const ASatPlayerState* P = C ? C->GetPlayerState<ASatPlayerState>() : nullptr)
	{
		// put down whatever they carried
		ASatGameState* S = G();
		if (S) { for (FSatPlaced& M : S->Run.Placed) if (M.HeldBy == P->Slot + 1) M.HeldBy = 0; if (!GetWorld()->bIsTearingDown) S->News(ESatNews::Left, P->GetPlayerName(), 0.0); }
	}
	Super::Logout(C);
	CountCrew();
}

void ASatGameMode::CountCrew()
{
	ASatGameState* S = G();
	if (!S) return;
	S->Run.Crew = (uint8)FMath::Clamp(GetNumPlayers(), 1, SatMaxPlayers);
	S->Refresh();
}

FString ASatGameMode::Who(const APlayerController* C) const { return C && C->PlayerState ? C->PlayerState->GetPlayerName() : FString(TEXT("Somebody")); }

void ASatGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	Save();
	Super::EndPlay(Reason);
}

void ASatGameMode::Save()
{
	const ASatGameState* S = G();
	if (SaveSlot < 0 || bTest || !S) return;
	World.Run = S->Run;
	World.Meta = S->Meta;
	World.Name = S->WorldName;
	World.Stamp = FDateTime::UtcNow().ToUnixTimestamp();
	// between two runs the next one is what counts
	if (S->Nova.bActive) FSatRules::BeginRun(World.Run, World.Meta, FMath::Min<int32>(S->Nova.Sector + (S->Nova.bWhopper ? 1 : 0), SatNumSectors - 1));
	SatSave::Store(SaveSlot, World);
	LastSave = GetWorld()->GetTimeSeconds();
}

// ---------------------------------------------------------------- books

void ASatGameMode::AddLoot(const FSatPurse& P) { G()->Run.Purse.Add(P); G()->Run.Earned.Add(P); }

void ASatGameMode::AddMass(double M)
{
	ASatGameState* S = G();
	if (M <= 0.0) return;
	Progress(ESatContractKind::GainMass, (float)(100.0 * M / FMath::Max(S->Run.Mass, 1.0)));
	const int32 Was = S->Run.Tier();
	S->Run.Mass += M;
	S->Run.BestMass = FMath::Max(S->Run.BestMass, S->Run.Mass);
	const int32 NewRank = FSatData::RankOf(S->Run.Mass);
	if (NewRank > Rank) { Rank = NewRank; S->News(ESatNews::Rank, FSatData::Ranks()[Rank].Name, S->Run.Mass); }
	if (S->Run.Tier() != Was) S->Refresh();
	if (!bToldWhopper && FSatRules::WhopperReady(S->Run)) { bToldWhopper = true; S->News(ESatNews::WhopperNear, FSatData::Sector(S->Run.Sector).WhopperName, 0.0); }
}

void ASatGameMode::AddCrater(const FVector& Dir, float Size, int32 Class)
{
	ASatGameState* S = G();
	const double Now = S->Now();
	S->Craters.RemoveAll([Now](const FSatCrater& C) { return Now - C.Time > 620.0; });
	// a new hole swallows older ones inside it
	const double R = S->Radius();
	S->Craters.RemoveAll([&](const FSatCrater& C) { return SatMath::Angle(FVector(C.Dir).GetSafeNormal(), Dir) * R < Size * 0.55 && C.Size <= Size * 1.1f; });
	while (S->Craters.Num() >= 40) S->Craters.RemoveAt(0);
	FSatCrater C;
	C.Dir = Dir;
	C.Size = Size;
	C.Class = (uint8)Class;
	C.Time = Now;
	S->Craters.Add(C);
	S->RefreshTerrain();
}

void ASatGameMode::Feat(int32 i)
{
	ASatGameState* S = G();
	if (i < 0 || i >= SatNumFeats || (S->Meta.Feats >> i & 1u)) return;
	S->Meta.Feats |= 1u << i;
	S->Meta.Pearls += FSatData::Feat(i).Pearls;
	S->News(ESatNews::Feat, FSatData::Feat(i).Name, FSatData::Feat(i).Pearls);
	S->Refresh();
}

void ASatGameMode::CheckFeats()
{
	const ASatGameState* S = G();
	const FSatMeta& M = S->Meta;
	if (M.TotalFull >= 50) Feat(Feats::Full50);
	if (M.TotalCatches >= 1000) Feat(Feats::Rush);
	if (M.TotalCatches >= 20000) Feat(Feats::Spring);
	if (M.TotalContracts >= 25) Feat(Feats::Contractor);
	if (M.TotalSquashed >= 25) Feat(Feats::Suzette);
	if (FSatRules::UsedPlots(S->Run) >= 6) Feat(Feats::Industry);
	if (S->Run.Moons.Num() >= 3) Feat(Feats::DanceCard);
	int32 Whole = 0, Found = 0;
	for (int32 c = 0; c < SatNumConstellations; ++c) if (S->Run.Complete(c)) ++Whole;
	if (Whole > 0) Feat(Feats::Astronomer);
	if (Whole == SatNumConstellations) Feat(Feats::Atlas);
	for (int32 i = 0; i < SatNumSpecies; ++i) if (M.CaughtTotal(i) > 0) ++Found;
	if (Found * 2 >= SatNumSpecies) Feat(Feats::Collector);
	if (Found == SatNumSpecies) Feat(Feats::Completionist);
}

void ASatGameMode::Tell(ASatPawn* To, const FString& Text)
{
	if (To) if (ASatPlayerController* C = Cast<ASatPlayerController>(To->GetController())) C->ClientNote(Text);
}

// ---------------------------------------------------------------- catching

void ASatGameMode::Book(const FSatBody& B)
{
	ASatGameState* S = G();
	const FSatSpeciesDef& Def = FSatData::Species(B.Species);
	const int32 Index = B.Species * SatNumVariants + B.Variant;
	const bool bFirst = S->Meta.CaughtTotal(B.Species) == 0, bFirstKind = S->Meta.Caught[Index] == 0;
	const int32 Before = S->Meta.Stars(B.Species);
	if (S->Meta.Caught[Index] < 65535) ++S->Meta.Caught[Index];
	++S->Meta.TotalCatches;
	++S->Run.Catches;
	S->Meta.HeaviestCatch = FMath::Max(S->Meta.HeaviestCatch, FSatRules::Worth(S->Run, B.Species, (ESatVariant)B.Variant, B.Tier, B.Roll).Mass * (B.Is(SatBody::Giant) ? FSatRules::GiantWorth : 1.0));
	if (bFirst || (bFirstKind && B.Variant)) S->News(ESatNews::Discovery, FSatRules::BodyName(B.Species, (ESatVariant)B.Variant, B.Tier), B.Species + 100.0 * B.Variant);
	if (bFirst || bFirstKind || Before != S->Meta.Stars(B.Species)) bDirty = true;
	Progress(ESatContractKind::CatchAny, 1.f);
	Progress(ESatContractKind::CatchClass, 1.f, (int32)Def.Class);
	if (B.Variant) { Progress(ESatContractKind::Golden, 1.f); Feat(B.Variant == (uint8)ESatVariant::Cosmic ? Feats::Cosmic : Feats::Gold); }
	if (bFirst)
	{
		if (FCString::Strcmp(Def.Id, TEXT("boot")) == 0) Feat(Feats::Boot);
		if (FCString::Strcmp(Def.Id, TEXT("teapot")) == 0) Feat(Feats::Teapot);
	}
}

void ASatGameMode::OnHit(int32 Slot, bool bCrit) { if (bCrit) Progress(ESatContractKind::Criticals, 1.f); }

void ASatGameMode::OnSlam(FSatSlam& Slam, const TArray<FSatBody, TInlineAllocator<64>>& Got)
{
	ASatGameState* S = G();
	FSatHaul& H = Slam.Haul;
	FSatCatch& C = Slam.Card;
	ASatPlayerState* P = S->PlayerInSlot(Slam.Slot);
	const FSatStats& St = P ? P->Stats() : S->Stats;
	const bool bTorn = H.Grade == ESatGrade::Torn, bFull = H.Grade >= ESatGrade::Full;
	int32 All = 0, Most = 0;
	for (int32 i = 0; i < SatNumClasses; ++i) { All += C.Kinds[i]; if (C.Kinds[i] > C.Kinds[Most]) Most = i; }

	// one good haul after the other
	if (!bTorn && All >= 2)
	{
		S->Streak = FMath::Min((float)St[ESatStat::StreakMax], S->Streak + (float)St[ESatStat::StreakGain] * (bFull ? 1.f : 0.5f));
		S->StreakEnd = S->Now() + 25.0;
	}
	H.Streak = bTorn ? 0.0 : S->Streak;
	const FSatReward R = FSatRules::Reward(S->Run, St, H);
#if !UE_BUILD_SHIPPING
	{
		const double Scale = SatScale::Income(FMath::Max(0.0, S->Run.Decade()));
		++Probe.Hauls; Probe.Things += H.Things; Probe.Line += H.Line; Probe.Torn += bTorn; Probe.Full += bFull;
		Probe.Raw += FMath::Loge(FMath::Max(1e-6, H.Mass * R.Mul / S->Run.Mass));
		Probe.Pay += FMath::Loge(FMath::Max(1e-6, R.Loot.Sum() / Scale));
		Probe.Loot += R.Loot.Sum() / Scale; Probe.Mass += FMath::Loge(1.0 + R.Mass / S->Run.Mass);
	}
#endif
	AddLoot(R.Loot);
	AddMass(R.Mass);
	if (!H.bCrusher && !bTorn) AddCrater(Slam.Dir, FMath::Clamp(Slam.Radius * 1.1f, 1.2f, 9.f), Most);

	bool bNew = false;
	for (const FSatBody& B : Got) { bNew |= S->Meta.CaughtTotal(B.Species) == 0; Book(B); }
	++S->Run.Hauls;
	++S->Meta.TotalHauls;
	if (bFull) ++S->Meta.TotalFull;
	if (P) { P->Catches += All; if (bFull) ++P->Fulls; if (!bTorn) P->Best = FMath::Max(P->Best, Got.Num()); }
	if (!bTorn)
	{
		S->Run.BestHaul = FMath::Max(S->Run.BestHaul, Got.Num());
		if (Got.Num() > S->Meta.BestHaul)
		{
			if (Got.Num() >= 8) S->News(ESatNews::Record, FString::Printf(TEXT("%d things at once"), Got.Num()), Got.Num());
			S->Meta.BestHaul = Got.Num();
		}
	}

	C.Mul = (float)R.Mul;
	C.Gain = R.Mass;
	C.Loot = R.Loot;
	C.Dir = Slam.Dir;
	C.Stars = (uint8)S->Meta.Stars(C.Species);
	if (bNew) C.Flags |= FSatCatch::First;
	if (H.bTogether) C.Flags |= FSatCatch::Together;
	S->Sky->MulticastCatch(C);

	if (bFull) { Progress(ESatContractKind::Full, 1.f); Feat(Feats::Full); }
	if (H.Grade == ESatGrade::Mad) Feat(Feats::Ridiculous);
	if (H.bCrusher) { Progress(ESatContractKind::Crusher, 1.f); Feat(Feats::HoleInOne); }
	if (!bTorn) { Progress(ESatContractKind::OneHaul, (float)Got.Num()); Progress(ESatContractKind::Streak, S->Streak); }
	if (S->Streak >= 20.f) Feat(Feats::Roll);
	Feat(Feats::Bite);
}

void ASatGameMode::OnKnocked(const FSatBody& B, const FVector& Dir)
{
	ASatGameState* S = G();
	ASatPlayerState* P = B.Holder ? S->PlayerInSlot(B.Holder - 1) : nullptr;
	const bool bGiant = B.Is(SatBody::Giant);
	FSatHaul H;
	ASatSky::AddTo(H, S->Run, B);
	H.Things = 1;
	H.bFrenzy = S->Frenzy();
	H.bShakes = bGiant;
	if (B.Is(SatBody::Quiet)) H.Scale = 0.6 * S->Stats[ESatStat::MachAuto];
	const FSatReward R = FSatRules::Reward(S->Run, P ? P->Stats() : S->Stats, H);
#if !UE_BUILD_SHIPPING
	++Probe.Sides; Probe.SideLoot += R.Loot.Sum() / SatScale::Income(FMath::Max(0.0, S->Run.Decade())); Probe.SideMass += FMath::Loge(1.0 + R.Mass / S->Run.Mass);
#endif
	AddLoot(R.Loot);
	AddMass(R.Mass);
	if (bGiant) AddCrater(Dir, FMath::Clamp(B.Radius * 1.05f, 1.2f, 9.f), (int32)FSatData::Species(B.Species).Class);
	Book(B);
	if (P) ++P->Catches;
	S->Sky->MulticastDrop(P ? (uint8)P->Slot : 255, (uint8)FSatData::Species(B.Species).Class, Dir, B.Radius, R.Loot);
	if (bGiant)
	{
		++S->Meta.TotalGiants;
		Progress(ESatContractKind::Giants, 1.f);
		Feat(Feats::BigGame);
		S->News(ESatNews::Giant, S->Sky->NameOf(B), R.Loot.Sum());
	}
}

void ASatGameMode::OnMoonDown(const FSatBody& B)
{
	ASatGameState* S = G();
	const FVector Dir = FVector(B.Land).GetSafeNormal();
	const int32 N = FMath::Max<int32>(1, B.Order);
	FSatHaul H;
	H.Add(FSatRules::Worth(S->Run, B.Species, (ESatVariant)B.Variant, B.Tier, B.Roll), 0.8 * N);
	H.Things = N;
	H.PerThing = S->Stats[ESatStat::PerThing];
	H.Scale = B.Until;
	const FSatReward R = FSatRules::Reward(S->Run, S->Stats, H);
	AddLoot(R.Loot);
	AddMass(R.Mass);
	AddCrater(Dir, FMath::Clamp(B.Radius * 1.15f, 1.2f, 9.f), (int32)FSatData::Species(B.Species).Class);
	FSatCatch C;
	C.Slot = 255;
	C.Species = B.Species; C.Variant = B.Variant; C.Tier = B.Tier; C.Grade = (uint8)ESatGrade::Fine; C.Flags = FSatCatch::Moon;
	C.Things = (uint8)N; C.Radius = B.Radius; C.Mul = (float)R.Mul; C.Gain = R.Mass; C.Loot = R.Loot; C.Dir = Dir; C.Stars = (uint8)S->Meta.Stars(B.Species);
	C.Kinds[(int32)FSatData::Species(B.Species).Class] = (uint8)N;
	S->Sky->MulticastCatch(C);
}

void ASatGameMode::OnMeteor(const FSatBody& B, bool bShot, const FVector& Dir)
{
	ASatGameState* S = G();
	const double Storm = S->Stats[ESatStat::Showers] > 1.01 ? 2.0 : 1.0;
	FSatHaul H;
	H.Add(FSatRules::Worth(S->Run, B.Species, (ESatVariant)B.Variant, B.Tier, 1.f));
	H.Things = 1;
	H.Scale = (bShot ? 2.0 : 0.4) * Storm;
	H.bFrenzy = S->Frenzy();
	H.bShakes = false;
	const FSatReward R = FSatRules::Reward(S->Run, S->Stats, H);
	AddLoot(R.Loot);
	AddMass(R.Mass);
	if (!bShot) AddCrater(Dir, 1.4f, 0);
	S->Sky->MulticastDrop(255, 0, Dir, 1.2f, R.Loot);
	if (S->Sky->MeteorsCaught >= 10 && S->IsEvent(ESatEvent::Shower)) Feat(Feats::Weather);
}

void ASatGameMode::OnBomb(int32 Slot)
{
	++G()->Meta.TotalBombs;
	Progress(ESatContractKind::Bombs, 1.f);
}

void ASatGameMode::OnConkers(int32 A, int32 B)
{
	ASatGameState* S = G();
	const ASatPlayerState* Pa = S->PlayerInSlot(A), *Pb = S->PlayerInSlot(B);
	S->News(ESatNews::Conkers, FString::Printf(TEXT("%s and %s"), Pa ? *Pa->GetPlayerName() : TEXT("Somebody"), Pb ? *Pb->GetPlayerName() : TEXT("somebody")), 0.0);
	Progress(ESatContractKind::Conkers, 1.f);
	Feat(Feats::Conkers);
}

void ASatGameMode::OnSnap(ASatPawn* By)
{
	ASatGameState* S = G();
	++S->Run.Snaps;
	if (S->Streak >= 4.f) S->News(ESatNews::StreakLost, TEXT(""), S->Streak);
	S->Streak = FMath::FloorToFloat(S->Streak * 0.5f);
}

void ASatGameMode::OnGolden(int32 BodyId, ESatVariant V)
{
	// a sky full of gold needs no announcements
	if (G()->Now() < GoldTold + (V == ESatVariant::Cosmic ? 40.0 : 25.0) || (V != ESatVariant::Cosmic && G()->Stats[ESatStat::Luck] > 0.03)) return;
	GoldTold = G()->Now();
	if (G()->bPlaying && G()->HasActorBegunPlay()) G()->News(ESatNews::Golden, V == ESatVariant::Cosmic ? TEXT("Something Cosmic is drifting past") : TEXT("Something golden is drifting past"), BodyId);
}

void ASatGameMode::OnMoored(ASatPawn* By, const FSatMoon& M, const FString& Name)
{
	ASatGameState* S = G();
	S->News(ESatNews::Moon, FString::Printf(TEXT("%s: %s"), *Name, *FSatRules::MoonText(M, S->Stats)), M.Slot);
	const bool bFirst = S->Meta.CaughtTotal(M.Species) == 0;
	const int32 Index = M.Species * SatNumVariants + M.Variant;
	if (S->Meta.Caught[Index] < 65535) ++S->Meta.Caught[Index];
	if (bFirst) S->News(ESatNews::Discovery, Name, M.Species + 100.0 * M.Variant);
	Feat(Feats::Moonlight);
	CheckFeats();
	S->Refresh();
}

// ---------------------------------------------------------------- Whopper and supernova

void ASatGameMode::OnAnchor(const FVector& Dir)
{
	ASatGameState* S = G();
	const FSatPurse P = FSatRules::TypicalHaul(S->Run, S->Stats) * 1.5;
	AddLoot(P);
	S->Sky->MulticastDrop(255, 0, Dir, 6.f, P);
	S->AddFever(0.12);
}

void ASatGameMode::OnWhopper(ESatNews What)
{
	ASatGameState* S = G();
	S->News(What, FSatData::Sector(S->Run.Sector).WhopperName, 0.0);
	if (What == ESatNews::WhopperGone) { ++S->Run.WhopperTries; WhopperAgain = S->Now() + 20.0; }
}

void ASatGameMode::OnWhopperLanded()
{
	ASatGameState* S = G();
	switch (S->Run.Sector)
	{
	case 0: Feat(Feats::Halley); break;
	case 2: Feat(Feats::Pluto); break;
	case 3: Feat(Feats::Mars); break;
	case 4: Feat(Feats::Saturn); S->Meta.Hats |= 1u << (SatNumHats - 1); break;
	default: break;
	}
	StartNova(true);
}

void ASatGameMode::StartNova(bool bWhopper)
{
	ASatGameState* S = G();
	if (S->Nova.bActive) return;
	FSatNova N;
	N.bActive = true;
	N.Sector = S->Run.Sector;
	N.bWhopper = bWhopper;
	N.bFirst = bWhopper && S->Meta.WhopperCount(S->Run.Sector) == 0;
	N.Mass = S->Run.Mass + (bWhopper ? FSatData::Sector(S->Run.Sector).WhopperMass : 0.0);
	N.Seconds = S->Run.Seconds;
	N.Catches = S->Run.Catches;
	N.Snaps = S->Run.Snaps;
	N.Hauls = S->Run.Hauls;
	N.BestHaul = S->Run.BestHaul;
	N.Start = S->Now();
	N.Dust = FSatRules::PayNova(S->Run, S->Meta, S->Stats, bWhopper);
	S->Nova = N;
	// what was landed stays stuck in the ground until everything goes
	S->Sky->Clear(bWhopper);
	S->Event = 0;
	S->Fever = 0.f;
	S->FrenzyEnd = -100.0;
	S->Refresh();
	Save();
}

void ASatGameMode::ChooseSector(int32 Next)
{
	ASatGameState* S = G();
	if (!S->Nova.bActive || Next < 0 || Next >= SatNumSectors || !S->Meta.SectorOpen(Next)) return;
	FSatRules::BeginRun(S->Run, S->Meta, Next);
	S->Run.Crew = (uint8)FMath::Clamp(GetNumPlayers(), 1, SatMaxPlayers);
	S->Craters.Reset();
	S->WorldSeed = Rng.RandRange(1, 1 << 28);
	World.WorldSeed = S->WorldSeed;
	S->Nova = FSatNova();
	S->Streak = 0.f;
	S->Event = 0;
	S->OverdriveEnd = 0.0;
	S->Fever = 0.f;
	S->FrenzyEnd = -100.0;
	Rank = FSatData::RankOf(S->Run.Mass);
	bToldWhopper = false;
	NextEvent = S->Now() + 130.0;
	NextContract = S->Now() + 30.0;
	S->Refresh();
	S->SnapRadius();
	S->Sky->Clear();
	S->Sky->Fill();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (ASatPlayerController* C = Cast<ASatPlayerController>(It->Get()))
		{
			const ASatPlayerState* P = C->GetPlayerState<ASatPlayerState>();
			C->ClientPutAt(SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(20.0 + (P ? P->Slot : 0) * 26.0, FVector(0, 0, 1)), 7.4 / S->Radius()));
		}
	Save();
}

void ASatGameMode::CallWhopper(ASatPlayerController* By)
{
	ASatGameState* S = G();
	if (S->Nova.bActive || !FSatRules::WhopperReady(S->Run)) return;
	if (S->Now() < WhopperAgain) { By->ClientNote(TEXT("It is still sulking. Give it a moment")); return; }
	if (S->Sky->StartWhopper()) S->News(ESatNews::WhopperNear, FString::Printf(TEXT("%s has heard you"), FSatData::Sector(S->Run.Sector).WhopperName), 1.0);
}

// ---------------------------------------------------------------- shopping

void ASatGameMode::BuyUpgrade(ASatPlayerController* By, ESatUpgrade U, int32 N)
{
	ASatGameState* S = G();
	if (N == 0) N = FMath::Max(1, FSatRules::UpgradeAffordable(S->Run, U));
	if (!FSatRules::BuyUpgrade(S->Run, U, N)) return;
	S->Refresh();
	S->News(ESatNews::Bought, FString::Printf(TEXT("%s %d"), FSatData::Upgrade(U).Name, S->Run.Level(U)), (int32)U + (S->Run.Level(U) / 25 > (S->Run.Level(U) - N) / 25 && U == ESatUpgrade::Rod ? 1000 : 0));
}

void ASatGameMode::BuyLevels(ASatPlayerController* By, ESatMachine M, int32 N)
{
	ASatGameState* S = G();
	if (N == 0) N = FMath::Max(1, FSatRules::MachineAffordable(S->Run, M));
	if (!FSatRules::BuyMachineLevels(S->Run, M, N)) return;
	S->Refresh();
	S->News(ESatNews::Bought, FString::Printf(TEXT("%s %d"), FSatData::Machine(M).Name, S->Run.Level(M)), 100 + (int32)M + (S->Run.Level(M) / 25 > (S->Run.Level(M) - N) / 25 ? 1000 : 0));
}

void ASatGameMode::Place(ASatPlayerController* By, ESatMachine M, const FVector& Dir, float Yaw)
{
	ASatGameState* S = G();
	if (Dir.ContainsNaN() || Dir.SizeSquared() < 0.5 || (int32)M <= 0 || (int32)M >= SatNumMachines) return;
	const bool bFirst = S->Run.Level(M) == 0;
	if (FSatRules::Place(S->Run, S->Meta, S->Stats, M, Dir.GetSafeNormal(), Yaw))
	{
		S->Refresh();
		S->News(ESatNews::Built, FString::Printf(TEXT("%s built a %s"), *Who(By), FSatData::Machine(M).Name), bFirst ? 1.0 : 0.0);
		CheckFeats();
	}
}

void ASatGameMode::Grab(ASatPlayerController* By, int32 Id)
{
	ASatGameState* S = G();
	const ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	for (FSatPlaced& M : S->Run.Placed) if (M.HeldBy == P->Slot + 1) return;
	for (FSatPlaced& M : S->Run.Placed)
		if (M.Id == Id && !M.HeldBy && M.Machine() != ESatMachine::Lighthouse) { M.HeldBy = P->Slot + 1; S->Refresh(); By->ClientGrabbed(Id); return; }
}

void ASatGameMode::SetDown(ASatPlayerController* By, int32 Id, const FVector& Dir, float Yaw)
{
	ASatGameState* S = G();
	const ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	for (FSatPlaced& M : S->Run.Placed)
		if (M.Id == Id && M.HeldBy == P->Slot + 1)
		{
			M.HeldBy = 0;
			if (!Dir.ContainsNaN() && Dir.SizeSquared() > 0.5 && FSatRules::SpotFree(S->Run, M.Machine(), Dir.GetSafeNormal(), Id, S->Radius())) { M.Dir = Dir.GetSafeNormal(); M.Yaw = Yaw; }
			S->Refresh();
			return;
		}
}

void ASatGameMode::Scrap(ASatPlayerController* By, int32 Id) { if (FSatRules::Scrap(G()->Run, Id)) G()->Refresh(); }

void ASatGameMode::BuyStar(ASatPlayerController* By, int32 Node)
{
	ASatGameState* S = G();
	if (!FSatRules::ChartOpen(S->Run, S->Meta) || !FSatRules::BuyStar(S->Run, S->Stats, Node)) return;
	S->Refresh();
	S->News(S->Run.Complete(Node / 8) ? ESatNews::Constellation : ESatNews::Star, S->Run.Complete(Node / 8) ? FSatData::Constellation(Node / 8).Name : FSatData::Star(Node).Name, Node);
	CheckFeats();
}

void ASatGameMode::Brighten(ASatPlayerController* By, int32 Con)
{
	ASatGameState* S = G();
	if (!FSatRules::Brighten(S->Run, S->Stats, Con)) return;
	S->Refresh();
	S->News(ESatNews::Star, FString::Printf(TEXT("%s shines brighter"), FSatData::Constellation(Con).Name), Con * 8 + 7);
}

void ASatGameMode::BuyPerk(ASatPlayerController* By, int32 Node)
{
	ASatGameState* S = G();
	if (!FSatRules::BuyPerk(S->Meta, Node)) return;
	S->Refresh();
	S->News(ESatNews::Star, FSatData::Perk(Node).Name, 1000.0 + Node);
}

void ASatGameMode::HangLure(ASatPlayerController* By, ESatLure L)
{
	ASatGameState* S = G();
	if (!S->Stats.Has(ESatFlag::Lures) || L == ESatLure::None || (int32)L >= SatNumLures) return;
	const FSatPurse Cost = FSatRules::LureCost(S->Run, S->Stats, L);
	if (!S->Run.Purse.Covers(Cost)) return;
	S->Run.Purse.Pay(Cost);
	const bool bMore = S->Run.Lure == (uint8)L;
	S->Run.Lure = (uint8)L;
	S->Run.LureLeft = FMath::Min((bMore ? S->Run.LureLeft : 0.f) + FSatRules::LureSeconds(S->Stats, L), 3600.f);
	S->News(ESatNews::Lure, FSatData::Lure(L).Name, (int32)L);
}

void ASatGameMode::Ability(ASatPlayerController* By)
{
	ASatGameState* S = G();
	ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	ASatPawn* Pn = Cast<ASatPawn>(By->GetPawn());
	if (!P || !Pn || S->Nova.bActive || S->Now() < P->AbilityReady) return;
	const FSatTradeDef& D = FSatData::Trade(P->TradeKind());
	P->AbilityReady = S->Now() + D.Cooldown * S->Stats[ESatStat::Cooldown];
	P->AbilityEnd = S->Now() + D.Duration;
	switch (P->TradeKind())
	{
	case ESatTrade::Engineer: S->OverdriveEnd = S->Now() + D.Duration; break;
	case ESatTrade::Magpie: S->Sky->Hoover(Pn); break;
	case ESatTrade::Stargazer: S->Sky->Wish(Pn->Place()); break;
	default: break;
	}
	S->News(ESatNews::Trade, FString::Printf(TEXT("%s: %s"), *P->GetPlayerName(), D.Ability), P->Slot);
}

void ASatGameMode::SetTrade(ASatPlayerController* By, ESatTrade T)
{
	ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	if (!P || (int32)T >= SatNumTrades || P->TradeKind() == T) return;
	P->Trade = (uint8)T;
	P->AbilityEnd = 0.0;
	P->AbilityReady = FMath::Max(P->AbilityReady, G()->Now() + 8.0);
}

void ASatGameMode::SetHat(ASatPlayerController* By, int32 Hat)
{
	ASatGameState* S = G();
	ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	if (!P || Hat < 0 || Hat >= SatNumHats) return;
	if (!(S->Meta.Hats >> Hat & 1u))
	{
		const int32 Cost = FSatData::Hat(Hat).Pearls;
		if (Cost <= 0 || S->Meta.Pearls < Cost) return;
		S->Meta.Pearls -= Cost;
		S->Meta.Hats |= 1u << Hat;
		S->News(ESatNews::Unlock, FSatData::Hat(Hat).Name, 0.0);
	}
	P->Hat = (uint8)Hat;
}

void ASatGameMode::PatSheep(ASatPlayerController* By, int32 Which)
{
	ASatGameState* S = G();
	if (!S->Stats.Has(ESatFlag::Sheep) || Which < 0 || Which > 8) return;
	double& Ready = SheepReady.FindOrAdd(Which, 0.0);
	if (S->Now() < Ready) return;
	Ready = S->Now() + 45.0;
	FSatPurse P = FSatRules::TypicalHaul(S->Run, S->Stats) * 0.25;
	for (int32 i = 0; i < SatNumRes; ++i) { P.V[i] += S->Stats.Rate[i] * 6.0; if (S->Run.Earned.V[i] <= 0.0) P.V[i] = 0.0; }
	AddLoot(P);
	S->News(ESatNews::Sheep, Who(By), Which);
	if (++SheepPats >= 50) Feat(Feats::Shepherd);
}

void ASatGameMode::Squashed(ASatPlayerController* By)
{
	ASatGameState* S = G();
	ASatPlayerState* P = By->GetPlayerState<ASatPlayerState>();
	if (!P) return;
	++P->Squashed;
	++S->Meta.TotalSquashed;
	S->News(ESatNews::Squash, P->GetPlayerName(), P->Slot);
	Feat(Feats::Pancake);
	CheckFeats();
}

// ---------------------------------------------------------------- contracts and events

void ASatGameMode::Progress(ESatContractKind Kind, float Amount, int32 Param)
{
	ASatGameState* S = G();
	for (int32 i = S->Run.Contracts.Num() - 1; i >= 0; --i)
	{
		FSatContract& C = S->Run.Contracts[i];
		if (C.Kind != (uint8)Kind || (Kind == ESatContractKind::CatchClass && Param != C.Param)) continue;
		C.Have = Kind == ESatContractKind::Streak || Kind == ESatContractKind::OneHaul ? FMath::Max(C.Have, Amount) : C.Have + Amount;
		if (C.Have + 1e-3f < C.Need) continue;
		const FSatPurse Pay = FSatRules::ContractPay(S->Run, S->Stats, C);
		AddLoot(Pay);
		S->Meta.Pearls += C.Pearls;
		++S->Meta.TotalContracts;
		S->News(ESatNews::ContractDone, FString::Printf(TEXT("%s|%d|%d"), *FSatRules::ContractText(C), C.PayRes, C.Pearls), Pay.V[C.PayRes]);
		S->Run.Contracts.RemoveAt(i);
		NextContract = FMath::Max(NextContract, S->Now() + 8.0);
		CheckFeats();
	}
}

void ASatGameMode::DropContracts() { G()->Run.Contracts.Reset(); }

void ASatGameMode::SwapContract(ASatPlayerController* By, int32 Serial)
{
	ASatGameState* S = G();
	const int32 N = S->Run.Contracts.RemoveAll([Serial](const FSatContract& C) { return C.Serial == Serial; });
	if (N) NextContract = FMath::Max(NextContract, S->Now() + 25.0);
}

void ASatGameMode::TickContracts(float Dt)
{
	ASatGameState* S = G();
	if (!S->Stats.Has(ESatFlag::Contracts) || S->Now() < NextContract) return;
	NextContract = S->Now() + 60.0;
	if (S->Run.Contracts.Num() >= 3) return;
	FSatContract C = FSatRules::NewContract(S->Run, S->Stats, S->Crew(), Rng);
	C.Serial = ContractSerial++;
	S->Run.Contracts.Add(C);
	S->News(ESatNews::ContractNew, FSatRules::ContractText(C), C.Serial);
}

void ASatGameMode::StartEvent(ESatEvent E)
{
	ASatGameState* S = G();
	S->Event = (uint8)E;
	S->EventStart = S->Now() + (E == ESatEvent::Shower ? 3.0 : 0.0);
	double Long = 28.0;
	const TCHAR* Text = TEXT("Meteor shower! Swing at them before they land");
	switch (E)
	{
	case ESatEvent::Migration: Long = 15.0; Text = TEXT("A migration! Great flocks are passing over"); break;
	case ESatEvent::Junk: Long = 15.0; Text = TEXT("Junk field! Half of it goes off when you hit it"); break;
	case ESatEvent::Golden: Long = 14.0; Text = TEXT("Golden shoals! Every single one of them"); break;
	case ESatEvent::Comet: Long = 20.0; Text = TEXT("Comet rush! They are fast, and worth five"); break;
	default: S->Sky->MeteorsCaught = 0; break;
	}
	S->EventEnd = S->EventStart + Long;
	if (E != ESatEvent::Shower) S->Sky->StartEvent(E);
	S->News(ESatNews::Event, Text, (int32)E);
}

void ASatGameMode::TickEvents(float Dt)
{
	ASatGameState* S = G();
	const double Now = S->Now();
	const bool bWhop = S->Sky->Whopper.Phase != ESatWhop::None;
	if (S->Event)
	{
		if (Now > S->EventEnd || bWhop)
		{
			if (S->IsEvent(ESatEvent::Shower)) S->News(ESatNews::ShowerEnd, TEXT(""), S->Sky->MeteorsCaught);
			S->Event = 0;
			NextEvent = Now + Rng.FRandRange(105.f, 150.f) / (S->Stats[ESatStat::Showers] * (S->Run.Sector == 3 ? 1.6 : 1.0));
		}
		else if (S->IsEvent(ESatEvent::Shower) && Now > S->EventStart && Now > NextMeteor)
		{
			NextMeteor = Now + 0.55 / FMath::Pow((double)S->Crew(), 0.6);
			const ASatPawn* P = S->PawnInSlot(Rng.RandRange(0, SatMaxPlayers - 1));
			if (!P) P = S->PawnInSlot(0);
			if (P) S->Sky->DropMeteor(P->Place(), 24.f, false);
		}
	}
	else if (Now > NextEvent && !bWhop && S->Run.BestMass > 1800.0)
	{
		// never the same thing twice in a row
		TArray<ESatEvent, TInlineAllocator<6>> Pool = { ESatEvent::Shower, ESatEvent::Junk, ESatEvent::Comet };
		if (FSatRules::ClassSeen(S->Run, S->Meta, (int32)ESatClass::Life)) { Pool.Add(ESatEvent::Migration); Pool.Add(ESatEvent::Migration); }
		if (S->Run.BestMass > 6000.0) Pool.Add(ESatEvent::Golden);
		Pool.RemoveAll([this](ESatEvent E) { return E == LastEvent; });
		LastEvent = Pool[Rng.RandRange(0, Pool.Num() - 1)];
		StartEvent(LastEvent);
	}
}

void ASatGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	ASatGameState* S = G();
	if (!S || !S->bPlaying || S->Nova.bActive) return;
	S->Run.Seconds += Dt;
	S->Meta.Seconds += Dt;
	FSatPurse P;
	for (int32 i = 0; i < SatNumRes; ++i) P.V[i] = S->LiveRate.V[i] * Dt;
	AddLoot(P);
#if !UE_BUILD_SHIPPING
	Probe.Idle += P.Sum() / SatScale::Income(FMath::Max(0.0, S->Run.Decade()));
#endif
	AddMass(S->LiveMassRate * Dt);
	if (S->Run.Lure)
	{
		S->Run.LureLeft -= Dt;
		if (S->Run.LureLeft <= 0.f) { S->Run.Lure = 0; S->Run.LureLeft = 0.f; }
	}
	if (S->Stats.Has(ESatFlag::Interest)) for (FSatMoon& M : S->Run.Moons) M.Interest += Dt / 60.f;
	if (S->Now() > S->StreakEnd && S->Streak > 0.f) S->Streak = FMath::Max(0.f, S->Streak - Dt * 1.0f);
	TickContracts(Dt);
	TickEvents(Dt);
	// new pages in the almanac count from now on
	FeatWait -= Dt;
	if (FeatWait <= 0.f) { FeatWait = 0.5f; CheckFeats(); if (bDirty) { bDirty = false; S->Refresh(); } }
	if (GetWorld()->GetTimeSeconds() - LastSave > 30.0) Save();
}
