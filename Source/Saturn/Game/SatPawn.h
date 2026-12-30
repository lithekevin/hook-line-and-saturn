// An angler. Walks on any round thing, throws a harpoon at everything else and swings what it catches like a wrecking ball.
// The owner's machine decides where the angler is, where the haul is and what it runs into; the server decides what comes
// loose and what that is worth.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatTypes.h"
#include "Game/SatSky.h"
#include "GameFramework/Pawn.h"
#include "SatPawn.generated.h"

class ASatGameState;
class ASatPlayerState;
class ASatSky;
class UStaticMeshComponent;
struct FMinimalViewInfo;
struct FSatBody;

namespace SatFlag
{
	constexpr uint8 Ground = 1, Jet = 2, Flat = 4, Zip = 8, Carry = 16, Wade = 64, Swing = 128;
}

/** Where an angler is, sent about 30 times a second. */
USTRUCT()
struct FSatMove
{
	GENERATED_BODY()
	UPROPERTY() double Time = 0.0;
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector(0, 0, 1);
	UPROPERTY() FVector_NetQuantizeNormal Aim = FVector(1, 0, 0);
	UPROPERTY() FVector_NetQuantize Vel = FVector::ZeroVector;     // cm/s
	UPROPERTY() float Height = 0.f;                                 // metres above the ground
	UPROPERTY() uint8 On = 0;                                       // 0 planet, moon slot + 1
	UPROPERTY() uint8 Flags = 0;
	UPROPERTY() uint8 Emote = 0;
	UPROPERTY() uint8 Strain = 0;                                   // how close the line is to tearing
	UPROPERTY() FVector_NetQuantize Ball = FVector::ZeroVector;    // cm: the haul, while there is one
};

UENUM()
enum class ESatHook : uint8 { None, Flying, Swing, Zip };

/** What the others see of somebody's line. */
USTRUCT()
struct FSatLine
{
	GENERATED_BODY()
	UPROPERTY() ESatHook State = ESatHook::None;
	UPROPERTY() int32 Body = 0;
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	UPROPERTY() double Time = 0.0;
};

/** What the player wants, filled in by the controller (or the test bot) every frame. */
struct FSatInput
{
	FVector2D Move = FVector2D::ZeroVector;     // right, forward
	FVector2D Look = FVector2D::ZeroVector;     // degrees
	bool bJump = false, bJumpHit = false;
	bool bReel = false, bReelHit = false;
	bool bCut = false;
	bool bMoor = false;
	bool bUse = false;
	bool bPing = false;
	int32 Emote = 0;
	float Turn = 0.f;                            // turning a machine
};

UENUM()
enum class ESatTool : uint8 { Rod, Place, Carry };

UCLASS()
class SATURN_API ASatPawn : public APawn
{
	GENERATED_BODY()
public:
	ASatPawn();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// ---- replicated
	UPROPERTY(ReplicatedUsing = OnRep_Move) FSatMove Move;
	UPROPERTY(ReplicatedUsing = OnRep_Line) FSatLine Line;
	UFUNCTION() void OnRep_Move();
	UFUNCTION() void OnRep_Line();

	UFUNCTION(Server, Unreliable) void ServerMove(const FSatMove& M);
	UFUNCTION(Server, Reliable) void ServerCast(FVector_NetQuantize10 At);
	UFUNCTION(Server, Reliable) void ServerCastDone();
	/** The harpoon is out there: from now on there is something to swing */
	UFUNCTION(Server, Reliable) void ServerSwing();
	UFUNCTION(Server, Reliable) void ServerHits(const TArray<FSatHit>& Hits);
	UFUNCTION(Server, Reliable) void ServerDrop(FVector_NetQuantizeNormal At, uint8 Whip, uint8 Why);
	UFUNCTION(Server, Reliable) void ServerBoomerang(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	UFUNCTION(NetMulticast, Unreliable) void MulticastBoomerang(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	UFUNCTION(Server, Reliable) void ServerZip(FVector_NetQuantize10 At, uint8 OnMoon);
	UFUNCTION(Server, Reliable) void ServerMoor();
	UFUNCTION(Server, Reliable) void ServerYank(ASatPawn* Friend, FVector_NetQuantize Push);
	UFUNCTION(Server, Reliable) void ServerSquashed();
	UFUNCTION(Server, Reliable) void ServerPing(int32 BodyId, FVector_NetQuantizeNormal PingDir);
	UFUNCTION(Client, Reliable) void ClientLaunch(FVector_NetQuantize Push);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPing(int32 BodyId, FVector_NetQuantizeNormal PingDir);

	// ---- the angler, as drawn on this machine
	FSatInput Input;
	FVector Dir = FVector(0, 0, 1);             // from the middle of whatever we stand on
	FVector Fwd = FVector(1, 0, 0);             // level view direction
	float Pitch = 12.f;                          // degrees
	double Height = 0.0;                         // metres
	FVector Vel = FVector::ZeroVector;           // m/s
	uint8 On = 0;
	uint8 Flags = SatFlag::Ground;
	uint8 Emote = 0;
	double EmoteStart = 0.0;

	/** Metres from the middle of the planet to the soles of the boots */
	FVector Feet() const;
	FVector FeetCm() const { return Feet() * SatM; }
	/** Where on the planet this angler is, or what lies below them while they ride a moon: a direction from its middle. Dir is only "up". */
	FVector Place() const { return On ? Feet().GetSafeNormal(UE_SMALL_NUMBER, Dir) : Dir; }
	FVector HeadCm() const { return FeetCm() + Dir * 125.0; }
	FVector AimDir() const;
	FVector RodTip() const;
	/** End of the little robot's rod, once there is one */
	FVector DeckhandTip() const { return DeckTip; }
	bool IsMine() const { return IsLocallyControlled(); }
	int32 Slot() const;
	ASatPlayerState* Player() const;
	void Launch(const FVector& Push);
	void Flatten();
	void PlaceAt(const FVector& InDir, float Yaw = 0.f);
	/** Where the angler of this seat lands, on a planet of that radius */
	static FVector Berth(int32 InSlot, double R) { return SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(20.0 + InSlot * 26.0, FVector(0, 0, 1)), 7.4 / R); }
	bool IsFlat() const { return FlatLeft > 0.f; }

	// ---- the haul, on every machine
	FVector Ball = FVector::ZeroVector;          // metres
	FVector BallVel = FVector::ZeroVector;       // metres per second
	FQuat BallTurn = FQuat::Identity;
	float BallRadius = 0.5f;                     // metres, set by the sky from what hangs on it
	float BallKick = 0.f;                        // a pulse when something sticks
	int32 Things = 0;                            // set by the sky
	bool bMagnetic = false;
	float Strain = 0.f;                          // 0..1, the line tears at 1
	/** There is something to swing. The server hears about it in order with the hits. */
	bool bLine = false;
	bool HasLine() const { return IsMine() || HasAuthority() ? bLine : (Flags & SatFlag::Swing) != 0; }
	void ForgetHaul();
	/** Things that burst instead of taking room, and what they add to the chain. For the owner's gauge. */
	UPROPERTY(Replicated) uint8 BankThings = 0;
	UPROPERTY(Replicated) float BankExtra = 0.f;

	// ---- fishing, on the owner's machine
	enum class EFish : uint8 { Idle, Flying, Swing, Zipping, Back };
	EFish Fish = EFish::Idle;
	int32 LockId = 0;                            // what the crosshair has found
	bool bLockFar = false;
	uint8 MoonAhead = 0;                         // slot + 1 of a moon that a click would pull us up to
	double RodeAt = -100.0;                      // when we last got onto one
	float JetFuel = 1.f;
	double LastSnap = -10.0, LastCrack = -10.0;
	double LastHit = -10.0;
	int32 Combo = 0;                             // hits in a row
	float Depth = 26.f;                          // metres from the eye to the haul
	double SwingStart = 0.0;
	bool bSafeUsed = false;
	/** How hard the haul would hit right now */
	float ForceNow() const;
	/** How far the line goes, in metres. It grows with the planet, because everything drifts past further out. */
	double LineReach() const;
	float BoomWait = 0.f;                        // until the boomerang can be thrown again
	static constexpr float BoomRest = 4.0f;
	bool bBoomOut = false;
	FVector BoomAt = FVector::ZeroVector;        // cm
	/** Where the haul would come down if it were let go now */
	FVector DropDir() const;
	/** The second hook of the Bolas, metres */
	FVector BolasAt() const;

	// ---- building and carrying
	ESatTool Tool = ESatTool::Rod;
	ESatMachine PlaceKind = ESatMachine::Drill;
	int32 CarryId = 0;
	float PlaceYaw = 0.f;
	FVector PlaceDir = FVector(0, 0, 1);
	bool bPlaceOk = false;
	float PlaceBonus = 1.f;
	FString PlaceWhy;
	void StartPlacing(ESatMachine M);
	void StartCarry(int32 Id);
	void StopTool();

	// ---- server side
	double LastYank = 0.0;

	/** What the crosshair points at on the ground, metres from the planet's middle. False when it is sky. */
	bool AimGround(FVector& OutDir, double MaxDist, double* OutFar = nullptr) const;
	float Zoom = 1.f;
	/** On the way to the big one, in a high arc around the planet */
	bool Gathering() const { return Fish == EFish::Zipping && Arc > 0.0; }
	static float FieldOfView;
	/** Where this angler stood and looked when the supernova began */
	FVector ShotDir = FVector(0, 0, 1), ShotFwd = FVector(1, 0, 0);
	bool bShot = false, bWasFar = false;
	FVector CameraLocation = FVector::ZeroVector;

private:
	void Walk(float Dt);
	void Obstacles(double& R);
	void TickLock();
	void TickFishing(float Dt);
	void TickTools(float Dt);
	void Throw();
	void Fly(float Dt);
	void BeginSwing();
	void Swing(float Dt);
	void SendHits();
	void TurnBall(float Dt);
	void TickBoomerang(float Dt);
	/** Everything between two looks at the haul from the eye that it runs into */
	void Sweep(const FVector& From, const FVector& To, double Radius, float Force, uint8 How);
	void Knock(FSatBody& B, float Force, uint8 How, const FVector& Way);
	void LetGo(ESatDrop Why, float Whip = 0.f);
	void StartZip(const FVector& AtCm, uint8 OnMoon);
	void ZipToMoon(int32 Slot);
	/** Off the moon and head first down to the planet */
	void DiveHome();
	/** The big one hangs over another part of the planet: up and over there, everybody is needed */
	void Gather();
	friend class USatScript;
	void HookBack(bool bTell);
	void Interpolate();
	void SendMove(float Dt);
	void Pose(float Dt);
	void DrawLine(float Dt);
	void Transfer(uint8 NewOn);
	FVector Centre(uint8 Which) const;          // metres
	/** Where to stand on a moon: right on top, or side by side with whoever is up there already */
	FVector Seat(uint8 Which) const;
	double GroundAt(uint8 Which, const FVector& D) const;
	bool TurnPose(float Dt);
	/** Adrift after the supernova, somewhere beside the camera */
	bool Adrift(FVector& Foot, FQuat& Q) const;

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> Squash;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Torso;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Eyes;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Arms[2];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Legs[2];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rod;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RodReel;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hook;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Deckhand;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Second;      // the other hook of the Bolas
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Boomer;
	FVector DeckTip = FVector::ZeroVector, DeckDir = FVector::ZeroVector;

	TArray<FSatMove> Past;
	float SendLeft = 0.f;
	float FlatLeft = 0.f, FlatView = 0.f, SquashSpring = 1.f, SquashSpeed = 0.f;
	float Coyote = 0.f;
	float StepPhase = 0.f;
	float LandDip = 0.f;
	float CastSwing = 0.f;
	float ReelSpin = 0.f;
	float Blink = 3.f;
	float Idle = 4.f;
	float RodLift = 0.f;
	FVector HookPos = FVector::ZeroVector, HookVel = FVector::ZeroVector;
	float HookFlown = 0.f, BackLeft = 0.f, FlyLeft = 0.f;
	int32 HookTarget = 0;
	bool bGroundCast = false, bAimed = false, bWaitUp = false, bBoomAsked = false;
	uint8 Told = 0;                              // best grade announced in this swing
	TArray<FSatHit> Pending;
	float HitStop = 0.f, MagnetWait = 0.f, GroundTime = 0.f, UpTime = 0.f;
	FVector BoomFrom = FVector::ZeroVector, BoomWay = FVector::ZeroVector;
	double BoomT0 = -100.0;
	FVector BallView = FVector::ZeroVector;      // others: where it was drawn last
	FVector ZipAt = FVector::ZeroVector;         // cm, relative to the moon if ZipMoon
	uint8 ZipMoon = 0, MoonCast = 0;
	FVector ZipWay = FVector::ZeroVector, MoonWas = FVector::ZeroVector;
	float ZipLeft = 0.f;
	double Arc = 0.0, ArcFrom = 0.0;             // flying over to the big one: radians to go and metres from the middle of the planet, both at the start
	bool bMet = false;                           // has heard that something big is coming
	FQuat RodQ = FQuat::Identity;
	FVector RodHand = FVector::ZeroVector;
	uint8 WornHat = 255, WornColour = 255;
	int32 EyesShown = -1;
	FVector CamUp = FVector(0, 0, 1);
	float CamHigh = 0.f, Rush = 0.f;
	double LineSeen = 0.0;
	int32 StepNo = 0;
};
