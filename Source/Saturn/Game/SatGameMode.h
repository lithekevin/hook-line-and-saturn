// The referee. Only exists on the host: pays rewards, runs events, keeps the save file.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatRules.h"
#include "Core/SatSave.h"
#include "Game/SatGameState.h"
#include "GameFramework/GameModeBase.h"
#include "SatGameMode.generated.h"

class ASatPawn;
class ASatPlayerController;
struct FSatBody;
struct FSatSlam;

/** Has to match between host and guests */
#define SAT_NET_VERSION TEXT("2")

UCLASS()
class SATURN_API ASatGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ASatGameMode();
	virtual void InitGame(const FString& Map, const FString& Options, FString& Error) override;
#if !UE_BUILD_SHIPPING
	/** For the balance: what earned how much since the last look (loot in units of the price scale, mass in powers of e) */
	struct FProbe { int32 Hauls = 0, Sides = 0, Full = 0, Torn = 0; double Things = 0, Line = 0, Raw = 0, Pay = 0, Loot = 0, Mass = 0, SideLoot = 0, SideMass = 0, Since = 0, Grew = 0, Idle = 0; };
	FProbe Probe;
#endif
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& Id, FString& Error) override;
	virtual FString InitNewPlayer(APlayerController* C, const FUniqueNetIdRepl& Id, const FString& Options, const FString& Portal) override;
	virtual void PostLogin(APlayerController* C) override;
	virtual void Logout(AController* C) override;
	virtual void InitGameState() override;
	virtual void StartPlay() override;
	virtual void Tick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void RestartPlayer(AController* C) override;

	// ---- from the sky
	/** Writes one thing into the almanac and everything else that counts */
	void Book(const FSatBody& B);
	void OnHit(int32 Slot, bool bCrit);
	void OnSlam(FSatSlam& Slam, const TArray<FSatBody, TInlineAllocator<64>>& Got);
	/** Came down by itself: blown loose, shot by an autocaster, dropped by a drone, or too big for any line */
	void OnKnocked(const FSatBody& B, const FVector& Dir);
	void OnMoonDown(const FSatBody& B);
	void OnMeteor(const FSatBody& B, bool bShot, const FVector& Dir);
	void OnBomb(int32 Slot);
	void OnConkers(int32 A, int32 B);
	void OnSnap(ASatPawn* By);
	void OnGolden(int32 BodyId, ESatVariant V);
	void OnMoored(ASatPawn* By, const FSatMoon& M, const FString& Name);
	void OnAnchor(const FVector& Dir);
	void OnWhopper(ESatNews What);
	void OnWhopperLanded();
	void Tell(ASatPawn* Who, const FString& Text);

	// ---- from players
	void BuyUpgrade(ASatPlayerController* By, ESatUpgrade U, int32 N);
	void BuyLevels(ASatPlayerController* By, ESatMachine M, int32 N);
	void Place(ASatPlayerController* By, ESatMachine M, const FVector& Dir, float Yaw);
	void Grab(ASatPlayerController* By, int32 Id);
	void SetDown(ASatPlayerController* By, int32 Id, const FVector& Dir, float Yaw);
	void Scrap(ASatPlayerController* By, int32 Id);
	void BuyStar(ASatPlayerController* By, int32 Node);
	void Brighten(ASatPlayerController* By, int32 Con);
	void BuyPerk(ASatPlayerController* By, int32 Node);
	void HangLure(ASatPlayerController* By, ESatLure L);
	void CallWhopper(ASatPlayerController* By);
	void Ability(ASatPlayerController* By);
	void SetTrade(ASatPlayerController* By, ESatTrade T);
	void SetHat(ASatPlayerController* By, int32 Hat);
	void PatSheep(ASatPlayerController* By, int32 Which);
	void SwapContract(ASatPlayerController* By, int32 Serial);
	void Squashed(ASatPlayerController* By);
	void StartNova(bool bWhopper);
	void ChooseSector(int32 Next);

	void Save();
	void Feat(int32 i);
	void StartEvent(ESatEvent E);
	void DropContracts();
	FSatWorldFile World;
	int32 SaveSlot = -1;
	bool bTest = false;

private:
	ASatGameState* G() const { return GetGameState<ASatGameState>(); }
	void AddLoot(const FSatPurse& P);
	void AddMass(double M);
	void AddCrater(const FVector& Dir, float Size, int32 Class);
	void Progress(ESatContractKind Kind, float Amount, int32 Param = -1);
	void TickContracts(float Dt);
	void TickEvents(float Dt);
	void CountCrew();
	void CheckFeats();
	FString Who(const APlayerController* C) const;
	double LastSave = 0.0, NextEvent = 150.0, NextContract = 20.0, NextMeteor = 0.0, GoldTold = -100.0;
	ESatEvent LastEvent = ESatEvent::None;
	float FeatWait = 0.f;
	bool bDirty = false;
	int32 Rank = 0;
	int32 ContractSerial = 1;
	double FinalNova = 0.0;
	double WhopperAgain = 0.0;
	bool bToldWhopper = false;
	TMap<int32, double> SheepReady;
	int32 SheepPats = 0;
	FRandomStream Rng;
};
