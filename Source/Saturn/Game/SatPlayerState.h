// One angler: name, colour, trade, hat and personal tallies.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"
#include "GameFramework/PlayerState.h"
#include "SatPlayerState.generated.h"

UCLASS()
class SATURN_API ASatPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	ASatPlayerState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void CopyProperties(APlayerState* To) override;

	UPROPERTY(Replicated) uint8 Slot = 255;
	UPROPERTY(Replicated) uint8 Trade = 0;
	UPROPERTY(Replicated) uint8 Hat = 0;
	UPROPERTY(Replicated) double AbilityReady = 0.0;
	UPROPERTY(Replicated) double AbilityEnd = 0.0;
	UPROPERTY(Replicated) int32 Catches = 0;
	UPROPERTY(Replicated) int32 Fulls = 0;       // full lines or better
	UPROPERTY(Replicated) int32 Best = 0;        // most things in one haul
	UPROPERTY(Replicated) int32 Squashed = 0;

	ESatTrade TradeKind() const { return (ESatTrade)FMath::Min<int32>(Trade, SatNumTrades - 1); }
	bool AbilityOn(double Now) const { return Now < AbilityEnd; }
	/** What this player's own upgrades and trade come to */
	const FSatStats& Stats() const;
	FColor Colour() const { return SlotColour(Slot); }
	static FColor SlotColour(int32 Slot);
};
