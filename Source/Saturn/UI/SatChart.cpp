// The star chart and the nebula: two maps you can click on.
#include "UI/SatUi.h"

#include "Core/SatData.h"
#include "Core/SatMath.h"
#include "Core/SatRules.h"
#include "Game/SatPlayerController.h"

using namespace SatInk;

void SSatRoot::Stars(FSatCanvas& U, const FSatRect& R, uint32 Seed)
{
	const int32 N = FMath::Clamp((int32)(R.W * R.H / 7000.f), 20, 160);
	++U.Layer;
	U.bFlat = true;
	for (int32 i = 0; i < N; ++i)
	{
		const float X = R.X + 6.f + (R.W - 12.f) * SatMath::Rand(Seed, i * 3), Y = R.Y + 6.f + (R.H - 12.f) * SatMath::Rand(Seed, i * 3 + 1);
		const float K = SatMath::Rand(Seed, i * 3 + 2);
		const float S = 1.2f + 2.2f * K * K;
		U.Box(FSatRect::Mid(X, Y, S, S), Hex(0xDCE8F0, 0.18f + 0.45f * K * (0.7f + 0.3f * FMath::Sin(Clock * (0.6f + K) + i))), S * 0.5f);
	}
	U.bFlat = false;
	++U.Layer;
}

namespace
{
	struct FNodeLook { FLinearColor Colour; bool bLit = false; bool bReach = false; bool bPay = false; bool bPicked = false; float Hover = 0.f; };

	void Node(FSatCanvas& U, const FVector2f& P, float R, const FString& Icon, const FNodeLook& L)
	{
		const float T = U.Time;
		if (L.bPicked) U.Arc(P, R + 10.f, T * 40.f, T * 40.f + 300.f, Cream, 2.4f);
		if (L.bLit)
		{
			U.Disc(P, R + 7.f + FMath::Sin(T * 1.7f + P.X) * 1.5f, Fade(L.Colour, 0.22f));
			U.Disc(P, R, L.Colour, Mix(L.Colour, White, 0.5f), 2.f);
			U.Icon(Icon, P.X, P.Y, R * 1.25f, Night);
		}
		else if (L.bReach)
		{
			if (L.bPay) { const float W = FMath::Fmod(T * 0.8f + P.Y * 0.01f, 1.f); U.Arc(P, R + 3.f + 13.f * W, 0.f, 360.f, Fade(L.Colour, 0.8f * (1.f - W)), 2.6f); }
			U.Disc(P, R + 2.f * L.Hover, Mix(Deep, L.Colour, 0.16f + 0.2f * L.Hover), L.bPay ? L.Colour : Mix(L.Colour, Slate, 0.45f), 2.6f);
			U.Icon(Icon, P.X, P.Y, R * 1.2f, L.bPay ? Mix(L.Colour, White, 0.35f) : Mix(L.Colour, Slate, 0.25f));
		}
		else
		{
			U.Disc(P, R * 0.82f, Hex(0x142938), Hex(0x35505E), 1.8f);
			U.Icon(Icon, P.X, P.Y, R * 0.95f, Hex(0x4F6D7C));
		}
	}
}

// ---------------------------------------------------------------- star chart

void SSatRoot::PanelChart(FSatCanvas& U, const FSatRect& R)
{
	const float Dw = 356.f;
	const FSatRect M(R.X, R.Y, R.W - Dw - 26.f, R.H);
	U.Box(M, Hex(0x0A1622), 20.f, Hex(0xC9A35E, 0.5f), 1.6f);
	U.PushClip(M.Inset(2.f));
	Stars(U, M, 11u);
	const float K = FMath::Min(M.W / 1240.f, M.H / 1050.f);
	const FVector2f O(M.Cx(), M.Cy());
	auto At = [&](const FVector2D& P) { return O + FVector2f((float)P.X, (float)P.Y) * K; };

	// the compass in the middle
	U.Arc(O, 78.f * K, 0.f, 360.f, Fade(Brass, 0.5f), 1.6f);
	U.Arc(O, 92.f * K, 0.f, 360.f, Fade(Brass, 0.28f), 1.2f);
	for (int32 i = 0; i < 24; ++i) { const float A = i * UE_TWO_PI / 24.f + Clock * 0.02f; const FVector2f D(FMath::Cos(A), FMath::Sin(A)); U.Line(O + D * 80.f * K, O + D * (i % 6 ? 86.f : 97.f) * K, Fade(Brass, 0.55f), 1.6f); }
	U.Icon(TEXT("m_lighthouse"), O.X, O.Y, 74.f * K, Fade(Gold, 0.85f));

	const int32 Lit = FMath::CountBits64(G->Run.Chart);
	for (int32 c = 0; c < SatNumConstellations; ++c)
	{
		const FSatConstellationDef& Cd = FSatData::Constellation(c);
		const FLinearColor Col = FLinearColor::FromSRGBColor(Cd.Colour);
		int32 Have = 0;
		for (int32 i = 0; i < 8; ++i) if (G->Run.HasStar(c * 8 + i)) ++Have;
		const bool bUp = Cd.Centre.Y < 0;
		const FString Count = Have == 8 ? (G->Run.Bright(c) ? FString::Printf(TEXT("brightness %d"), G->Run.Bright(c)) : FString(TEXT("complete"))) : FString::Printf(TEXT("%d of 8"), Have);
		const float Half = FMath::Max(U.Width(Cd.Name, ESatFont::SlabBold, 21.f), U.Width(Count, ESatFont::Medium, 16.f)) * 0.5f;
		FVector2f L = At(Cd.Centre + (FMath::Abs(Cd.Centre.X) < 1.0 ? FVector2D(104, bUp ? 104 : -148) : FVector2D(0, bUp ? 166 : -166)));
		for (int32 Try = 0; Try < 40; ++Try, L.Y += bUp ? 3.f : -3.f)
		{
			bool bHit = false;
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector2f S = At(FSatData::Star(c * 8 + i).Pos);
				const float Sx = FMath::Max(0.f, FMath::Abs(S.X - L.X) - Half), Sy = FMath::Max(0.f, FMath::Abs(S.Y - L.Y - 9.f) - 21.f);
				bHit |= Sx * Sx + Sy * Sy < FMath::Square(30.f * FMath::Max(K, 0.72f) + 7.f);
			}
			if (!bHit) break;
		}
		U.Text(Cd.Name, L.X, L.Y, ESatFont::SlabBold, 21.f, Have == 8 ? Mix(Col, White, 0.3f) : Fade(Cream, 0.85f), 1);
		U.Text(Count, L.X, L.Y + 20.f, ESatFont::Medium, 16.f, Fade(Sand, 0.75f), 1);
		for (int32 i = 0; i < 8; ++i)
		{
			const FSatNodeDef& N = FSatData::Star(c * 8 + i);
			for (int32 P : N.Parents)
			{
				const bool bBoth = G->Run.HasStar(P) && G->Run.HasStar(c * 8 + i), bOne = G->Run.HasStar(P) || G->Run.HasStar(c * 8 + i);
				U.Line(At(FSatData::Star(P).Pos), At(N.Pos), bBoth ? Fade(Col, 0.95f) : bOne ? Fade(Col, 0.45f) : Hex(0x35505E, 0.8f), bBoth ? 3.6f : 2.f);
			}
		}
	}
	for (int32 i = 0; i < SatNumChart; ++i)
	{
		const FSatNodeDef& N = FSatData::Star(i);
		const FVector2f P = At(N.Pos);
		const uint32 Id = SatId(TEXT("star"), i);
		const float Rad = (i % 8 == 7 ? 30.f : 26.f) * FMath::Max(K, 0.72f);
		FNodeLook L;
		L.Colour = FLinearColor::FromSRGBColor(FSatData::Constellation(i / 8).Colour);
		L.bLit = G->Run.HasStar(i);
		L.bReach = !L.bLit && FSatRules::StarReachable(G->Run, i);
		L.bPay = L.bReach && G->Run.Purse.Covers(FSatRules::StarCost(G->Run, G->Stats, i));
		if (U.Zone(Id, FSatRect::Mid(P.X, P.Y, Rad * 2.4f, Rad * 2.4f)))
		{
			StarPick = i;
			if (L.bPay) Wish(ESatAsk::Star, i);
			else if (L.bLit && i % 8 == 7 && G->Run.Complete(i / 8) && G->Run.Purse.Covers(FSatRules::BrightenCost(G->Run, G->Stats, i / 8))) Wish(ESatAsk::Brighten, i / 8);
			else U.Sound(L.bLit ? TEXT("ui_click") : TEXT("ui_error"), 0.4f);
		}
		if (U.Hot(Id)) StarPick = i;
		L.Hover = U.Warm(Id, U.Hot(Id));
		L.bPicked = StarPick == i;
		Node(U, P, Rad, N.Icon, L);
	}
	U.PopClip();

	// ---- the star you are looking at
	const FSatRect D(R.R() - Dw, R.Y, Dw, R.H);
	U.Box(D, Deep, 20.f, Hex(0xC9A35E, 0.5f), 1.6f);
	U.Text(FString::Printf(TEXT("%d of %d stars lit"), Lit, SatNumChart), D.Cx(), D.B() - 26.f, ESatFont::Semi, 18.f, Fade(Sand, 0.8f), 1);
	if (StarPick < 0)
	{
		U.Icon(TEXT("tab_chart"), D.Cx(), D.Y + 150.f, 120.f, Fade(Brass, 0.7f));
		U.Text(TEXT("Pick a star"), D.Cx(), D.Y + 250.f, ESatFont::Head, 29.f, Cream, 1);
		U.Wrap(TEXT("Every star changes something for the whole crew. A star needs a lit neighbour, and each constellation is its own way to play."), FSatRect(D.X + 28.f, D.Y + 280.f, Dw - 56.f, 200.f), ESatFont::Slab, 20.f, Sand, 1, 1.3f);
		return;
	}
	const FSatNodeDef& N = FSatData::Star(StarPick);
	const int32 Con = StarPick / 8;
	const FSatConstellationDef& Cd = FSatData::Constellation(Con);
	const FLinearColor Col = FLinearColor::FromSRGBColor(Cd.Colour);
	const bool bLit = G->Run.HasStar(StarPick), bReach = FSatRules::StarReachable(G->Run, StarPick);
	const FVector2f Q(D.Cx(), D.Y + 104.f);
	U.Disc(Q, 60.f, Fade(Col, 0.18f));
	U.Disc(Q, 49.f, bLit ? Col : Deep, Col, 3.f);
	U.Icon(N.Icon, Q.X, Q.Y, 60.f, bLit ? Night : Mix(Col, White, 0.2f));
	U.Text(Cd.Name, D.Cx(), D.Y + 188.f, ESatFont::Bold, 18.f, Mix(Col, White, 0.2f), 1);
	float Y = D.Y + 206.f;
	Y += U.Wrap(N.Name, FSatRect(D.X + 20.f, Y, Dw - 40.f, 80.f), ESatFont::Head, 28.f, Cream, 1, 1.15f) + 12.f;
	Y += U.Wrap(N.Desc, FSatRect(D.X + 26.f, Y, Dw - 52.f, 160.f), ESatFont::Slab, 21.f, Sand, 1, 1.28f) + 24.f;
	const FSatRect B(D.X + 26.f, 0.f, Dw - 52.f, 58.f);
	if (!bLit)
	{
		const FSatPurse Cost = FSatRules::StarCost(G->Run, G->Stats, StarPick);
		const bool bPay = G->Run.Purse.Covers(Cost);
		U.Cost(Cost, D.Cx(), Y + 12.f, 24.f, &G->Run.Purse, true, 1);
		if (bReach) { if (U.Button(SatId(TEXT("light")), FSatRect(B.X, Y + 42.f, B.W, B.H), TEXT("Light it"), ESatButton::Gold, bPay, TEXT("star"), 24.f)) Wish(ESatAsk::Star, StarPick); }
		else
		{
			U.Icon(TEXT("lock"), D.Cx(), Y + 58.f, 27.f, Hex(0x7F9BA8));
			U.Text(FString::Printf(TEXT("Light %s first"), N.Parents.Num() ? FSatData::Star(N.Parents[0]).Name : TEXT("")), D.Cx(), Y + 88.f, ESatFont::Semi, 18.f, Hex(0x9FBAC4), 1);
		}
	}
	else
	{
		U.Icon(TEXT("check"), D.Cx(), Y + 14.f, 28.f, Col);
		U.Text(TEXT("Lit"), D.Cx(), Y + 42.f, ESatFont::Bold, 19.f, Cream, 1);
		Y += 70.f;
		if (G->Run.Complete(Con))
		{
			const int32 Br = G->Run.Bright(Con);
			U.Box(FSatRect(D.X + 26.f, Y, Dw - 52.f, 2.f), Fade(Brass, 0.4f));
			U.Text(TEXT("Brighten the whole constellation"), D.Cx(), Y + 26.f, ESatFont::SlabBold, 20.f, Cream, 1);
			U.Text(FString::Printf(TEXT("%s, every time"), Cd.Brighten), D.Cx(), Y + 52.f, ESatFont::Medium, 18.f, Sand, 1);
			if (Br) U.Text(FString::Printf(TEXT("Done %d %s so far"), Br, Br == 1 ? TEXT("time") : TEXT("times")), D.Cx(), Y + 75.f, ESatFont::Medium, 17.f, Fade(Sand, 0.7f), 1);
			const FSatPurse Cost = FSatRules::BrightenCost(G->Run, G->Stats, Con);
			U.Cost(Cost, D.Cx(), Y + 104.f, 22.f, &G->Run.Purse, true, 1);
			if (U.Button(SatId(TEXT("brighten")), FSatRect(B.X, Y + 128.f, B.W, B.H), TEXT("Brighten"), ESatButton::Gold, G->Run.Purse.Covers(Cost), TEXT("fx_quality"), 23.f)) Wish(ESatAsk::Brighten, Con);
		}
	}
}

// ---------------------------------------------------------------- nebula

void SSatRoot::PanelNebula(FSatCanvas& U, const FSatRect& R)
{
	const float Dw = 356.f;
	const bool bBetween = G->Nova.bActive;
	const FSatRect M(R.X, R.Y, R.W - Dw - 26.f, R.H);
	U.Box(M, Hex(0x120F22), 20.f, Hex(0xA878D8, 0.55f), 1.6f);
	U.PushClip(M.Inset(2.f));
	// clouds of gas, very slowly turning
	const FVector2f O(M.Cx(), M.Cy());
	for (int32 i = 0; i < 26; ++i)
	{
		const float A = i * 0.62f + Clock * 0.012f, D = 26.f + 19.f * i;
		const FVector2f P = O + FVector2f(FMath::Cos(A) * D * 1.25f, FMath::Sin(A) * D * 0.86f);
		const float S = 60.f + 7.f * i;
		U.Cloud(P, S * 1.55f, Fade(i % 3 == 0 ? Hex(0x7A3F8E) : i % 3 == 1 ? Hex(0x39407F) : Hex(0xB2546E), 0.20f));
	}
	Stars(U, M, 23u);
	const float K = FMath::Min(M.W / 990.f, M.H / 700.f);
	auto At = [&](const FVector2D& P) { return O + FVector2f((float)P.X, (float)P.Y) * K; };
	for (int32 i = 0; i < SatNumNebula; ++i)
	{
		const FSatNodeDef& N = FSatData::Perk(i);
		for (int32 P : N.Parents)
		{
			const bool bBoth = G->Meta.HasPerk(P) && G->Meta.HasPerk(i), bOne = G->Meta.HasPerk(P) || G->Meta.HasPerk(i);
			U.Line(At(FSatData::Perk(P).Pos), At(N.Pos), bBoth ? Fade(Violet, 0.95f) : bOne ? Fade(Violet, 0.5f) : Hex(0x4A4468, 0.8f), bBoth ? 3.6f : 2.f);
		}
	}
	for (int32 i = 0; i < SatNumNebula; ++i)
	{
		const FSatNodeDef& N = FSatData::Perk(i);
		const FVector2f P = At(N.Pos);
		const uint32 Id = SatId(TEXT("perk"), i);
		const float Rad = (i == 0 ? 34.f : 26.f) * FMath::Clamp(K, 0.74f, 1.1f);
		FNodeLook L;
		L.Colour = i == 0 ? Gold : i < 5 ? Hex(0xF0745F) : i < 9 ? Hex(0xF0B429) : i < 12 ? Hex(0xC9A35E) : i < 16 ? Hex(0xD9A07A) : i < 19 ? Hex(0x5FC9BC) : i < 22 ? Hex(0xF2DC8C) : i < 24 ? Hex(0xB9C0F0) : i < 26 ? Hex(0x8FD694) : Hex(0xD9A8F0);
		L.bLit = G->Meta.HasPerk(i);
		L.bReach = !L.bLit && FSatRules::PerkReachable(G->Meta, i);
		L.bPay = L.bReach && G->Meta.Stardust >= N.Dust;
		if (U.Zone(Id, FSatRect::Mid(P.X, P.Y, Rad * 2.4f, Rad * 2.4f)))
		{
			PerkPick = i;
			if (L.bPay) Wish(ESatAsk::Perk, i);
			else U.Sound(L.bLit ? TEXT("ui_click") : TEXT("ui_error"), 0.4f);
		}
		if (U.Hot(Id)) PerkPick = i;
		L.Hover = U.Warm(Id, U.Hot(Id));
		L.bPicked = PerkPick == i;
		Node(U, P, Rad, N.Icon, L);
		if (L.bReach) U.Text(SatFormat::Number(N.Dust), P.X, P.Y + Rad + 13.f, ESatFont::Bold, 16.f, L.bPay ? Cream : Fade(Cream, 0.5f), 1, 1.2f);
	}
	U.PopClip();

	const FSatRect D(R.R() - Dw, R.Y, Dw, R.H);
	U.Box(D, Hex(0x1B1730), 20.f, Hex(0xA878D8, 0.55f), 1.6f);
	float Y = D.Y + 24.f;
	if (PerkPick < 0)
	{
		U.Icon(TEXT("tab_nebula"), D.Cx(), Y + 64.f, 96.f, Fade(Violet, 0.85f));
		U.Text(TEXT("What stays"), D.Cx(), Y + 146.f, ESatFont::Head, 28.f, Cream, 1);
		U.Wrap(TEXT("Stardust is left when a planet goes supernova. What you light here is there from the first minute of every new planet."), FSatRect(D.X + 26.f, Y + 174.f, Dw - 52.f, 160.f), ESatFont::Slab, 19.f, Sand, 1, 1.28f);
	}
	else
	{
		const FSatNodeDef& N = FSatData::Perk(PerkPick);
		const bool bLit = G->Meta.HasPerk(PerkPick), bReach = FSatRules::PerkReachable(G->Meta, PerkPick), bPay = G->Meta.Stardust >= N.Dust;
		const FVector2f Q(D.Cx(), Y + 50.f);
		U.Disc(Q, 46.f, bLit ? Violet : Hex(0x1B1730), Violet, 3.f);
		U.Icon(N.Icon, Q.X, Q.Y, 56.f, bLit ? Night : Mix(Violet, White, 0.3f));
		Y += 112.f;
		Y += U.Wrap(N.Name, FSatRect(D.X + 20.f, Y, Dw - 40.f, 70.f), ESatFont::Head, 26.f, Cream, 1, 1.15f) + 8.f;
		Y += U.Wrap(N.Desc, FSatRect(D.X + 26.f, Y, Dw - 52.f, 120.f), ESatFont::Slab, 20.f, Sand, 1, 1.26f) + 16.f;
		if (bLit) { U.Icon(TEXT("check"), D.Cx() - 34.f, Y + 14.f, 24.f, Violet); U.Text(TEXT("Yours"), D.Cx() - 16.f, Y + 14.f, ESatFont::Bold, 20.f, Cream); }
		else
		{
			const FString T = SatFormat::Number(N.Dust);
			const float Tw = U.Width(T, ESatFont::Bold, 25.f);
			U.Icon(TEXT("stardust"), D.Cx() - Tw * 0.5f - 8.f, Y + 12.f, 27.f, Violet);
			U.Text(T, D.Cx() - Tw * 0.5f + 12.f, Y + 12.f, ESatFont::Bold, 25.f, bPay ? Cream : Hex(0xFF8A73));
			if (bReach) { if (U.Button(SatId(TEXT("buyperk")), FSatRect(D.X + 26.f, Y + 38.f, Dw - 52.f, 52.f), TEXT("Take it"), ESatButton::Violet, bPay, TEXT("stardust"), 22.f)) Wish(ESatAsk::Perk, PerkPick); }
			else U.Text(TEXT("Needs a lit neighbour"), D.Cx(), Y + 52.f, ESatFont::Semi, 18.f, Fade(Sand, 0.8f), 1);
		}
	}
	if (bBetween) return;

	// letting go of a planet on purpose
	const double Dust = FSatRules::NovaDust(G->Run, G->Meta, G->Stats, false);
	const FSatRect S(D.X + 14.f, D.B() - 292.f, Dw - 28.f, 278.f);
	U.Box(S, Hex(0x0E0B1C), 16.f, Hex(0xF0B429, 0.5f), 1.6f);
	U.Icon(TEXT("fx_supernova"), S.X + 34.f, S.Y + 34.f, 38.f, Gold);
	U.Text(TEXT("Supernova"), S.X + 62.f, S.Y + 34.f, ESatFont::Head, 24.f, Gold);
	if (!FSatRules::NovaPossible(G->Run)) { U.Wrap(FString::Printf(TEXT("From %s on you can let this planet go and keep its Stardust."), *SatFormat::Mass(1e11)), FSatRect(S.X + 20.f, S.Y + 66.f, S.W - 40.f, 100.f), ESatFont::Slab, 18.f, Sand, 0, 1.28f); return; }
	const float H = U.Wrap(TEXT("Planet, tackle, machines and chart start over. Nebula, almanac, feats and hats stay. Landing the Whopper pays far more."), FSatRect(S.X + 20.f, S.Y + 60.f, S.W - 40.f, 120.f), ESatFont::Slab, 17.f, Sand, 0, 1.24f);
	const float Dy = S.Y + 60.f + H + 24.f;
	const float Nw = U.Text(TEXT("You would get"), S.X + 20.f, Dy, ESatFont::Semi, 18.f, Cream);
	U.Icon(TEXT("stardust"), S.X + 20.f + Nw + 20.f, Dy, 23.f, Violet);
	U.Text(SatFormat::Number(Dust), S.X + 20.f + Nw + 36.f, Dy, ESatFont::Bold, 22.f, Cream);
	NovaAsk = FMath::Max(0.f, NovaAsk - Dt);
	if (!Host()) U.Text(TEXT("Only the host can do this"), S.Cx(), S.B() - 34.f, ESatFont::Semi, 18.f, Fade(Sand, 0.8f), 1);
	else if (U.Button(SatId(TEXT("nova")), FSatRect(S.X + 18.f, S.B() - 66.f, S.W - 36.f, 50.f), NovaAsk > 0.f ? TEXT("Really? Click again") : TEXT("Let it go"), NovaAsk > 0.f ? ESatButton::Coral : ESatButton::Gold, true, TEXT("fx_supernova"), 21.f))
	{
		if (NovaAsk > 0.f) { NovaAsk = 0.f; Wish(ESatAsk::Nova); Do([this]() { Close(); }); }
		else NovaAsk = 5.f;
	}
}
