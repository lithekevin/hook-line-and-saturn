// Hosting and joining. Friends come in with a code over Steam, or with an address on the local network.
// Steam is only switched on when somebody asks for it: playing alone never touches it.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/LocalPlayer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "SatOnline.generated.h"

class FSocket;
class UNetDriver;

enum class ESatLink : uint8 { Solo, Direct, Steam };

/** An open planet on the local network */
struct FSatLanGame
{
	FString World, Host, Address;
	int32 Players = 1;
	int32 Sector = 0;
	double Mass = 0.0;
};

/** Tells the host who is coming: the name typed in the game, never the one of the Windows account */
UCLASS()
class SATURN_API USatLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()
public:
	virtual FString GetNickname() const override;
	virtual FString GetGameLoginOptions() const override;
};

UCLASS()
class SATURN_API USatOnline : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()
public:
	static USatOnline* Get(const UObject* Context);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ---- every frame
	virtual void Tick(float Dt) override;
	virtual ETickableTickType GetTickableTickType() const override { return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USatOnline, STATGROUP_Tickables); }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }

	// ---- starting and leaving
	/** Lands on a saved planet, or makes a new one in an empty slot */
	void Play(int32 Slot, const FString& Name, ESatLink Link);
	/** Lets friends land on the planet that is being played right now */
	bool OpenNow(ESatLink To);
	/** A join code or an address */
	void Join(const FString& Where);
	/** Back to the title screen. A host takes everybody along. */
	void Leave(const FString& Why);
	bool Busy() const { return bConnecting; }
	FString BusyText() const;
	void Cancel();
	/** Something to say to whoever is playing. Empty after it was read once. */
	FString TakeNotice();
	/** Why the last game ended or joining went wrong, for the title screen. It outlives the map that it happened on. */
	const FString& TitleNotice() const { return Farewell; }
	/** Seconds it has been on the title screen */
	float TitleNoticeAge() const { return FarewellAge; }
	/** What was typed when joining went wrong, so it does not have to be typed again */
	FString TakeFailedJoin();

	// ---- while hosting
	bool IsOpen() const;
	bool ViaSteam() const { return Link == ESatLink::Steam; }
	/** What friends have to type */
	FString JoinText() const { return MyJoinText; }

	// ---- the local network
	void FindLan();
	bool Searching() const { return SearchLeft > 0.f; }
	/** False when it is time to look again */
	bool Searched() const { return SearchAge < 5.f; }
	const TArray<FSatLanGame>& Lan() const { return Found; }

	// ---- Steam
	/** Once, while the program starts: keeps the engine from switching Steam on by itself */
	static void HoldSteam();
	/** Steam is running, so codes can work */
	bool SteamReady() const;

	/** The host's Steam number in eight letters and digits, with a check against typing mistakes */
	static FString CodeOf(uint64 SteamId);
	static bool ReadCode(const FString& Text, uint64& SteamId);

private:
	bool SteamOn(FString& Why);
	void UseSteam(bool bOn);
	void OnNetworkFailure(UWorld* W, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void OnTravelFailure(UWorld* W, ETravelFailure::Type Type, const FString& Error);
	void OnMapLoaded(UWorld* W);
	void Announce(UWorld* W);
	void SendQuery();
	void ReadAnswers();
	void AnswerQueries();
	void CloseSockets();
	FString MyAddress() const;

	ESatLink Link = ESatLink::Solo;
	bool bSteam = false;
	mutable bool bSteamSeen = false;
	mutable double SteamLooked = -100.0;
	bool bConnecting = false;
	double ConnectStart = 0.0;
	FString JoiningTo, FailedJoin, Notice, MyJoinText;
	FString Farewell;
	float FarewellAge = 0.f;
	void Tell(const FString& Text) { Farewell = Text; FarewellAge = 0.f; }

	FSocket* Asker = nullptr;
	FSocket* Answerer = nullptr;
	double AnswererTried = -100.0;
	float SearchLeft = 0.f, SearchAge = 1000.f, NextQuery = 0.f;
	TArray<FSatLanGame> Found;
	TArray<uint8> Buffer;
	FDelegateHandle NetFail, TravelFail, MapLoaded;
};
