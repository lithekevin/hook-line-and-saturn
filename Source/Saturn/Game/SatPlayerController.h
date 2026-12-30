// One person at a keyboard: reads the controls, opens panels, passes wishes on to the host.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatSettings.h"
#include "Core/SatTypes.h"
#include "GameFramework/PlayerController.h"
#include "SatPlayerController.generated.h"

class ASatGameState;
class ASatPawn;
class SSatRoot;
class FSatBot;

/** Things a player can ask the host for. A is what, B is how many. */
UENUM()
enum class ESatAsk : uint8 { Upgrade, Machine, Star, Brighten, Perk, Lure, Scrap, Whopper, Trade, Hat, Ability, Contract, Nova, Sector, DropMoon, Kick };

UCLASS()
class SATURN_API ASatPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	ASatPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float Dt) override;
	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& Reason) override;
	virtual void ClientWasKicked_Implementation(const FText& Reason) override { ClientReturnToMainMenuWithTextReason_Implementation(Reason); }
	/** Where the host put us before our angler had arrived here, zero when there is nothing to do */
	FVector Berth = FVector::ZeroVector;

	ASatPawn* Angler() const;
	ASatGameState* State() const;

	// ---- on this machine
	/** A short line of text only this player sees */
	void Note(const FString& Text);
	/** 0 workshop, see ESatPanel */
	void OpenPanel(int32 Which);
	void Ask(ESatAsk What, int32 A = 0, int32 B = 0);
	void BeginBuild(ESatMachine M);
	void PatSheep(int32 Which);
	void Say(const FString& Text);
	/** Back to the title screen */
	void Leave();
	bool UsingPad() const { return bPad; }
	void RefreshCursor(bool bForce = false);
	TSharedPtr<SSatRoot> Ui;
	TSharedPtr<FSatBot> Bot;
	/** Buys one level of an upgrade without opening anything */
	void Buy(int32 Which);
	/** For the strip on the HUD: what the gamepad points at, and what was just refused */
	int32 BuyPick = 0;
	double Refused[SatNumUpgrades] = {};
	/** Frames of the last heave, for the HUD: 1 on the beat, 0.25 off, fades out */
	float HeaveShown = 0.f;
	bool bHeaveGood = false;

	// ---- from the host
	UFUNCTION(Client, Reliable) void ClientNote(const FString& Text);
	UFUNCTION(Client, Reliable) void ClientPutAt(FVector_NetQuantizeNormal Dir);
	UFUNCTION(Client, Reliable) void ClientAway(double Seconds, const FSatPurse& Got, double Mass);
	UFUNCTION(Client, Reliable) void ClientGrabbed(int32 Id);
	UFUNCTION(Client, Reliable) void ClientSaid(int32 Slot, const FString& Name, const FString& Text);

	// ---- to the host
	UFUNCTION(Server, Reliable) void ServerAsk(ESatAsk What, int32 A, int32 B);
	UFUNCTION(Server, Reliable) void ServerGrab(int32 Id);
	UFUNCTION(Server, Reliable) void ServerSetDown(int32 Id, FVector_NetQuantizeNormal Dir, float Yaw);
	UFUNCTION(Server, Reliable) void ServerPlace(uint8 Kind, FVector_NetQuantizeNormal Dir, float Yaw);
	UFUNCTION(Server, Reliable) void ServerSheep(int32 Which);
	UFUNCTION(Server, Reliable) void ServerSay(const FString& Text);
	UFUNCTION(Server, Reliable) void ServerHeave(bool bGood);
	void NoteSquashed();

private:
	void Read(float Dt, ASatPawn* P);
	void PadCursor(float Dt);
	bool bPadHeld = false;
	bool Down(ESatKey K) const;
	bool Hit(ESatKey K) const;
	bool bPad = false;
	bool bBackground = false;
	bool bCursor = false;
	double LastHeave = -10.0;
	double LastSay = -10.0;
	double LastNote = -10.0;
	FString LastNoteText;
	float SheepWait = 0.f;
	int32 BuyKey = -1;
	float BuyWait = 0.f;
	void ReadBuying(float Dt);
};
