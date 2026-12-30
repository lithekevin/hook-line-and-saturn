#include "UI/SatPaint.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Core/SatData.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Rendering/SlateRenderer.h"
#include "Saturn.h"
#include "View/SatAssets.h"
#include "View/SatAudio.h"

// ---------------------------------------------------------------- fonts and brushes

FSatArt& FSatArt::Get() { static FSatArt A; return A; }

void FSatArt::Forget() { Thumbs.Reset(); }

FSlateFontInfo FSatArt::Font(ESatFont F, float Px, float Outline, const FLinearColor& OutlineColour)
{
	static const TCHAR* const Files[(int32)ESatFont::Num] = {
		TEXT("BarlowSemiCondensed-Medium"), TEXT("BarlowSemiCondensed-SemiBold"), TEXT("BarlowSemiCondensed-Bold"), TEXT("BarlowSemiCondensed-ExtraBold"),
		TEXT("ZillaSlab-SemiBold"), TEXT("ZillaSlab-Bold"), TEXT("ZillaSlab-MediumItalic"), TEXT("AlfaSlabOne-Regular"), TEXT("BowlbyOne-Regular") };
	TSharedPtr<const FCompositeFont>& C = Fonts[(int32)F];
	if (!C)
	{
		const FString Path = USatAssets::File(TEXT("Fonts/")) + Files[(int32)F] + TEXT(".ttf");
		C = MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
	}
	FFontOutlineSettings O;
	if (Outline > 0.f) { O.OutlineSize = FMath::Max(1, FMath::RoundToInt32(Outline)); O.OutlineColor = OutlineColour; O.bSeparateFillAlpha = false; }
	return FSlateFontInfo(C, Px * 0.75f, NAME_None, O);
}

const FSlateBrush* FSatArt::Icon(const FString& Name)
{
	if (const TSharedPtr<FSlateBrush>* B = Icons.Find(Name)) return B->Get();
	const FString Path = USatAssets::File(TEXT("Icons/")) + Name + TEXT(".svg");
	TSharedPtr<FSlateBrush> B;
	if (IFileManager::Get().FileExists(*Path)) B = MakeShared<FSlateVectorImageBrush>(Path, FVector2f(64.f, 64.f));
	else UE_LOG(LogSaturn, Warning, TEXT("Missing icon %s"), *Path);
	Icons.Add(Name, B);
	return B.Get();
}

const FSlateBrush* FSatArt::Thumb(const FString& Name)
{
	if (const TSharedPtr<FSlateBrush>* B = Thumbs.Find(Name)) return B->Get();
	TSharedPtr<FSlateBrush> B;
	if (UTexture2D* T = USatAssets::Thumb(Name))
	{
		B = MakeShared<FSlateBrush>();
		B->SetResourceObject(T);
		B->ImageSize = FVector2D(256, 256);
		B->DrawAs = ESlateBrushDrawType::Image;
	}
	Thumbs.Add(Name, B);
	return B.Get();
}

const FSlateBrush* FSatArt::Round(float Radius, const FLinearColor& Edge, float EdgeWidth)
{
	const FColor E = Edge.ToFColorSRGB();
	const uint64 Key = ((uint64)E.DWColor() << 32) | ((uint64)FMath::RoundToInt32(Radius * 8.f) << 10) | (uint64)FMath::RoundToInt32(EdgeWidth * 8.f);
	if (const TSharedPtr<FSlateBrush>* B = Rounds.Find(Key)) return B->Get();
	if (Rounds.Num() > 4000) Rounds.Reset();
	const TSharedPtr<FSlateBrush> B = EdgeWidth > 0.f ? MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Radius, Edge, EdgeWidth) : MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Radius);
	Rounds.Add(Key, B);
	return B.Get();
}

const FSlateBrush* FSatArt::Plain()
{
	if (!White) White = MakeShared<FSlateColorBrush>(FLinearColor::White);
	return White.Get();
}

// ---------------------------------------------------------------- canvas

FSatCanvas::FSatCanvas(FSatTouch& InTouch, const FGeometry& InGeo, FSlateWindowElementList& InOut, int32 InLayer, float InScale, float InTime, float InDt)
	: Touch(InTouch), Geo(InGeo), Out(InOut), Layer(InLayer), Scale(InScale), Time(InTime), Dt(InDt)
{
	Size = FVector2f(Geo.GetLocalSize()) / Scale;
}

FPaintGeometry FSatCanvas::At(float X, float Y, float W, float H) const { return Geo.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Scale, FVector2f(X, Y) * Scale)); }

void FSatCanvas::Box(const FSatRect& R, const FLinearColor& C, float Radius, const FLinearColor& Edge, float EdgeWidth)
{
	if (R.W <= 0.f || R.H <= 0.f || Alpha <= 0.001f || (C.A <= 0.001f && EdgeWidth <= 0.f)) return;
	const float Rad = FMath::Min(Radius, FMath::Min(R.W, R.H) * 0.5f);
	const FSlateBrush* B = Rad > 0.2f || EdgeWidth > 0.f ? FSatArt::Get().Round(Rad, SatInk::Fade(Edge, Alpha), EdgeWidth) : FSatArt::Get().Plain();
	FSlateDrawElement::MakeBox(Out, NextLayer(), At(R.X, R.Y, R.W, R.H), B, ESlateDrawEffect::None, SatInk::Fade(C, Alpha));
}

void FSatCanvas::Shadow(const FSatRect& R, float Radius, float Spread, float Strength)
{
	for (int32 i = 3; i >= 0; --i)
	{
		const float D = Spread * (i + 0.4f) / 4.f;
		Box(FSatRect(R.X - D, R.Y - D + Spread * 0.35f, R.W + D * 2, R.H + D * 2), FLinearColor(0.f, 0.005f, 0.012f, Strength * 0.32f), Radius + D);
	}
}

void FSatCanvas::Gradient(const FSatRect& R, const FLinearColor& From, const FLinearColor& To, bool bVertical)
{
	// a horizontal orientation means the colours change from top to bottom
	TArray<FSlateGradientStop> S;
	S.Add(FSlateGradientStop(FVector2f(0.f, 0.f), SatInk::Fade(From, Alpha)));
	S.Add(FSlateGradientStop(FVector2f(R.W, R.H), SatInk::Fade(To, Alpha)));
	FSlateDrawElement::MakeGradient(Out, NextLayer(), At(R.X, R.Y, R.W, R.H), S, bVertical ? Orient_Horizontal : Orient_Vertical);
}

void FSatCanvas::Line(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick) { Path({ A, B }, C, Thick); }

void FSatCanvas::Path(const TArray<FVector2f>& P, const FLinearColor& C, float Thick)
{
	if (P.Num() < 2 || C.A * Alpha <= 0.002f) return;
	FSlateDrawElement::MakeLines(Out, NextLayer(), At(0, 0, Size.X, Size.Y), P, ESlateDrawEffect::None, SatInk::Fade(C, Alpha), true, Thick * Scale * Geo.Scale);
}

void FSatCanvas::Arc(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour, float Thick)
{
	const float Span = To - From;
	if (FMath::Abs(Span) < 0.05f) return;
	const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(Span) * FMath::Max(Radius, 8.f) / 420.f), 2, 96);
	TArray<FVector2f> P;
	P.Reserve(N + 1);
	for (int32 i = 0; i <= N; ++i)
	{
		const float A = FMath::DegreesToRadians(From + Span * i / N);
		P.Add(C + FVector2f(FMath::Sin(A), -FMath::Cos(A)) * Radius);
	}
	Path(P, Colour, Thick);
}

namespace
{
	void Polygon(FSatCanvas& U, const FPaintGeometry& G, const TArray<FVector2f>& P, const FLinearColor& Colour)
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FSatArt::Get().Plain());
		TArray<FSlateVertex> V;
		TArray<SlateIndex> I;
		const FColor C = Colour.ToFColorSRGB();
		for (const FVector2f& X : P) V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), X, FVector2f(0.5f, 0.5f), C));
		for (int32 i = 2; i < P.Num(); ++i) { I.Add(0); I.Add((SlateIndex)(i - 1)); I.Add((SlateIndex)i); }
		FSlateDrawElement::MakeCustomVerts(U.Out, U.NextLayer(), Handle, V, I, nullptr, 0, 0);
	}
}

void FSatCanvas::Pie(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour)
{
	const float Span = To - From;
	if (FMath::Abs(Span) < 0.1f) return;
	const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(Span) / 7.f), 2, 60);
	TArray<FVector2f> P;
	P.Add(C);
	for (int32 i = 0; i <= N; ++i)
	{
		const float A = FMath::DegreesToRadians(From + Span * i / N);
		P.Add(C + FVector2f(FMath::Sin(A), -FMath::Cos(A)) * Radius);
	}
	Polygon(*this, At(0, 0, Size.X, Size.Y), P, SatInk::Fade(Colour, Alpha));
}

void FSatCanvas::Cloud(const FVector2f& C, float Radius, const FLinearColor& Colour)
{
	constexpr int32 Sides = 36;
	static const float Out3[3] = { 0.40f, 0.72f, 1.f }, Thick[3] = { 0.72f, 0.24f, 0.f };
	const FPaintGeometry G = At(0, 0, Size.X, Size.Y);
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FSatArt::Get().Plain());
	TArray<FSlateVertex> V;
	TArray<SlateIndex> I;
	auto Put = [&](const FVector2f& P, float K) { V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), P, FVector2f(0.5f, 0.5f), SatInk::Fade(Colour, Alpha * K).ToFColorSRGB())); };
	Put(C, 1.f);
	for (int32 r = 0; r < 3; ++r) for (int32 s = 0; s < Sides; ++s)
	{
		const float A = s * UE_TWO_PI / Sides;
		Put(C + FVector2f(FMath::Sin(A), -FMath::Cos(A)) * Radius * Out3[r], Thick[r]);
	}
	for (int32 s = 0; s < Sides; ++s)
	{
		const int32 T = (s + 1) % Sides;
		I.Append({ (SlateIndex)0, (SlateIndex)(1 + s), (SlateIndex)(1 + T) });
		for (int32 r = 0; r < 2; ++r)
		{
			const int32 A = 1 + r * Sides + s, B = 1 + r * Sides + T, D = A + Sides, E = B + Sides;
			I.Append({ (SlateIndex)A, (SlateIndex)D, (SlateIndex)E, (SlateIndex)A, (SlateIndex)E, (SlateIndex)B });
		}
	}
	FSlateDrawElement::MakeCustomVerts(Out, NextLayer(), Handle, V, I, nullptr, 0, 0);
}

void FSatCanvas::Triangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Colour) { Polygon(*this, At(0, 0, Size.X, Size.Y), { A, B, C }, SatInk::Fade(Colour, Alpha)); }

void FSatCanvas::Bar(const FSatRect& R, float Frac, const FLinearColor& Fill, const FLinearColor& Back, float Radius)
{
	const float Rad = Radius < 0.f ? R.H * 0.5f : Radius;
	Box(R, Back, Rad);
	const float F = FMath::Clamp(Frac, 0.f, 1.f);
	if (F > 0.002f) Box(FSatRect(R.X, R.Y, FMath::Max(R.W * F, FMath::Min(R.H, R.W)), R.H), Fill, Rad);
}

void FSatCanvas::Icon(const FString& Name, float Cx, float Cy, float Px, const FLinearColor& C, float Degrees)
{
	const FSlateBrush* B = FSatArt::Get().Icon(Name);
	if (!B || Alpha <= 0.001f) return;
	const FPaintGeometry G = At(Cx - Px * 0.5f, Cy - Px * 0.5f, Px, Px);
	if (FMath::Abs(Degrees) > 0.1f) FSlateDrawElement::MakeRotatedBox(Out, NextLayer(), G, B, ESlateDrawEffect::None, FMath::DegreesToRadians(Degrees), TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, SatInk::Fade(C, Alpha));
	else FSlateDrawElement::MakeBox(Out, NextLayer(), G, B, ESlateDrawEffect::None, SatInk::Fade(C, Alpha));
}

void FSatCanvas::Picture(const FString& Thumb, const FSatRect& R, const FLinearColor& Tint)
{
	if (const FSlateBrush* B = FSatArt::Get().Thumb(Thumb)) FSlateDrawElement::MakeBox(Out, NextLayer(), At(R.X, R.Y, R.W, R.H), B, ESlateDrawEffect::None, SatInk::Fade(Tint, Alpha));
}

// ---------------------------------------------------------------- words

float FSatCanvas::Width(const FString& S, ESatFont F, float Px) const
{
	return S.IsEmpty() ? 0.f : Measure(S, F, Px).X;
}

// letters snap to whole pixels, so the width depends on the size they are really drawn at.
// The engine keeps a table for every size it was ever asked for and never drops one: asking only for sizes
// that make whole pixels keeps growing and pulsing numbers from filling the memory
float FSatCanvas::Snap(float Px) const
{
	const float K = FMath::Max(0.05f, Scale * Geo.Scale);
	return FMath::Max(1.f, FMath::RoundToFloat(Px * K)) / K;
}

FVector2f FSatCanvas::Measure(const FString& S, ESatFont F, float Px) const
{
	const float K = FMath::Max(0.05f, Scale * Geo.Scale);
	return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FStringView(S), FSatArt::Get().Font(F, FMath::Max(1.f, FMath::RoundToFloat(Px * K))), 1.f)) / K;
}

float FSatCanvas::Text(const FString& S, float X, float Y, ESatFont F, float Px, const FLinearColor& C, int32 Align, float Outline, const FLinearColor& OutlineColour)
{
	if (S.IsEmpty() || Alpha <= 0.001f) return 0.f;
	// where the middle of the capitals sits in each typeface, as a share of the size
	static const float Nudge[(int32)ESatFont::Num] = { -0.015f, -0.015f, -0.015f, -0.015f, 0.03f, 0.03f, 0.03f, 0.f, -0.02f };
	const FSlateFontInfo Font = FSatArt::Get().Font(F, Snap(Px), Outline, SatInk::Fade(OutlineColour, C.A * Alpha));
	const FVector2f M = Measure(S, F, Px);
	const float X0 = Align == 1 ? X - M.X * 0.5f : Align == 2 ? X - M.X : X;
	FSlateDrawElement::MakeText(Out, NextLayer(), At(X0 - Outline, Y - M.Y * 0.5f + Px * Nudge[(int32)F] - Outline, M.X + 4.f + Outline * 2, M.Y + Outline * 2), S, Font, ESlateDrawEffect::None, SatInk::Fade(C, Alpha));
	return M.X;
}

float FSatCanvas::Fit(const FString& S, float X, float Y, float MaxW, ESatFont F, float Px, const FLinearColor& C, int32 Align, float Outline)
{
	// letters snap to whole pixels, so one step is not always enough
	float P = Px;
	for (int32 i = 0; i < 12 && P > Px * 0.55f; ++i)
	{
		const float W = Width(S, F, P);
		if (W <= MaxW) break;
		P *= FMath::Min(0.97f, MaxW / W);
	}
	return Text(S, X, Y, F, P, C, Align, Outline);
}

float FSatCanvas::Wrap(const FString& S, const FSatRect& R, ESatFont F, float Px, const FLinearColor& C, int32 Align, float Gap, bool bDraw, float Outline)
{
	static TMap<uint32, TArray<FString>> Cache;
	const uint32 Key = HashCombine(HashCombine(GetTypeHash(S), GetTypeHash((int32)F * 1000 + FMath::RoundToInt32(Px * 4.f))), HashCombine(GetTypeHash(FMath::RoundToInt32(R.W)), GetTypeHash(FMath::RoundToInt32(Scale * Geo.Scale * 512.f))));
	TArray<FString>* L = Cache.Find(Key);
	if (!L)
	{
		if (Cache.Num() > 1500) Cache.Reset();
		TArray<FString> Lines;
		TArray<FString> Parts;
		S.ParseIntoArray(Parts, TEXT("\n"), false);
		for (const FString& Part : Parts)
		{
			TArray<FString> Words;
			Part.ParseIntoArray(Words, TEXT(" "), true);
			FString Now;
			for (const FString& W : Words)
			{
				const FString Try = Now.IsEmpty() ? W : Now + TEXT(" ") + W;
				if (!Now.IsEmpty() && Width(Try, F, Px) > R.W) { Lines.Add(Now); Now = W; }
				else Now = Try;
			}
			Lines.Add(Now);
		}
		L = &Cache.Add(Key, MoveTemp(Lines));
	}
	const float Step = Px * Gap;
	if (bDraw) for (int32 i = 0; i < L->Num(); ++i) Text((*L)[i], Align == 1 ? R.Cx() : Align == 2 ? R.R() : R.X, R.Y + Step * (i + 0.5f), F, Px, C, Align, Outline);
	return Step * L->Num();
}

// ---------------------------------------------------------------- composed

void FSatCanvas::Card(const FSatRect& R, float Radius, bool bDark)
{
	Shadow(R, Radius, 22.f, 0.42f);
	if (bDark)
	{
		Box(R, SatInk::Night, Radius, SatInk::Brass, 2.5f);
		Box(R.Inset(8.f), SatInk::None, FMath::Max(2.f, Radius - 7.f), SatInk::Hex(0xC9A35E, 0.35f), 1.2f);
	}
	else
	{
		Box(R, SatInk::Cream, Radius, SatInk::Ink, 3.f);
		Box(R.Inset(8.f), SatInk::None, FMath::Max(2.f, Radius - 7.f), SatInk::Sand, 1.6f);
	}
}

void FSatCanvas::Plate(const FSatRect& R, float Radius, float Strength) { Box(R, SatInk::Hex(0x0E1C29, Strength), Radius, SatInk::Hex(0x9FC3CF, 0.16f), 1.2f); }

float FSatCanvas::Cost(const FSatPurse& P, float X, float Y, float Px, const FSatPurse* Have, bool bDarkBack, int32 Align)
{
	const float Pic = Px * 1.18f, Gap = Px * 0.24f, Sep = Px * 0.75f;
	float W = 0.f;
	TArray<TPair<int32, FString>> Items;
	for (int32 i = 0; i < SatNumRes; ++i) if (P.V[i] > 0.0) { Items.Emplace(i, SatFormat::Number(P.V[i])); W += Pic + Gap + Width(Items.Last().Value, ESatFont::Bold, Px) + (Items.Num() > 1 ? Sep : 0.f); }
	if (Items.Num() == 0) return Text(TEXT("free"), X, Y, ESatFont::Bold, Px, bDarkBack ? SatInk::Cream : SatInk::SeaDark, Align);
	float At0 = Align == 1 ? X - W * 0.5f : Align == 2 ? X - W : X;
	for (const TPair<int32, FString>& I : Items)
	{
		const FSatResDef& D = FSatData::Res((ESatRes)I.Key);
		const bool bShort = Have && Have->V[I.Key] < P.V[I.Key];
		const FLinearColor Col = FLinearColor::FromSRGBColor(D.Colour);
		Icon(D.Id, At0 + Pic * 0.5f, Y, Pic, bDarkBack ? Col : SatInk::Mix(Col, SatInk::Ink, 0.28f));
		At0 += Pic + Gap;
		At0 += Text(I.Value, At0, Y, ESatFont::Bold, Px, bShort ? (bDarkBack ? SatInk::Hex(0xFF8A73) : SatInk::Bad) : bDarkBack ? SatInk::Cream : SatInk::Ink) + Sep;
	}
	return W;
}

void FSatCanvas::Key(const FString& Name, float Cx, float Cy, float Px, bool bDark)
{
	const float W = FMath::Max(Px * 1.75f, Width(Name, ESatFont::Bold, Px) + Px * 0.95f), H = Px * 1.7f;
	Box(FSatRect::Mid(Cx, Cy + 2.f, W, H), bDark ? SatInk::Hex(0x000000, 0.55f) : SatInk::Tan, 5.f);
	Box(FSatRect::Mid(Cx, Cy, W, H), bDark ? SatInk::Hex(0x2C4C5B, 0.95f) : SatInk::Cream, 5.f, bDark ? SatInk::Hex(0x7FA3B1, 0.8f) : SatInk::Tan, 1.3f);
	Text(Name, Cx, Cy, ESatFont::Bold, Px, bDark ? SatInk::Cream : SatInk::Ink, 1);
}

void FSatCanvas::Stars(int32 N, int32 Of, float X, float Y, float Px, const FLinearColor& On, const FLinearColor& Off, int32 Align)
{
	const float Step = Px * 1.05f;
	const float X0 = Align == 1 ? X - Step * (Of - 1) * 0.5f : Align == 2 ? X - Step * (Of - 0.5f) : X + Px * 0.5f;
	for (int32 i = 0; i < Of; ++i) Icon(TEXT("star"), X0 + Step * i, Y, Px, i < N ? On : Off);
}

// ---------------------------------------------------------------- touching

bool FSatCanvas::Zone(uint32 Id, const FSatRect& R, bool bOn)
{
	const FSatRect V = Clips.Num() ? R.Clip(Clips.Last()) : R;
	if (Touch.bActive && bOn && V.W > 0.f && V.H > 0.f)
	{
		Touch.Spots.Add({ Id, V });
		if (V.Has(Touch.Mouse)) Touch.Next = Id;
	}
	return Touch.Clicked == Id && bOn;
}

float FSatCanvas::Warm(uint32 Id, bool bWant, float Rate)
{
	float& V = Touch.Warm.FindOrAdd(Id, 0.f);
	V += ((bWant ? 1.f : 0.f) - V) * (1.f - FMath::Exp(-Rate * Dt));
	return V;
}

double FSatCanvas::Roll(uint32 Id, double Value, float Rate)
{
	double& V = Touch.Rolls.FindOrAdd(Id, Value);
	if (Value < V * 0.2 || V <= 0.0) V = Value;
	V += (Value - V) * (1.0 - FMath::Exp(-Rate * Dt));
	if (FMath::Abs(V - Value) < FMath::Abs(Value) * 0.002) V = Value;
	return V;
}

float FSatCanvas::Pulse(uint32 Id, double Value)
{
	double& Last = Touch.Rolls.FindOrAdd(HashCombine(Id, 77u), Value);
	float& P = Touch.Pulses.FindOrAdd(Id, 0.f);
	if (Value > Last * 1.0005 + 1e-9) P = 1.f;
	Last = Value;
	P = FMath::Max(0.f, P - Dt * 3.2f);
	return P;
}

namespace
{
	void Colours(ESatButton S, FLinearColor& Face, FLinearColor& Under, FLinearColor& Word)
	{
		using namespace SatInk;
		switch (S)
		{
		case ESatButton::Coral: Face = Coral; Under = CoralDark; Word = Cream; break;
		case ESatButton::Sea: Face = Sea; Under = SeaDark; Word = Cream; break;
		case ESatButton::Gold: Face = Gold; Under = GoldDark; Word = Ink; break;
		case ESatButton::Violet: Face = Violet; Under = VioletDark; Word = Cream; break;
		case ESatButton::Dark: Face = Slate; Under = Night; Word = Cream; break;
		case ESatButton::Ghost: Face = Hex(0x21404F, 0.35f); Under = Hex(0x0E1C29, 0.25f); Word = Cream; break;
		default: Face = Paper; Under = Tan; Word = Ink; break;
		}
	}
}

bool FSatCanvas::Button(uint32 Id, const FSatRect& R, const FString& Label, ESatButton Style, bool bOn, const FString& IconName, float Px, float Fill)
{
	const bool bClick = Zone(Id, R, bOn);
	const bool bHot = Hot(Id) && bOn;
	const float W = Warm(Id, bHot);
	const bool bPress = bHot && Touch.bHeldDown && Touch.Held == Id;
	FLinearColor Face, Under, Word;
	Colours(Style, Face, Under, Word);
	if (!bOn) { Face = SatInk::Mix(Face, Style == ESatButton::Dark || Style == ESatButton::Ghost ? SatInk::Night : SatInk::Sand, 0.72f); Under = SatInk::Mix(Under, SatInk::Tan, 0.6f); Word = Style == ESatButton::Dark || Style == ESatButton::Ghost ? SatInk::Fade(SatInk::Cream, 0.45f) : SatInk::Soft; }
	const float Deep = Style == ESatButton::Ghost ? 0.f : FMath::Min(5.f, R.H * 0.1f);
	const float Drop = bPress ? Deep * 0.8f : -1.2f * W;
	const float Rad = FMath::Min(12.f, R.H * 0.32f);
	if (Deep > 0.f) Box(FSatRect(R.X, R.Y + Deep, R.W, R.H - Deep), Under, Rad);
	const FSatRect Top(R.X, R.Y + Drop, R.W, R.H - Deep);
	const bool bEdge = Style == ESatButton::Ghost || Style == ESatButton::Paper;
	Box(Top, SatInk::Mix(Face, SatInk::White, (Style == ESatButton::Paper ? 0.42f : 0.f) + 0.16f * W), Rad, Style == ESatButton::Ghost ? SatInk::Hex(0x9FC3CF, 0.35f + 0.4f * W) : bEdge ? SatInk::Mix(SatInk::Tan, SatInk::Ink, 0.25f * W) : SatInk::None, bEdge ? 1.5f : 0.f);
	// how close the purse is to the price
	if (Fill >= 0.f && Fill < 1.f) { PushClip(Top); Box(FSatRect(Top.X, Top.Y, Top.W * Fill, Top.H), SatInk::Hex(0xF0B429, 0.30f), Rad); PopClip(); }
	const float Pic = Px * 1.25f;
	const float Tw = Width(Label, ESatFont::Bold, Px);
	const float Total = Tw + (IconName.IsEmpty() ? 0.f : Pic + (Label.IsEmpty() ? 0.f : Px * 0.4f));
	float X = Top.Cx() - Total * 0.5f;
	if (!IconName.IsEmpty()) { Icon(IconName, X + Pic * 0.5f, Top.Cy(), Pic, Word); X += Pic + Px * 0.4f; }
	Text(Label, X, Top.Cy(), ESatFont::Bold, Px, Word);
	if (bClick) Sound(TEXT("ui_click"), 0.5f);
	return bClick;
}

bool FSatCanvas::Round(uint32 Id, float Cx, float Cy, float Radius, const FString& IconName, ESatButton Style, bool bOn, float IconPx)
{
	const FSatRect R = FSatRect::Mid(Cx, Cy, Radius * 2, Radius * 2);
	const bool bClick = Zone(Id, R, bOn);
	const float W = Warm(Id, Hot(Id) && bOn);
	FLinearColor Face, Under, Word;
	Colours(Style, Face, Under, Word);
	Disc(FVector2f(Cx, Cy + 2.f), Radius, Under);
	Disc(FVector2f(Cx, Cy - W), Radius, SatInk::Mix(Face, SatInk::White, 0.18f * W));
	Icon(IconName, Cx, Cy - W, IconPx > 0.f ? IconPx : Radius * 1.1f, bOn ? Word : SatInk::Fade(Word, 0.4f));
	if (bClick) Sound(TEXT("ui_click"), 0.5f);
	return bClick;
}

bool FSatCanvas::Toggle(uint32 Id, const FSatRect& R, bool bValue)
{
	const bool bClick = Zone(Id, R);
	const float K = Warm(HashCombine(Id, 5u), bValue, 16.f), W = Warm(Id, Hot(Id));
	Box(R, SatInk::Mix(SatInk::Sand, SatInk::Sea, K), R.H * 0.5f, SatInk::Mix(SatInk::Tan, SatInk::SeaDark, K), 2.f);
	Disc(FVector2f(FMath::Lerp(R.X + R.H * 0.5f, R.R() - R.H * 0.5f, K), R.Cy()), R.H * 0.5f - 4.f + W, SatInk::Cream, SatInk::Ink, 1.5f);
	if (bClick) Sound(TEXT("ui_click"), 0.5f, bValue ? 0.9f : 1.15f);
	return bClick;
}

bool FSatCanvas::Slider(uint32 Id, const FSatRect& R, float& Value, float Min, float Max)
{
	Zone(Id, R.Inset(-8.f, -10.f));
	const bool bDrag = Touch.bHeldDown && Touch.Held == Id;
	const float Before = Value;
	if (bDrag) Value = FMath::Clamp(Min + (Touch.Mouse.X - R.X) / FMath::Max(R.W, 1.f) * (Max - Min), Min, Max);
	const float K = FMath::Clamp((Value - Min) / FMath::Max(Max - Min, 1e-6f), 0.f, 1.f), W = Warm(Id, Hot(Id) || bDrag);
	const FSatRect Track = FSatRect(R.X, R.Cy() - 5.f, R.W, 10.f);
	Bar(Track, K, SatInk::Coral, SatInk::Sand);
	Disc(FVector2f(R.X + R.W * K, R.Cy()), 12.f + 2.f * W, SatInk::Cream, SatInk::Ink, 2.5f);
	return !FMath::IsNearlyEqual(Before, Value, 1e-5f);
}

void FSatCanvas::PushClip(const FSatRect& R)
{
	const FSatRect V = Clips.Num() ? R.Clip(Clips.Last()) : R;
	Clips.Add(V);
	Out.PushClip(FSlateClippingZone(At(V.X, V.Y, V.W, V.H)));
}
void FSatCanvas::PopClip() { if (Clips.Num()) { Clips.Pop(); Out.PopClip(); } }

void FSatCanvas::Sound(const TCHAR* Name, float Volume, float Pitch) const { if (USatAudio* A = USatAudio::Get(World)) A->Ui(Name, Volume, Pitch); }
