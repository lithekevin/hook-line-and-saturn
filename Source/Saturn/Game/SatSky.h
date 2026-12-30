// Everything that drifts past: catches, meteors, moons and the Whopper. The server simulates, everybody draws.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatMath.h"
#include "Core/SatRules.h"
#include "GameFramework/Actor.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "SatSky.generated.h"

class ASatGameState;
class ASatPawn;
class UStaticMeshComponent;

UENUM()
enum class ESatBodyState : uint8 { Free, Held, Falling };

namespace SatBody
{
	constexpr uint16 Marked = 1, Meteor = 2, Anchor = 4, FromP0 = 8, Debris = 16, Moon = 32, Giant = 64, Comet = 128, Bomb = 256, Knocked = 512, Torn = 1024, Quiet = 2048;
}

USTRUCT()
struct FSatBody : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY() int32 Id = 0;
	UPROPERTY() uint32 Seed = 0;
	UPROPERTY() uint32 Flock = 0;                        // things with the same number drift past together
	UPROPERTY() uint8 Species = 0;                       // anchor number for Whopper anchors
	UPROPERTY() uint8 Variant = 0;
	UPROPERTY() uint8 Tier = 0;
	UPROPERTY() ESatBodyState State = ESatBodyState::Free;
	UPROPERTY() uint16 Bits = 0;
	UPROPERTY() uint8 Holder = 0;                        // slot + 1: on whose line it hangs, or who brought it down
	UPROPERTY() uint8 Order = 0;                         // place in the haul
	UPROPERTY() float Roll = 1.f;
	UPROPERTY() float Radius = 1.f;                      // metres, decided when it appears
	UPROPERTY() float Hp = 1.f;                          // 1 untouched, 0 comes loose
	UPROPERTY() double T0 = 0.0;                         // when this state began
	UPROPERTY() FVector_NetQuantize10 P0 = FVector::ZeroVector;   // cm: where this state began
	UPROPERTY() FVector_NetQuantizeNormal Land = FVector(0, 0, 1); // where it comes down, or the point its course passes over
	UPROPERTY() FVector_NetQuantize10 Off = FVector::ZeroVector;   // cm: place in the shoal (along, across, up)
	UPROPERTY() float Dur = 0.f;                         // fall time, or height of the course in metres
	UPROPERTY() double Until = 0.0;                      // free ones drift off then

	// ---- local
	FVector View = FVector::ZeroVector;                  // cm
	double Heft = 1.0;
	int32 WorthSerial = -1;
	float Shown = 0.f;
	bool bBoomed = false, bWhistled = false;
	float SeenHp = 1.f;                                  // what the effects have already shown
	double HitAt = -10.0;                                // last knock of ours, so that one swing hits once
	float Glint = 0.f;                                   // lights up when it is hit
	double StuckAt = -10.0;                              // flew onto a haul then
	FVector StuckFrom = FVector::ZeroVector;             // cm
	double PredAt = -10.0;                               // the owner of the line does not wait for the host
	FVector Nudge = FVector::ZeroVector;                 // cm: knocked about, springs back
	UPROPERTY(NotReplicated) TObjectPtr<UStaticMeshComponent> Mesh;
	bool Is(uint16 B) const { return (Bits & B) != 0; }
};

USTRUCT()
struct FSatBodies : public FFastArraySerializer
{
	GENERATED_BODY()
	UPROPERTY() TArray<FSatBody> Items;
	bool NetDeltaSerialize(FNetDeltaSerializeInfo& P) { return FFastArraySerializer::FastArrayDeltaSerialize<FSatBody, FSatBodies>(Items, P, *this); }
	void PreReplicatedRemove(const TArrayView<int32>& Gone, int32 Size);
	UPROPERTY(NotReplicated) TObjectPtr<class ASatSky> Owner;
};
template <> struct TStructOpsTypeTraits<FSatBodies> : public TStructOpsTypeTraitsBase2<FSatBodies> { enum { WithNetDeltaSerializer = true }; };

UENUM()
enum class ESatWhop : uint8 { None, Coming, Fight, Heave, Falling, Leaving };

USTRUCT()
struct FSatWhopper
{
	GENERATED_BODY()
	UPROPERTY() ESatWhop Phase = ESatWhop::None;
	UPROPERTY() double T0 = 0.0;                         // start of the phase
	UPROPERTY() double Ends = 0.0;                       // when it gets bored
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector(0, 0, 1);
	UPROPERTY() float Near = 0.f;                        // 0 far, 1 about to touch
	UPROPERTY() uint8 Anchors = 0;
	UPROPERTY() uint8 Left = 0;
	UPROPERTY() float Turn = 0.f;                        // how far the posts had turned at TurnT, and how fast they go round since
	UPROPERTY() float Spin = 0.05f;
	UPROPERTY() double TurnT = 0.0;
	UPROPERTY() float Heave = 0.f;                       // 0..1
};

/** What came out of a slam: for the card, the chunks and the numbers on everybody's screen. */
USTRUCT()
struct FSatCatch
{
	GENERATED_BODY()
	enum { Bowl = 1, Frenzy = 2, First = 4, Together = 8, Giant = 16, Moon = 32, Meteor = 64 };
	UPROPERTY() uint8 Slot = 0;
	UPROPERTY() uint8 Species = 0;                       // the best thing in it
	UPROPERTY() uint8 Variant = 0;
	UPROPERTY() uint8 Tier = 0;
	UPROPERTY() uint8 Grade = 0;
	UPROPERTY() uint8 Things = 0;
	UPROPERTY() uint8 Line = 0;
	UPROPERTY() uint8 Flags = 0;
	UPROPERTY() uint8 Kinds[6] = { 0, 0, 0, 0, 0, 0 };   // how many of each class
	UPROPERTY() float Whip = 0.f;
	UPROPERTY() float Mul = 1.f;
	UPROPERTY() float Radius = 1.f;
	UPROPERTY() double Gain = 0.0;
	UPROPERTY() FSatPurse Loot;
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector(0, 0, 1);
	UPROPERTY() uint8 Stars = 0;                         // almanac stars of the best thing afterwards
};
DECLARE_MULTICAST_DELEGATE_OneParam(FSatCatchEvent, const FSatCatch&);

/** One knock, sent by whoever swings. */
USTRUCT()
struct FSatHit
{
	GENERATED_BODY()
	enum { Ball, Harpoon, Magnet, Boomerang, Bolas };
	UPROPERTY() int32 Id = 0;
	UPROPERTY() uint8 How = 0;
	UPROPERTY() uint8 Force = 100;                       // hundredths
	UPROPERTY() FVector_NetQuantizeNormal Way = FVector(0, 0, 1);
};

/** A haul on its way down. Server only. */
struct FSatSlam
{
	int32 Slot = 0;
	double At = 0.0;
	FVector Dir = FVector(0, 0, 1);
	FSatHaul Haul;
	FSatCatch Card;
	TArray<int32> Ids;
	float Radius = 1.f;
};

/** What a player has on the line. Server only, except for the numbers in FSatMove. */
struct FSatLoad
{
	FSatHaul Bank;                                       // things that burst instead of sticking
	int32 Things = 0;
	uint8 Kinds[6] = { 0, 0, 0, 0, 0, 0 };
	int32 Hits = 0;
	int32 Last = 0;                                      // the latest thing on it
	uint8 Species = 0, Variant = 0, Tier = 0;            // the latest that burst
	float Torn = 0.f;
	double Since = 0.0;
};

enum class ESatDrop : uint8 { LetGo, Whip, Torn, Lost };

UCLASS()
class SATURN_API ASatSky : public AActor
{
	GENERATED_BODY()
public:
	ASatSky();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void PostInitializeComponents() override;
	static ASatSky* Get(const UObject* Context);

	UPROPERTY(Replicated) FSatBodies Bodies;
	UPROPERTY(ReplicatedUsing = OnRep_Whopper) FSatWhopper Whopper;
	UFUNCTION() void OnRep_Whopper(const FSatWhopper& Old);

	// ---- reading, on every machine
	FSatBody* Find(int32 Id);
	const FSatBody* Find(int32 Id) const { return const_cast<ASatSky*>(this)->Find(Id); }
	FVector Where(const FSatBody& B, double T) const;      // metres
	double HeftOf(const FSatBody& B) const;
	/** Swing power of a player right now, abilities included */
	double PowerOf(int32 Slot) const;
	int32 LineOf(int32 Slot) const;
	ESatKind KindOf(const FSatBody& B) const { return B.Is(SatBody::Bomb) ? ESatKind::Bomb : FSatData::Species(B.Species).Kind == ESatKind::Bomb ? ESatKind::Magnetic : FSatData::Species(B.Species).Kind; }
	/** Whether something can be hit at all right now */
	bool Target(const FSatBody& B, double Now) const;
	/** Share of its health one knock takes */
	double DamageOf(const FSatBody& B, int32 Slot, float Force, int32 Things) const;
	/** Whether it ends up on the line when it comes loose */
	bool Sticks(const FSatBody& B) const;
	FString NameOf(const FSatBody& B) const;
	FLinearColor ColourOf(const FSatBody& B) const;
	FVector MoonAt(int32 Slot, double T) const;            // metres
	float MoonRadius(int32 Slot) const;
	const FSatMoon* MoonIn(int32 Slot) const;
	FVector WhopperAt(double T) const;                     // metres
	float WhopperRadius() const;
	double AltitudeOf(const FSatBody& B) const;
	/** Everything on somebody's line, in order */
	void Held(int32 Slot, TArray<FSatBody*, TInlineAllocator<64>>& Out);
	/** Where something hangs in a haul, metres from its middle, before the haul turns */
	static FVector Seat(int32 Order, double CubesBefore, double Own);

	FSatCatchEvent OnCatch;
	UFUNCTION(NetMulticast, Reliable) void MulticastCatch(const FSatCatch& C);
	/** Something small came down by itself */
	UFUNCTION(NetMulticast, Unreliable) void MulticastDrop(uint8 Slot, uint8 Class, FVector_NetQuantizeNormal Dir, float Size, FSatPurse Loot);
	/** 1 a meteor bursts, 2 a post gives way, 3 the Whopper throws, 4 explosion, 5 splinters, 6 crystal, 7 conkers, 8 quake, 9 geyser */
	UFUNCTION(NetMulticast, Unreliable) void MulticastPuff(FVector_NetQuantize At, uint8 Kind, float Size);
	/** Lightning, or the shot of an autocaster, from point to point (cm) */
	UFUNCTION(NetMulticast, Unreliable) void MulticastBolt(const TArray<FVector_NetQuantize>& Points, uint8 Kind);

	// ---- server: what players do
	void Hit(ASatPawn* By, const FSatHit& H);
	void Drop(ASatPawn* By, const FVector& Dir, float Whip, ESatDrop Why);
	bool Moor(ASatPawn* By);
	/** Big Hoover: everything light around the haul jumps onto it */
	void Hoover(ASatPawn* By);
	FSatLoad Loads[4];
	/** Puts something into a haul, with everything that is special about it */
	static void AddTo(FSatHaul& H, const FSatRun& Run, const FSatBody& B, double Times = 1.0);

	// ---- server: what happens
	void Fill();
	bool DropMoon(int32 Slot, const FVector& Near);
	void Wish(const FVector& Near);
	void Mark(int32 Id);
	void DropMeteor(const FVector& Near, float Spread, bool bDebris);
	/** Knocks down everything around a place, metres. Returns how many. */
	int32 Blast(const FVector& At, double Radius, int32 Slot, double Force, int32 Except = 0);
	/** How often that happened, for the test player's report */
	int32 Blasts = 0;
	void StartEvent(ESatEvent E);
	bool StartWhopper();
	void EndWhopper(bool bWon);
	void HeaveHit(float Amount);
	void Clear(bool bKeepWhopper = false);
	/** Things from here on come from a class only, for the tests */
	int32 OnlyClass = -1;
	int32 MeteorsCaught = 0;

private:
	friend struct FSatBodies;
	friend class FSatScript;
	struct FCourse { FVector Via = FVector(0, 0, 1); double Height = 20.0; float Lead = 14.f; uint32 Seed = 1; };
	FSatBody& Add(int32 Species, ESatVariant Variant, int32 Tier, uint16 Bits);
	/** A course that crosses the view of one of the players. Front 0..1: how sure it is to pass where they look. */
	/** Head: how much of the way to its closest point is already behind it, 0..1 */
	FCourse PickCourse(const ASatPawn* Who, float Front, double Head);
	void SpawnShoal(const FSatShoal& S, const FCourse& C, double T0, ESatVariant Variant, const FVector* From = nullptr);
	void SpawnNext(double Head, float Front);
	double Pace(uint32 Seed, uint16 Bits) const;           // metres per second along its course
	double Halfway(const FSatBody& B) const;               // seconds from T0 until it is above Land
	const ASatPawn* SomePawn();
	void ServerTick(float Dt);
	void TickHauls(float Dt);
	void TickSlams();
	void TickHelpers(float Dt);
	void TickWhopper(float Dt);
	/** It has no health left: sticks, bursts or goes off */
	void Loose(ASatPawn* By, FSatBody& B, const FSatHit& H);
	/** What one ordinary hit adds to the frenzy bar */
	double FeverPart(int32 Slot) const;
	/** How much fuller the sky is for a crew than for one */
	double Crowd() const;
	/** Comes down by itself */
	void Knock(FSatBody& B, int32 Slot, const FVector* Near = nullptr, float Delay = 0.f);
	void Explode(int32 Id, int32 Slot);
	void Bolt(const FVector& From, int32 Slot, int32 Jumps);
	void Conkers();
	void Landed(FSatBody& B);
	void ViewTick(float Dt);
	void DrawBody(FSatBody& B, float Dt);
	void DrawMoons(float Dt);
	void DrawWhopper(float Dt);
	void DrawBolts(float Dt);
	void BoomHere(FSatBody& B);
	void SlamHere(const FSatCatch& C);
	void Refresh(FSatBody& B) const;
	FVector AnchorAt(int32 Index, double T) const;         // metres
	UStaticMeshComponent* TakeMesh(const FString& Name);
	void GiveMesh(UStaticMeshComponent* M);

	struct FBolt { TArray<FVector> At; float Age = 0.f; uint8 Kind = 0; };
	TArray<FBolt> Bolts;
	struct FFuse { int32 Id = 0; int32 Slot = 0; double At = 0.0; };
	TArray<FFuse> Fuses;                                   // bombs that go off in a moment
	TArray<FSatSlam> Slams;
	double LastSlam[4] = { -10, -10, -10, -10 };
	double LastConker = -10.0;
	FVector BallWas[4];
	double DroneBank = 0.0, MoonLeft = 0.0;
	int32 EventLeft = 0;
	float EventWait = 0.f;
	ESatEvent EventKind = ESatEvent::None;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Spare;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> MoonMeshes;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WhopperMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RingMesh;
	FRandomStream Rng;
	int32 NextId = 1;
	float SpawnLeft = 0.f, VolleyLeft = 6.f, SweepLeft = 0.f;
	TMap<int32, double> AutoReady;
	int32 MoonsShown[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	FQuat TurnWas[4], TurnStep[4];
	float ViewAge = 0.f;
	void HangHauls(float Dt);
	void DrawFalling(float Dt);
	void Numbers(const FVector& AtCm, const FVector& Up, const FSatPurse& Loot, float Size, int32 Most = SatNumRes);
	FSatPurse Sprinkle;                                    // small change, told in one go
	FVector SprinkleAt = FVector::ZeroVector;
	float SprinkleLeft = 0.f;
	int32 WhopperShown = -1;
};
