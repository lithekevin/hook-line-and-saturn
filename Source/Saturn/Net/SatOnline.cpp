#include "Net/SatOnline.h"

#include "Common/UdpSocketBuilder.h"
#include "Core/SatSave.h"
#include "Core/SatSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "Game/SatGameMode.h"
#include "Game/SatGameState.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Modules/ModuleManager.h"
#include "OnlineSubsystem.h"
#include "Saturn.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Test/SatScript.h"

namespace
{
	const TCHAR* const TheMap = TEXT("/Game/Sat/Maps/Space");
	constexpr int32 GamePort = 24777;
	constexpr int32 FinderPort = 24790;
	const ANSICHAR* const Query = "HLSATURN?1";
	const ANSICHAR* const Reply = "HLSATURN!1";
	constexpr float SearchTime = 1.8f;
	const FName SteamName(TEXT("Steam"));
	constexpr uint64 SteamPerson = 0x0110000100000000ull;       // what every ordinary account number starts with
	const TCHAR* const Letters = TEXT("0123456789ABCDEFGHJKMNPQRSTVWXYZ");

	/** Text from another computer: short, on one line, nothing invisible */
	FString Tidy(const FString& In, int32 Max)
	{
		FString Out;
		for (const TCHAR C : In) if (C >= 32 && C != 127 && C != TEXT('|') && Out.Len() < Max) Out.AppendChar(C);
		return Out.TrimStartAndEnd();
	}
	/** With -MULTIHOME=address the game keeps to that one network, and so does the search for planets at home */
	FIPv4Address OnlyHere()
	{
		FString A;
		FIPv4Address Out = FIPv4Address::Any;
		if (FParse::Value(FCommandLine::Get(), TEXT("MULTIHOME="), A) && !FIPv4Address::Parse(A, Out)) Out = FIPv4Address::Any;
		return Out;
	}
	/** Sits in the place of the engine's Steam service. The engine tries that one while the program starts, and "switched off" in
	    the settings file cannot be taken back later, because it keeps the first answer for good */
	class FNobody final : public IOnlineFactory
	{
	public:
		virtual IOnlineSubsystemPtr CreateSubsystem(FName) override { return nullptr; }
	};
	FNobody Nobody;
	bool bHeld = false;
	uint8 Check(uint32 V) { V ^= V >> 15; V *= 0x2C1B3C6Du; V ^= V >> 12; V *= 0x297A2D39u; V ^= V >> 15; return (uint8)V; }
}

// ---------------------------------------------------------------- who is coming

FString USatLocalPlayer::GetNickname() const { return USatSettings::Get()->NiceName(); }
FString USatLocalPlayer::GetGameLoginOptions() const { return FString::Printf(TEXT("ver=%s?trade=%d?hat=%d"), USatScript::Version.IsEmpty() ? SAT_NET_VERSION : *USatScript::Version, USatSettings::Get()->Trade, USatSettings::Get()->Hat); }

// ---------------------------------------------------------------- life

USatOnline* USatOnline::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* I = W ? W->GetGameInstance() : nullptr;
	return I ? I->GetSubsystem<USatOnline>() : nullptr;
}

void USatOnline::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		NetFail = GEngine->OnNetworkFailure().AddUObject(this, &USatOnline::OnNetworkFailure);
		TravelFail = GEngine->OnTravelFailure().AddUObject(this, &USatOnline::OnTravelFailure);
	}
	MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &USatOnline::OnMapLoaded);
}

void USatOnline::Deinitialize()
{
	if (GEngine) { GEngine->OnNetworkFailure().Remove(NetFail); GEngine->OnTravelFailure().Remove(TravelFail); }
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
	CloseSockets();
	Super::Deinitialize();
}

void USatOnline::CloseSockets()
{
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	for (FSocket** K : { &Asker, &Answerer }) if (*K) { (*K)->Close(); if (S) S->DestroySocket(*K); *K = nullptr; }
}

FString USatOnline::TakeNotice() { FString N = MoveTemp(Notice); Notice.Reset(); return N; }
FString USatOnline::TakeFailedJoin() { FString N = MoveTemp(FailedJoin); FailedJoin.Reset(); return N; }

// ---------------------------------------------------------------- Steam

bool USatOnline::SteamReady() const
{
	if (bSteam) return true;
	if (FParse::Param(FCommandLine::Get(), TEXT("nosteam"))) return false;
	const double Now = FPlatformTime::Seconds();
	if (Now - SteamLooked > 2.0) { SteamLooked = Now; bSteamSeen = FPlatformProcess::IsApplicationRunning(TEXT("steam.exe")); }
	return bSteamSeen;
}

void USatOnline::HoldSteam()
{
	FModuleManager::LoadModuleChecked<FOnlineSubsystemModule>(TEXT("OnlineSubsystem")).RegisterPlatformService(SteamName, &Nobody);
	bHeld = true;
}

bool USatOnline::SteamOn(FString& Why)
{
	if (bSteam) return true;
	if (!SteamReady()) { Why = TEXT("Steam is not running. Start it and try again."); return false; }
	// a finished build has to say by itself which game it is; Steam also takes this from a file next to the program
	int32 App = 0;
	const FString Had = FPlatformMisc::GetEnvironmentVariable(TEXT("SteamAppId"));
	if (GConfig->GetInt(TEXT("OnlineSubsystemSteam"), TEXT("SteamDevAppId"), App, GEngineIni) && App > 0 && (Had.IsEmpty() || Had == TEXT("0")))
		FPlatformMisc::SetEnvironmentVar(TEXT("SteamAppId"), *FString::FromInt(App));
	// the engine's service may take its place now, and after it the sockets, which looked for it in vain when the program started
	FModuleManager& Modules = FModuleManager::Get();
	if (IModuleInterface* Service = Modules.LoadModule(TEXT("OnlineSubsystemSteam")); Service && bHeld)
	{
		Modules.LoadModuleChecked<FOnlineSubsystemModule>(TEXT("OnlineSubsystem")).UnregisterPlatformService(SteamName);
		Service->StartupModule();
		bHeld = false;
	}
	IOnlineSubsystem* S = IOnlineSubsystem::Get(SteamName);
	if (IModuleInterface* M = S ? Modules.LoadModule(TEXT("SteamSockets")) : nullptr) M->StartupModule();
	const bool bSockets = S && ISocketSubsystem::Get(TEXT("SteamSockets")) != nullptr;
	if (!bSockets)
	{
		UE_LOG(LogSaturn, Warning, TEXT("Steam could not be switched on (service %d)"), S ? 1 : 0);
		Why = TEXT("Steam did not answer. Is somebody logged in there?");
		return false;
	}
	bSteam = true;
	UE_LOG(LogSaturn, Display, TEXT("Steam is on"));
	return true;
}

void USatOnline::UseSteam(bool bOn)
{
	if (!GEngine) return;
	for (FNetDriverDefinition& D : GEngine->NetDriverDefinitions)
		if (D.DefName == NAME_GameNetDriver)
		{
			D.DriverClassName = bOn ? FName(TEXT("/Script/SteamSockets.SteamSocketsNetDriver")) : FName(TEXT("/Script/OnlineSubsystemUtils.IpNetDriver"));
			D.DriverClassNameFallback = FName(TEXT("/Script/OnlineSubsystemUtils.IpNetDriver"));
		}
}

FString USatOnline::CodeOf(uint64 SteamId)
{
	const uint32 Who = (uint32)SteamId;
	// mixed so that two friends never have codes that look alike
	const uint64 V = (uint64)(Who * 0x9E3779B1u) << 8 | Check(Who);
	FString Out;
	for (int32 i = 7; i >= 0; --i) { Out.AppendChar(Letters[V >> (i * 5) & 31]); if (i == 4) Out.AppendChar(TEXT('-')); }
	return Out;
}

bool USatOnline::ReadCode(const FString& Text, uint64& SteamId)
{
	uint64 V = 0;
	int32 N = 0;
	for (TCHAR C : Text.ToUpper())
	{
		if (C == TEXT('-') || C == TEXT(' ')) continue;
		if (C == TEXT('O')) C = TEXT('0');
		if (C == TEXT('I') || C == TEXT('L')) C = TEXT('1');
		const TCHAR* At = FCString::Strchr(Letters, C);
		if (!At || C == 0 || ++N > 8) return false;
		V = V << 5 | (uint64)(At - Letters);
	}
	if (N != 8) return false;
	const uint32 Who = (uint32)(V >> 8) * 0x0E8B2F51u;          // undoes the multiplication above
	if (Check(Who) != (uint8)V || Who == 0) return false;
	SteamId = SteamPerson | Who;
	return true;
}

// ---------------------------------------------------------------- starting and leaving

void USatOnline::Play(int32 Slot, const FString& Name, ESatLink InLink)
{
	UWorld* W = GetWorld();
	if (!W || bConnecting) return;
	FString Why, Options;
	if (InLink == ESatLink::Steam && !SteamOn(Why)) { Tell(Why); return; }
	Farewell.Reset();

	// the name lives in the save file
	Slot = FMath::Clamp(Slot, 0, SatSave::NumSlots - 1);
	FSatWorldFile F;
	if (!SatSave::Exists(Slot) || !SatSave::Load(Slot, F))
	{
		F = FSatWorldFile();
		F.Run.Reset(0);
		F.Meta.Reset();
		F.WorldSeed = FMath::RandRange(1, 1 << 28);
	}
	F.Name = Tidy(Name, 22);
	if (F.Name.IsEmpty()) F.Name = TEXT("Little planet");
	SatSave::Clean(F);
	SatSave::Store(Slot, F);

	Link = InLink;
	UseSteam(Link == ESatLink::Steam);
	Options = FString::Printf(TEXT("world=%d"), Slot);
	if (Link != ESatLink::Solo) Options += TEXT("?listen");
	UE_LOG(LogSaturn, Display, TEXT("Landing on world %d, link %d"), Slot, (int32)Link);
	UGameplayStatics::OpenLevel(W, TheMap, true, Options);
}

bool USatOnline::OpenNow(ESatLink To)
{
	UWorld* W = GetWorld();
	if (!W || W->GetNetMode() != NM_Standalone || To == ESatLink::Solo) return false;
	FString Why;
	if (To == ESatLink::Steam && !SteamOn(Why)) { Notice = Why; return false; }
	Link = To;
	UseSteam(To == ESatLink::Steam);
	FURL Url = W->URL;
	Url.Port = GamePort;
	Url.AddOption(TEXT("listen"));
	if (!W->Listen(Url))
	{
		Link = ESatLink::Solo;
		UseSteam(false);
		if (Notice.IsEmpty()) Notice = TEXT("The planet could not be opened to friends. Another program may be using the port.");
		return false;
	}
	Announce(W);
	return true;
}

void USatOnline::Join(const FString& Where)
{
	UWorld* W = GetWorld();
	if (!W || !GEngine || bConnecting) return;
	const FString Text = Tidy(Where, 64);
	uint64 Friend = 0;
	FString Host, Why;
	if (ReadCode(Text, Friend))
	{
		if (!SteamOn(Why)) { Tell(Why); return; }
		Link = ESatLink::Steam;
		Host = FString::Printf(TEXT("steam.%llu:%d"), Friend, GamePort);
	}
	else
	{
		// only what can be part of an address
		for (const TCHAR C : Text) if (FChar::IsAlnum(C) || C == TEXT('.') || C == TEXT(':') || C == TEXT('-') || C == TEXT('_') || C == TEXT('[') || C == TEXT(']')) Host.AppendChar(C);
		if (Host.IsEmpty()) { Tell(TEXT("That is neither a join code nor an address.")); return; }
		if (!Host.Contains(TEXT(":"))) Host += FString::Printf(TEXT(":%d"), GamePort);
		Link = ESatLink::Direct;
	}
	UseSteam(Link == ESatLink::Steam);
	bConnecting = true;
	ConnectStart = FPlatformTime::Seconds();
	JoiningTo = Text;
	FailedJoin.Reset();
	Farewell.Reset();
	UE_LOG(LogSaturn, Display, TEXT("Joining, link %d"), (int32)Link);
	GEngine->SetClientTravel(W, *Host, TRAVEL_Absolute);
}

FString USatOnline::BusyText() const
{
	const FWorldContext* Wc = GEngine && GetWorld() ? GEngine->GetWorldContextFromWorld(GetWorld()) : nullptr;
	if (Wc && Wc->PendingNetGame && Wc->PendingNetGame->bSuccessfullyConnected) return TEXT("Found it. Swinging over...");
	return FString::Printf(TEXT("Throwing a line to %s..."), *JoiningTo);
}

void USatOnline::Cancel()
{
	if (!bConnecting) return;
	bConnecting = false;
	if (GEngine && GetWorld()) GEngine->CancelPending(GetWorld());
	Link = ESatLink::Solo;
	UseSteam(false);
}

void USatOnline::Leave(const FString& Why)
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (Why.IsEmpty()) Farewell.Reset(); else Tell(Why);
	if (W->GetNetMode() == NM_ListenServer)
		for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
			if (APlayerController* P = It->Get(); P && !P->IsLocalController()) P->ClientReturnToMainMenuWithTextReason(FText::FromString(TEXT("The host went home and took the planet along.")));
	bConnecting = false;
	Link = ESatLink::Solo;
	MyJoinText.Reset();
	UseSteam(false);
	UGameplayStatics::OpenLevel(W, TheMap, true, TEXT(""));
}

// ---------------------------------------------------------------- when something goes wrong

void USatOnline::OnNetworkFailure(UWorld* W, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	UE_LOG(LogSaturn, Display, TEXT("Network trouble: %s, %s"), ENetworkFailure::ToString(Type), *Error);
	// a guest who drops out is no trouble for the host
	const bool bHost = Driver && Driver->ServerConnection == nullptr && Driver->GetNetMode() != NM_Client;
	if (Type == ENetworkFailure::NetDriverListenFailure || (Type == ENetworkFailure::NetDriverCreateFailure && !bConnecting))
	{
		Tell(TEXT("The planet could not be opened to friends. Another program may be using the port."));
		Link = ESatLink::Solo;
		return;
	}
	if (bHost && !bConnecting) return;
	const bool bWas = bConnecting;
	bConnecting = false;
	if (bWas) FailedJoin = JoiningTo;
	if (!Farewell.IsEmpty()) return;
	// sentences from our own host are meant to be read
	const FString Said = Tidy(Error, 120);
	const bool bOurs = Said.EndsWith(TEXT(".")) && Said != TEXT("Host closed the connection.") && (Said.StartsWith(TEXT("This ")) || Said.StartsWith(TEXT("Nobody ")) || Said.StartsWith(TEXT("The host ")));
	if (bOurs) Tell(Said);
	else if (bWas) Tell(Link == ESatLink::Steam ? TEXT("Nobody answered. Is that planet open right now, and is the code right?") : TEXT("Nobody answered at that address. The host's firewall may be in the way."));
	else Tell(TEXT("The connection to the host is gone. The planet is safe with them."));
}

void USatOnline::OnTravelFailure(UWorld* W, ETravelFailure::Type Type, const FString& Error)
{
	UE_LOG(LogSaturn, Display, TEXT("Travel trouble: %s, %s"), ETravelFailure::ToString(Type), *Error);
	if (bConnecting) FailedJoin = JoiningTo;
	bConnecting = false;
	if (Farewell.IsEmpty()) Tell(TEXT("That did not work. Check the code or the address."));
}

void USatOnline::OnMapLoaded(UWorld* W)
{
	if (!W || W->GetGameInstance() != GetGameInstance()) return;
	if (W->GetNetMode() == NM_Client && bConnecting)
	{
		bConnecting = false;
		// remember where this was, newest first
		USatSettings* S = USatSettings::Get();
		S->Recent.RemoveAll([this](const FString& R) { return R.Equals(JoiningTo, ESearchCase::IgnoreCase); });
		S->Recent.Insert(JoiningTo, 0);
		while (S->Recent.Num() > 5) S->Recent.Pop();
		S->Store();
	}
	MyJoinText.Reset();
	if (W->GetNetMode() == NM_ListenServer) Announce(W);
	else if (W->GetNetMode() == NM_Standalone) { Link = ESatLink::Solo; UseSteam(false); }
}

/** Works out what friends have to type */
void USatOnline::Announce(UWorld* W)
{
	MyJoinText.Reset();
	if (Link == ESatLink::Steam)
	{
		const IOnlineSubsystem* S = IOnlineSubsystem::Get(SteamName);
		const IOnlineIdentityPtr Id = S ? S->GetIdentityInterface() : nullptr;
		const FUniqueNetIdPtr Me = Id.IsValid() ? Id->GetUniquePlayerId(0) : nullptr;
		const uint64 Number = Me.IsValid() ? FCString::Strtoui64(*Me->ToString(), nullptr, 10) : 0;
		if (Number) MyJoinText = CodeOf(Number);
	}
	else MyJoinText = MyAddress();
	if (ASatGameState* G = W->GetGameState<ASatGameState>()) G->JoinCode = MyJoinText;
	UE_LOG(LogSaturn, Display, TEXT("The planet is open to friends"));
}

bool USatOnline::IsOpen() const { return GetWorld() && GetWorld()->GetNetMode() == NM_ListenServer; }

// ---------------------------------------------------------------- the local network

FString USatOnline::MyAddress() const
{
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!S) return FString();
	FString Ip;
	// the adapter that leads outside. Connecting a datagram socket sends nothing, it only picks a route.
	if (FSocket* K = S->CreateSocket(NAME_DGram, TEXT("SatRoute"), FNetworkProtocolTypes::IPv4))
	{
		const TSharedRef<FInternetAddr> To = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		To->SetIp((uint32)0xC0000201u);                         // 192.0.2.1, an address that belongs to nobody
		To->SetPort(9);
		if (K->Connect(*To))
		{
			const TSharedRef<FInternetAddr> Mine = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
			K->GetAddress(*Mine);
			Ip = Mine->ToString(false);
		}
		K->Close();
		S->DestroySocket(K);
	}
	if (Ip.IsEmpty() || Ip == TEXT("0.0.0.0")) { bool bAll = false; Ip = S->GetLocalHostAddr(*GLog, bAll)->ToString(false); }
	UNetDriver* D = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
	const TSharedPtr<const FInternetAddr> At = D ? D->GetLocalAddr() : nullptr;
	const int32 Port = At.IsValid() ? At->GetPort() : GamePort;
	return Port && Port != GamePort ? FString::Printf(TEXT("%s:%d"), *Ip, Port) : Ip;
}

void USatOnline::FindLan()
{
	if (!Asker) Asker = FUdpSocketBuilder(TEXT("SatFinder")).AsNonBlocking().WithBroadcast().BoundToAddress(OnlyHere()).BoundToPort(0).Build();
	Found.Reset();
	SearchLeft = SearchTime;
	SearchAge = 0.f;
	NextQuery = 0.f;
}

void USatOnline::SendQuery()
{
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!S || !Asker) return;
	TArray<uint32> To = { 0xFFFFFFFFu, 0x7F000001u };
	// a general broadcast only leaves through one adapter, so ask every ordinary home network by itself too
	TArray<TSharedPtr<FInternetAddr>> Mine;
	S->GetLocalAdapterAddresses(Mine);
	for (const TSharedPtr<FInternetAddr>& A : Mine)
		if (A.IsValid() && A->GetProtocolType() == FNetworkProtocolTypes::IPv4) { uint32 Ip = 0; A->GetIp(Ip); if (Ip >> 24 != 127) To.AddUnique(Ip | 0xFFu); }
	for (const uint32 Ip : To)
	{
		const TSharedRef<FInternetAddr> A = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		A->SetIp(Ip);
		A->SetPort(FinderPort);
		int32 Sent = 0;
		Asker->SendTo((const uint8*)Query, FCStringAnsi::Strlen(Query), Sent, *A);
	}
}

void USatOnline::ReadAnswers()
{
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!S || !Asker) return;
	uint32 Size = 0;
	Buffer.SetNumUninitialized(1024);
	for (int32 n = 0; n < 32 && Asker->HasPendingData(Size); ++n)
	{
		const TSharedRef<FInternetAddr> From = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		int32 Got = 0;
		if (!Asker->RecvFrom(Buffer.GetData(), Buffer.Num(), Got, *From) || Got <= 0) break;
		const FUTF8ToTCHAR Conv((const ANSICHAR*)Buffer.GetData(), Got);
		TArray<FString> P;
		FString(Conv.Length(), Conv.Get()).ParseIntoArray(P, TEXT("|"), false);
		if (P.Num() != 7 || P[0] != ANSI_TO_TCHAR(Reply)) continue;
		const int32 Port = FCString::Atoi(*P[1]);
		if (Port <= 0 || Port > 65535) continue;
		FSatLanGame G;
		G.Address = Port == GamePort ? From->ToString(false) : FString::Printf(TEXT("%s:%d"), *From->ToString(false), Port);
		G.Players = FMath::Clamp(FCString::Atoi(*P[2]), 1, 4);
		G.Sector = FMath::Clamp(FCString::Atoi(*P[3]), 0, SatNumSectors - 1);
		G.Mass = FMath::Clamp(FCString::Atod(*P[4]), 1.0, 1e40);
		G.World = Tidy(P[5], 22);
		G.Host = Tidy(P[6], 18);
		// the same planet may answer from more than one adapter
		const FString Tail = FString::Printf(TEXT("%d"), Port);
		if (FSatLanGame* Old = Found.FindByPredicate([&](const FSatLanGame& O) { return O.Address == G.Address || (O.World == G.World && O.Host == G.Host && O.Address.EndsWith(Tail) == G.Address.EndsWith(Tail)); }))
		{
			if (Old->Address.StartsWith(TEXT("127."))) Old->Address = G.Address;
			Old->Players = G.Players;
			Old->Mass = G.Mass;
		}
		else if (Found.Num() < 8) Found.Add(G);
	}
}

void USatOnline::AnswerQueries()
{
	const double Now = FPlatformTime::Seconds();
	const bool bWant = IsOpen() && Link == ESatLink::Direct;
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!S) return;
	if (!bWant) { if (Answerer) { Answerer->Close(); S->DestroySocket(Answerer); Answerer = nullptr; } return; }
	if (!Answerer)
	{
		if (Now - AnswererTried < 10.0) return;
		AnswererTried = Now;
		Answerer = FUdpSocketBuilder(TEXT("SatAnswer")).AsNonBlocking().AsReusable().WithBroadcast().BoundToAddress(OnlyHere()).BoundToPort(FinderPort).Build();
		if (!Answerer) return;
	}
	uint32 Size = 0;
	Buffer.SetNumUninitialized(1024);
	for (int32 n = 0; n < 16 && Answerer->HasPendingData(Size); ++n)
	{
		const TSharedRef<FInternetAddr> From = S->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		int32 Got = 0;
		if (!Answerer->RecvFrom(Buffer.GetData(), Buffer.Num(), Got, *From)) break;
		if (Got != FCStringAnsi::Strlen(Query) || FMemory::Memcmp(Buffer.GetData(), Query, Got) != 0) continue;
		const ASatGameState* G = GetWorld()->GetGameState<ASatGameState>();
		if (!G || !G->bPlaying) continue;
		UNetDriver* D = GetWorld()->GetNetDriver();
		const TSharedPtr<const FInternetAddr> At = D ? D->GetLocalAddr() : nullptr;
		const FString T = FString::Printf(TEXT("%s|%d|%d|%d|%.6g|%s|%s"), ANSI_TO_TCHAR(Reply), At.IsValid() ? At->GetPort() : GamePort, G->Crew(), G->Run.Sector, G->Run.Mass, *Tidy(G->WorldName, 22), *Tidy(USatSettings::Get()->NiceName(), 18));
		const FTCHARToUTF8 Out(*T);
		int32 Sent = 0;
		Answerer->SendTo((const uint8*)Out.Get(), Out.Length(), Sent, *From);
	}
}

void USatOnline::Tick(float Dt)
{
	SearchAge += Dt;
	if (const ASatGameState* G = GetWorld() ? GetWorld()->GetGameState<ASatGameState>() : nullptr; G && !G->bPlaying && GetWorld()->HasBegunPlay() && !Farewell.IsEmpty() && (FarewellAge += FMath::Min(Dt, 0.1f)) > 14.f) Farewell.Reset();
	if (SearchLeft > 0.f)
	{
		SearchLeft -= Dt;
		NextQuery -= Dt;
		if (NextQuery <= 0.f) { NextQuery = 0.6f; SendQuery(); }
		ReadAnswers();
	}
	AnswerQueries();
	// a connection that never says anything at all
	if (bConnecting && FPlatformTime::Seconds() - ConnectStart > 40.0) { FailedJoin = JoiningTo; Cancel(); Tell(TEXT("Nobody answered.")); }
}
