#include "Game/SatPlayerState.h"

#include "Game/SatGameState.h"
#include "Net/UnrealNetwork.h"

ASatPlayerState::ASatPlayerState()
{
	SetNetUpdateFrequency(8.f);
	SetMinNetUpdateFrequency(4.f);
}

void ASatPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatPlayerState, Slot);
	DOREPLIFETIME(ASatPlayerState, Trade);
	DOREPLIFETIME(ASatPlayerState, Hat);
	DOREPLIFETIME(ASatPlayerState, AbilityReady);
	DOREPLIFETIME(ASatPlayerState, AbilityEnd);
	DOREPLIFETIME(ASatPlayerState, Catches);
	DOREPLIFETIME(ASatPlayerState, Fulls);
	DOREPLIFETIME(ASatPlayerState, Best);
	DOREPLIFETIME(ASatPlayerState, Squashed);
}

void ASatPlayerState::CopyProperties(APlayerState* To)
{
	Super::CopyProperties(To);
	if (ASatPlayerState* P = Cast<ASatPlayerState>(To))
	{
		P->Trade = Trade; P->Hat = Hat; P->Catches = Catches; P->Fulls = Fulls; P->Best = Best; P->Squashed = Squashed;
	}
}

const FSatStats& ASatPlayerState::Stats() const
{
	static const FSatStats Nothing{};
	const ASatGameState* G = ASatGameState::Get(this);
	return G ? G->StatsFor(TradeKind()) : Nothing;
}

FColor ASatPlayerState::SlotColour(int32 Slot)
{
	switch (Slot)
	{
	case 0: return FColor(0xE8, 0x53, 0x3F);   // coral
	case 1: return FColor(0x2F, 0xA8, 0x9C);   // sea
	case 2: return FColor(0xF0, 0xB4, 0x29);   // mustard
	case 3: return FColor(0xA8, 0x78, 0xD8);   // violet
	default: return FColor(0xC8, 0xC8, 0xD0);
	}
}
