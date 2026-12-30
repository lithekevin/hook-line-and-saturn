#include "Test/SatBot.h"

#include "Core/SatRules.h"
#include "Game/SatGameState.h"
#include "Game/SatPawn.h"
#include "Game/SatPlayerController.h"
#include "Game/SatPlayerState.h"
#include "Game/SatSky.h"
#include "Saturn.h"
#include "View/SatShot.h"
#include "View/SatMachines.h"

void FSatBot::AimAt(ASatPawn& P, const FVector& At, float Dt, float Rate, float Most)
{
	const FVector To = (At - P.CameraLocation).GetSafeNormal();
	const double WantPitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(To | P.Dir, -1.0, 1.0)));
	const FVector Flat = SatMath::Tangent(To, P.Dir);
	const FVector Right = P.Dir ^ P.Fwd;
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Flat | Right, Flat | P.Fwd));
	const double K = 1.0 - FMath::Exp(-Rate * Dt);
	FVector2D Go(Yaw * K, (WantPitch - P.Pitch) * K);
	if (Go.Size() > Most * Dt) Go *= Most * Dt / Go.Size();
	P.Input.Look = Go;
}

void FSatBot::Shop(ASatPlayerController& C, ASatPawn& P)
{
	const ASatGameState* G = C.State();
	const FSatRun& R = G->Run;
	const FSatStats& S = G->Stats;
	// stars first, they open things up
	if (FSatRules::ChartOpen(R, G->Meta))
	{
		int32 Best = -1; double BestT = 1e9;
		for (int32 i = 0; i < SatNumChart; ++i)
			if (!R.HasStar(i) && FSatRules::StarReachable(R, i) && R.Purse.Covers(FSatRules::StarCost(R, S, i)) && FSatData::Star(i).Tier < BestT) { BestT = FSatData::Star(i).Tier; Best = i; }
		if (Best >= 0) { C.Ask(ESatAsk::Star, Best); ++Bought; return; }
		for (int32 c = 0; c < SatNumConstellations; ++c)
			if (R.Complete(c) && R.Purse.Covers(FSatRules::BrightenCost(R, S, c))) { C.Ask(ESatAsk::Brighten, c); break; }
	}
	if (bFinish && FSatRules::WhopperReady(R) && G->Sky->Whopper.Phase == ESatWhop::None && FSatRules::Damage(S[ESatStat::Power] * 1.6, 1.2, 1, FSatRules::WhopperHeft(R, G->Crew())) > 0.05) { C.Ask(ESatAsk::Whopper); return; }
	for (int32 m = 1; m < SatNumMachines; ++m)
	{
		const ESatMachine M = (ESatMachine)m;
		if (!FSatRules::CanPlace(R, G->Meta, S, M) || R.CountPlaced(M) >= (M == ESatMachine::Crusher || M == ESatMachine::Autocaster ? 1 : 2)) continue;
		for (int32 t = 0; t < 40; ++t)
		{
			const FVector D = SatMath::Walk(FVector(0, 0, 1), FVector(1, 0, 0).RotateAngleAxis(FMath::FRand() * 360.0, FVector(0, 0, 1)), FMath::FRandRange(6.0, 26.0) / G->Radius());
			if (!FSatRules::SpotFree(R, M, D, 0, G->Radius())) continue;
			C.ServerPlace((uint8)M, D, FMath::FRand() * 360.f);
			++Bought;
			return;
		}
	}
	int32 Kind = -1; double Best = 1e300;
	for (int32 u = 0; u < SatNumUpgrades; ++u)
	{
		const ESatUpgrade U = (ESatUpgrade)u;
		if (!FSatRules::UpgradeUnlocked(R, U) || R.Level(U) >= FSatData::Upgrade(U).Max) continue;
		const FSatPurse Cost = FSatRules::UpgradeCost(R, U, 1);
		if (!R.Purse.Covers(Cost)) continue;
		const double V = Cost.Sum() * (U == ESatUpgrade::Rod ? 0.5 : U == ESatUpgrade::Line ? 0.5 : U == ESatUpgrade::Boots ? 6.0 : 2.0);
		if (V < Best) { Best = V; Kind = u; }
	}
	for (int32 m = 1; m < SatNumMachines; ++m)
	{
		const ESatMachine M = (ESatMachine)m;
		if (R.Level(M) <= 0) continue;
		const FSatPurse Cost = FSatRules::MachineCost(R, M, 1);
		if (R.Purse.Covers(Cost) && Cost.Sum() * 1.5 < Best) { Best = Cost.Sum() * 1.5; Kind = 100 + m; }
	}
	// rich people buy by the dozen
	int32 N = 1;
	for (const int32 Try : { 25, 10, 5 })
	{
		if (Kind < 0) break;
		if (Kind < 100 && R.Upgrades[Kind] + Try > FSatData::Upgrade((ESatUpgrade)Kind).Max) continue;
		const FSatPurse Cost = Kind >= 100 ? FSatRules::MachineCost(R, (ESatMachine)(Kind - 100), Try) : FSatRules::UpgradeCost(R, (ESatUpgrade)Kind, Try);
		if (R.Purse.Covers(Cost * 3.0)) { N = Try; break; }
	}
	if (Kind >= 100) C.Ask(ESatAsk::Machine, Kind - 100, N);
	else if (Kind >= 0) C.Ask(ESatAsk::Upgrade, Kind, N);
	if (Kind >= 0) ++Bought;
	if (S.Has(ESatFlag::Lures) && !R.Lure && FMath::FRand() < 0.2f) C.Ask(ESatAsk::Lure, FMath::RandRange(1, SatNumLures - 1));
}

void FSatBot::Between(ASatPlayerController& C)
{
	const ASatGameState* G = C.State();
	if (!bFinish || !C.IsLocalController() || !C.HasAuthority() || G->NovaAge() < SatNova::Summary + 3.0 || G->Now() < Later) return;
	Later = G->Now() + 0.5;
	int32 Best = -1;
	double Cost = 1e300;
	for (int32 i = 0; i < SatNumNebula; ++i)
		if (!G->Meta.HasPerk(i) && FSatRules::PerkReachable(G->Meta, i) && FSatData::Perk(i).Dust <= G->Meta.Stardust && FSatData::Perk(i).Dust < Cost) { Best = i; Cost = FSatData::Perk(i).Dust; }
	if (Best >= 0) { C.Ask(ESatAsk::Perk, Best); return; }
	int32 Go = 0;
	for (int32 s = 0; s < SatNumSectors; ++s) if (G->Meta.SectorOpen(s)) Go = s;
	C.Ask(ESatAsk::Sector, Go);
}

void FSatBot::Think(float Dt, ASatPlayerController& C, ASatPawn& P)
{
	Play(Dt, C, P);
	const ASatGameState* G = C.State();
	if (Roam <= 0.f || !G || G->Nova.bActive || P.IsFlat()) return;
	// many people never stand still: straight on for five seconds, now and then in another direction
	if (G->Now() >= RoamAt)
	{
		RoamAt = G->Now() + 5.0;
		bRunning = FMath::FRand() < Roam;
		if (Roam < 1.f || Heading.IsNearlyZero()) Heading = SatMath::Tangent(FMath::VRand(), P.Dir);
	}
	if (!bRunning) return;
	Heading = SatMath::Tangent(Heading, P.Dir);
	P.Input.Move = FVector2D(Heading | (P.Dir ^ P.Fwd), Heading | P.Fwd);
}

FString FSatBot::Report(const ASatPawn& P)
{
	const ASatGameState* G = ASatGameState::Get(&P);
	if (!G) return FString();
	const double N = FMath::Max(1, Looks);
	const FSatRun& R = G->Run;
	const FString Out = FString::Printf(TEXT("BOT looked %d times: gone %.1f, given up %.1f, too tough %.1f, below the horizon %.1f, out of reach %.1f, fine %.1f | reach %.0f m, room %.2f, sky %.0f, power %.2g | lure %d for %.0f s, moons %d | hook %d line %d magnet %d boots %d sack %d ballast %d | seed %d, ground %+.1f m, camera %.1f m away, idle %.0f s, chasing %.0f s, dodging %.0f s, blasts %d | on %d, rides %d"),
		Looks, Verdict[0] / N, Verdict[1] / N, Verdict[2] / N, Verdict[3] / N, Verdict[4] / N, Verdict[5] / N, P.LineReach(), G->Room(), G->Stats[ESatStat::Sky], G->Stats[ESatStat::Power] * 1.6 / FSatRules::Heft(R, FMath::Max(0.0, R.Decade())),
		(int32)R.Lure, R.LureLeft, R.Moons.Num(), R.Level(ESatUpgrade::Hook), R.Level(ESatUpgrade::Line), R.Level(ESatUpgrade::Magnet), R.Level(ESatUpgrade::Boots), R.Level(ESatUpgrade::Sack), R.Level(ESatUpgrade::Ballast),
		G->WorldSeed, G->Ground(P.Dir) - G->Radius(), FVector::Dist(P.CameraLocation, P.HeadCm()) / SatM, NoGoal, Chased, Dodged, G->Sky ? G->Sky->Blasts : 0, P.On, Rides);
	NoGoal = Chased = Dodged = 0.f;
	if (G->Sky) G->Sky->Blasts = 0;
	Looks = 0;
	FMemory::Memzero(Verdict);
	return Out;
}

bool FSatBot::Ride(float Dt, ASatPawn& P)
{
	const ASatGameState* G = ASatGameState::Get(&P);
	const double Now = G->Now();
	FSatInput& In = P.Input;
	if ((P.On > 0) != bUp)
	{
		bUp = P.On > 0;
		if (bUp) { ++Rides; RideEnd = FMath::Max(RideEnd, Now + FMath::FRandRange(15.f, 45.f)); }
		else { RideEnd = 0.0; RideNext = Now + FMath::FRandRange(60.f, 150.f); }
	}
	if (P.Fish != ASatPawn::EFish::Idle) return false;
	if (bUp)
	{
		if (Now >= RideEnd) In.bJumpHit = true;
		return Now >= RideEnd;
	}
	if (!bRide || Now < RideNext || !P.Player() || !P.Player()->Stats().Has(ESatFlag::MoonWalk) || !G->Sky) return false;
	if (Now > RideNext + 5.0) { RideNext = Now + 20.0; return false; }
	double Best = P.LineReach() * 0.95;
	FVector At = FVector::ZeroVector;
	for (const FSatMoon& M : G->Run.Moons)
	{
		const FVector X = G->Sky->MoonAt(M.Slot, Now), To = X - P.CameraLocation / SatM;
		if (To.Size() < Best && (To.GetSafeNormal() | P.Dir) > 0.2) { Best = To.Size(); At = X; }
	}
	if (At.IsZero()) return false;
	AimAt(P, At * SatM, Dt, 12.f, 400.f);
	if (P.MoonAhead) In.bReel = In.bReelHit = true;
	return true;
}

void FSatBot::Play(float Dt, ASatPlayerController& C, ASatPawn& P)
{
	const ASatGameState* G = C.State();
	const ASatSky* Sky = ASatSky::Get(&P);
	const ASatPlayerState* Me = P.Player();
	if (!G || !Sky || !Me) return;
	FSatInput& In = P.Input;
	In.Move = FVector2D::ZeroVector;
	In.bJump = In.bReel = false;
	if (G->Nova.bActive) { Between(C); return; }
	const double Now = G->Now();

	ShopLeft -= Dt;
	if (bShop && ShopLeft <= 0.f) { ShopLeft = FMath::Lerp(2.4f, 0.35f, Skill); Shop(C, P); }
	EmoteLeft -= Dt;
	if (EmoteLeft <= 0.f) { EmoteLeft = FMath::FRandRange(18.f, 40.f); In.Emote = FMath::RandRange(1, 4); }
	const bool bSwing = P.Fish == ASatPawn::EFish::Swing;
	if (Now > Me->AbilityReady && bSwing && P.Things > 0) C.Ask(ESatAsk::Ability);
	if (P.IsFlat()) { In.bJumpHit = FMath::FRand() < Dt * 6.f; return; }

	if (Sky->Whopper.Phase == ESatWhop::Heave)
	{
		const double Off = FMath::Fmod(Now - Sky->Whopper.T0 + 110.0, 1.1);
		if (Off < 0.1 && Now - LastCast > 0.6) { LastCast = Now; C.ServerHeave(FMath::FRand() < Skill); }
		return;
	}
	const double R = G->Radius(), Room = G->Room();
	auto WalkTo = [&](const FVector& D)
	{
		if (P.On) return;      // whoever rides a moon stays on top of it
		const FVector T = SatMath::Tangent(D, P.Dir);
		In.Move = FVector2D(T | (P.Dir ^ P.Fwd), T | P.Fwd);
	};
	// step out from under what is coming down
	if (P.On == 0) for (const FSatBody& B : Sky->Bodies.Items)
		if (B.State == ESatBodyState::Falling && SatMath::Angle(FVector(B.Land).GetSafeNormal(), P.Dir) * R < B.Radius + 2.5) { WalkTo(P.Dir * 2.0 - FVector(B.Land)); Dodged += Dt; break; }
	if (!bFish || Ride(Dt, P)) return;

	const int32 Line = Sky->LineOf(P.Slot());
	if (bSwing != bWasSwing)
	{
		bWasSwing = bSwing;
		Goal = 0;
		bDown = false;
		if (bSwing) { ++Hooks; const float Roll = FMath::FRand(); Greed = Roll < 0.22f * Skill ? 1.5f : Roll < 0.55f * Skill ? 1.25f : 1.f; bWhip = FMath::FRand() < Skill * 0.6f; }
		// a person watches the crash, picks up a few chunks and looks for the next shoal
		else Rest = FMath::FRandRange(0.6f, 1.4f) * FMath::Lerp(3.2f, 0.25f, FMath::Sqrt(Skill));
	}
	const float Quick = 60.f + 280.f * Skill, Rate = 2.2f + 7.3f * Skill;

	// ---- what to go for next: close to where we look, light enough, and a lot of it
	const FSatBody* B = Goal ? Sky->Find(Goal) : nullptr;
	if (!B || B->Hp <= 0.f || B->State != ESatBodyState::Free && !B->Is(SatBody::Meteor) || Now - GoalTime > (bSwing ? 1.3 : 2.5) || (bSwing && Now - B->HitAt < 0.2 && B->Hp > 0.f))
	{
		if (B && Now - GoalTime > 1.2 && B->HitAt < GoalTime) Skip.Add(Goal, Now + 3.0);
		B = nullptr;
		Goal = 0;
		GoalTime = Now;
		double Best = -1e9;
		const FVector Aim = P.AimDir(), Eye = P.CameraLocation;
		const double Reach = P.LineReach();
		++Looks;
		for (const FSatBody& X : Sky->Bodies.Items)
		{
			if (X.Shown < 0.5f || X.Hp <= 0.f || X.State == ESatBodyState::Held || !Sky->Target(X, Now) || Now - X.HitAt < 0.35) { ++Verdict[0]; continue; }
			if (const double* Until = Skip.Find(X.Id); Until && *Until > Now) { ++Verdict[1]; continue; }
			const double Hits = X.Hp / FMath::Max(1e-6, Sky->DamageOf(X, P.Slot(), 1.1f, P.Things));
			const bool bBig = X.Is(SatBody::Anchor | SatBody::Giant);
			if (Hits > (X.Is(SatBody::Anchor) ? 400.0 : bBig ? 30.0 : 5.0)) { ++Verdict[2]; continue; }
			const FVector To = (X.View - Eye).GetSafeNormal();
			if ((To | P.Dir) < (P.On ? -0.6 : 0.06)) { ++Verdict[3]; continue; }
			const double Gap = FVector::Dist(X.View, P.HeadCm()) / SatM - X.Radius;
			++Verdict[Gap > Reach * 0.97 ? 4 : 5];
			double V = -SatMath::Angle(Aim, To) * (bSwing ? 3.2 : 1.6) + X.Tier * 0.5 - FMath::Max(0.0, Hits - 1.0) * (bBig ? 0.05 : 0.5) - (Gap > Reach * 0.97 ? 2.5 : 0.0);
			V += X.Is(SatBody::Anchor) ? 20.0 : X.Is(SatBody::Bomb) ? 0.8 : X.Variant ? 2.0 : X.Is(SatBody::Comet | SatBody::Meteor) ? 0.7 : bBig ? 0.4 : 0.0;
			if (V > Best) { Best = V; Goal = X.Id; }
		}
		if (Goal) B = Sky->Find(Goal);
	}
	if (Goal != WasGoal)
	{
		WasGoal = Goal;
		React = Now + FMath::FRandRange(0.7f, 1.3f) * FMath::Lerp(0.42f, 0.f, Skill);
		Miss = FMath::VRand() * FMath::Lerp(0.05f, 0.f, Skill);
	}
	const FVector Point = B ? B->View + Miss * FVector::Dist(B->View, P.CameraLocation) : FVector::ZeroVector;

	if (bSwing)
	{
		In.bReel = true;
		const double Age = Now - P.SwingStart;
		// nobody holds a haul for so long: something is in the way, and the log should say what
		if (Age > 16.0 && Now > Moan)
		{
			Moan = Now + 4.0;
			FVector Spot;
			double Floor = 0.0;
			const bool bGround = P.AimGround(Spot, 1000.0, &Floor);
			const FVector Up = P.Ball.GetSafeNormal();
			UE_LOG(LogSaturn, Display, TEXT("SCRIPT STUCK %d for %.0f s: things %d of %d greed %.2f whip %d down %d strain %.2f moons %d of %d | pitch %.0f want %.0f | ground %d at %.0f m, depth %.0f | ball %.1f m up, speed %.1f, %.0f m from the player, room %.2f, radius %.1f"),
				P.Slot(), Age, P.Things, Line, Greed, bWhip, bDown, P.Strain, G->Run.Moons.Num(), FSatRules::Berths(G->Stats), P.Pitch, P.Input.Look.Y, bGround, Floor, P.Depth, P.Ball.Size() - G->Ground(Up), P.BallVel.Size(), FVector::Dist(P.Ball, P.HeadCm() / SatM), Room, P.BallRadius);
		}
		const bool bFight = Sky->Whopper.Phase == ESatWhop::Fight;
		const bool bEnough = P.Things >= FMath::CeilToInt32(Line * (G->Frenzy() ? 1.5f : Greed)) || P.Strain > 0.35f + 0.4f * Skill || (Age > (G->Frenzy() ? 7.0 : 11.0) && P.Things > 0) || (!B && P.Things > 0 && Age > 3.0);
		if (P.BoomWait <= 0.f && G->Stats.Has(ESatFlag::Boomerang) && B && P.Things < Line && FMath::FRand() < Dt * 1.5f) In.bCut = true;
		if (Me->Stats().Has(ESatFlag::Moor) && G->Run.Moons.Num() < FSatRules::Berths(G->Stats) && P.Things >= Line) { In.bMoor = true; return; }
		if ((bEnough || bDown) && !(bFight && !P.Things))
		{
			if (!bWhip) { In.bReel = false; return; }
			// up and then down hard, into the ground a little way off; whoever cannot see the ground from here looks further down
			if (!bDown) DownAt = Now;
			bDown = true;
			if (Now - DownAt > 2.5) { In.bReel = false; return; }
			const FVector D = SatMath::Walk(P.Dir, P.Fwd, 9.0 / R);
			AimAt(P, D * (G->Ground(D) - 0.6 - 3.0 * (Now - DownAt)) * SatM, Dt, 11.f, 520.f);
			return;
		}
		if (B) { if (Now >= React) AimAt(P, Point, Dt, Rate, Quick); }
		else In.Look = FVector2D(70.0 * Dt, (35.0 - P.Pitch) * Dt * 2.0);
		if (B && FVector::Dist(B->View, P.HeadCm()) / SatM - B->Radius > P.LineReach() * 0.95) { WalkTo(B->View.GetSafeNormal()); Chased += Dt; }
		return;
	}
	Rest -= Dt;
	if (P.Fish == ASatPawn::EFish::Flying) { In.bReel = true; return; }
	if (P.Fish != ASatPawn::EFish::Idle || Rest > 0.f) return;
	if (!B) { NoGoal += Dt; if (!P.On) In.Move = FVector2D(0.3, 1.0); In.Look = FVector2D(40.0 * Dt, (40.0 - P.Pitch) * Dt * 1.5); return; }
	if (Now >= React) AimAt(P, Point, Dt, Rate, Quick);
	const double Gap = FVector::Dist(B->View, P.HeadCm()) / SatM - B->Radius;
	if (Gap > P.LineReach() * 0.96) { WalkTo(B->View.GetSafeNormal()); Chased += Dt; }
	if (P.LockId && !P.bLockFar) { In.bReel = In.bReelHit = true; LastCast = Now; }
}
