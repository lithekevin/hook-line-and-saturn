// The drawing kit of the interface: cards, icons, text, gauges and buttons, painted straight onto the screen every frame.
// Everything is laid out on a virtual canvas 1080 units high, so it looks the same at every resolution.
#pragma once

#include "CoreMinimal.h"
#include "Core/SatTypes.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

enum class ESatFont : uint8 { Medium, Semi, Bold, Extra, Slab, SlabBold, Italic, Head, Title, Num };

/** The palette: old star maps, enamel signs and a paperback almanac. */
namespace SatInk
{
	inline FLinearColor Hex(uint32 C, float A = 1.f) { FLinearColor L = FLinearColor::FromSRGBColor(FColor((uint8)(C >> 16), (uint8)(C >> 8), (uint8)C)); L.A = A; return L; }
	inline FLinearColor Fade(FLinearColor C, float A) { C.A *= A; return C; }
	inline FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float K) { return FMath::Lerp(A, B, FMath::Clamp(K, 0.f, 1.f)); }
	const FLinearColor Night = Hex(0x0E1C29), Deep = Hex(0x142938), Slate = Hex(0x21404F), Line = Hex(0x3C6172);
	const FLinearColor Cream = Hex(0xF6ECD8), Paper = Hex(0xEFE1C6), Sand = Hex(0xDCC9A3), Tan = Hex(0xB59B6E);
	const FLinearColor Ink = Hex(0x26303B), Soft = Hex(0x6E6656), Faint = Hex(0x9A8E77);
	const FLinearColor Coral = Hex(0xE8533F), CoralDark = Hex(0xB2372A), Sea = Hex(0x2FA89C), SeaDark = Hex(0x1F7A72), Gold = Hex(0xF0B429), GoldDark = Hex(0xB9801A), Violet = Hex(0xA878D8), VioletDark = Hex(0x7A4FA8);
	const FLinearColor Good = Hex(0x57B85C), Warn = Hex(0xF08A3C), Bad = Hex(0xE23D3D), Brass = Hex(0xC9A35E);
	const FLinearColor White(1.f, 1.f, 1.f, 1.f), None(0.f, 0.f, 0.f, 0.f);
}

struct FSatRect
{
	float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
	FSatRect() = default;
	FSatRect(float InX, float InY, float InW, float InH) : X(InX), Y(InY), W(InW), H(InH) {}
	static FSatRect Mid(float Cx, float Cy, float W, float H) { return FSatRect(Cx - W * 0.5f, Cy - H * 0.5f, W, H); }
	bool Has(const FVector2f& P) const { return P.X >= X && P.Y >= Y && P.X < X + W && P.Y < Y + H; }
	float R() const { return X + W; }
	float B() const { return Y + H; }
	float Cx() const { return X + W * 0.5f; }
	float Cy() const { return Y + H * 0.5f; }
	FSatRect Inset(float D) const { return FSatRect(X + D, Y + D, W - 2 * D, H - 2 * D); }
	FSatRect Inset(float Dx, float Dy) const { return FSatRect(X + Dx, Y + Dy, W - 2 * Dx, H - 2 * Dy); }
	FSatRect Move(float Dx, float Dy) const { return FSatRect(X + Dx, Y + Dy, W, H); }
	FSatRect Clip(const FSatRect& O) const { const float X0 = FMath::Max(X, O.X), Y0 = FMath::Max(Y, O.Y); return FSatRect(X0, Y0, FMath::Max(0.f, FMath::Min(R(), O.R()) - X0), FMath::Max(0.f, FMath::Min(B(), O.B()) - Y0)); }
};

/** Mouse state and hover animations, kept between frames. */
struct FSatTouch
{
	FVector2f Mouse = FVector2f(-1000.f, -1000.f);
	bool bActive = false;          // the mouse belongs to the interface
	bool bHeldDown = false;
	uint32 Hot = 0;                // under the mouse, found while painting the last frame
	uint32 Next = 0;
	uint32 Held = 0;
	uint32 Clicked = 0;
	uint32 Pending = 0;
	float Wheel = 0.f;
	TMap<uint32, float> Warm;
	TMap<uint32, double> Rolls;
	TMap<uint32, float> Pulses;
	uint32 LastHot = 0;
	struct FSpot { uint32 Id; FSatRect R; };
	TArray<FSpot> Spots;           // everything that can be pressed, in the order of painting
	/** What is under the mouse at this moment. A press asks this, so that a fast move and click cannot miss by a frame. */
	uint32 Under() const { for (int32 i = Spots.Num() - 1; i >= 0; --i) if (Spots[i].R.Has(Mouse)) return Spots[i].Id; return 0; }
};

inline uint32 SatId(const TCHAR* Name, int32 A = 0, int32 B = 0) { const uint32 H = HashCombine(HashCombine(GetTypeHash(FStringView(Name)), GetTypeHash(A)), GetTypeHash(B)); return H ? H : 1; }

enum class ESatButton : uint8 { Coral, Sea, Gold, Violet, Paper, Dark, Ghost };

class FSatCanvas
{
public:
	FSatCanvas(FSatTouch& InTouch, const FGeometry& InGeo, FSlateWindowElementList& InOut, int32 InLayer, float InScale, float InTime, float InDt);

	FSatTouch& Touch;
	const FGeometry& Geo;
	FSlateWindowElementList& Out;
	int32 Layer;
	float Scale;
	float Time;
	float Dt;
	float Alpha = 1.f;
	FVector2f Size;
	/** While true everything goes on one layer: for many small things that do not overlap */
	bool bFlat = false;
	int32 NextLayer() { return bFlat ? Layer : ++Layer; }

	// ---- shapes
	void Box(const FSatRect& R, const FLinearColor& C, float Radius = 0.f, const FLinearColor& Edge = SatInk::None, float EdgeWidth = 0.f);
	void Shadow(const FSatRect& R, float Radius, float Spread = 18.f, float Strength = 0.35f);
	void Gradient(const FSatRect& R, const FLinearColor& From, const FLinearColor& To, bool bVertical = true);
	void Line(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick = 2.f);
	void Path(const TArray<FVector2f>& P, const FLinearColor& C, float Thick = 2.f);
	/** Degrees, 0 is up, clockwise */
	void Arc(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour, float Thick);
	void Pie(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour);
	void Disc(const FVector2f& C, float Radius, const FLinearColor& Colour, const FLinearColor& Edge = SatInk::None, float EdgeWidth = 0.f) { Box(FSatRect::Mid(C.X, C.Y, Radius * 2, Radius * 2), Colour, Radius, Edge, EdgeWidth); }
	/** A disc that fades out towards its edge */
	void Cloud(const FVector2f& C, float Radius, const FLinearColor& Colour);
	void Triangle(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FLinearColor& Colour);
	void Bar(const FSatRect& R, float Frac, const FLinearColor& Fill, const FLinearColor& Back, float Radius = -1.f);

	// ---- pictures
	void Icon(const FString& Name, float Cx, float Cy, float Px, const FLinearColor& C, float Degrees = 0.f);
	void Picture(const FString& Thumb, const FSatRect& R, const FLinearColor& Tint = SatInk::White);

	// ---- words. Y is the middle of the line. Align: 0 left, 1 centre, 2 right. Returns the width.
	float Text(const FString& S, float X, float Y, ESatFont F, float Px, const FLinearColor& C, int32 Align = 0, float Outline = 0.f, const FLinearColor& OutlineColour = SatInk::Night);
	float Width(const FString& S, ESatFont F, float Px) const;
	FVector2f Measure(const FString& S, ESatFont F, float Px) const;
	/** The closest size that is a whole number of pixels on the screen */
	float Snap(float Px) const;
	/** Breaks lines to fit. Returns the height used. */
	float Wrap(const FString& S, const FSatRect& R, ESatFont F, float Px, const FLinearColor& C, int32 Align = 0, float Gap = 1.2f, bool bDraw = true, float Outline = 0.f);
	/** Shrinks the letters until the line fits */
	float Fit(const FString& S, float X, float Y, float MaxW, ESatFont F, float Px, const FLinearColor& C, int32 Align = 0, float Outline = 0.f);

	// ---- composed
	void Card(const FSatRect& R, float Radius = 18.f, bool bDark = false);
	void Plate(const FSatRect& R, float Radius = 12.f, float Strength = 0.72f);
	/** Resource amounts in a row. Returns the width. */
	float Cost(const FSatPurse& P, float X, float Y, float Px, const FSatPurse* Have, bool bDarkBack, int32 Align = 0);
	void Key(const FString& Name, float Cx, float Cy, float Px = 15.f, bool bDark = true);
	void Stars(int32 N, int32 Of, float X, float Y, float Px, const FLinearColor& On, const FLinearColor& Off, int32 Align = 0);

	// ---- touching. Later zones win over earlier ones.
	bool Zone(uint32 Id, const FSatRect& R, bool bOn = true);
	bool Hot(uint32 Id) const { return Touch.Hot == Id; }
	float Warm(uint32 Id, bool bWant, float Rate = 14.f);
	bool Button(uint32 Id, const FSatRect& R, const FString& Label, ESatButton Style, bool bOn = true, const FString& IconName = FString(), float Px = 21.f, float Fill = -1.f);
	bool Round(uint32 Id, float Cx, float Cy, float Radius, const FString& IconName, ESatButton Style, bool bOn = true, float IconPx = -1.f);
	bool Toggle(uint32 Id, const FSatRect& R, bool bValue);
	bool Slider(uint32 Id, const FSatRect& R, float& Value, float Min, float Max);
	/** Everything painted before this no longer reacts */
	void Modal() { Touch.Next = 0; Touch.Spots.Reset(); }
	double Roll(uint32 Id, double Value, float Rate = 9.f);
	/** 1 right after the value went up, fading to 0 */
	float Pulse(uint32 Id, double Value);

	void PushClip(const FSatRect& R);
	void PopClip();
	void Sound(const TCHAR* Name, float Volume = 0.6f, float Pitch = 1.f) const;
	const UObject* World = nullptr;

private:
	FPaintGeometry At(float X, float Y, float W, float H) const;
	TArray<FSatRect> Clips;
};

/** Fonts and brushes, made once */
class FSatArt
{
public:
	static FSatArt& Get();
	FSlateFontInfo Font(ESatFont F, float Px, float Outline = 0.f, const FLinearColor& OutlineColour = SatInk::Night);
	const FSlateBrush* Icon(const FString& Name);
	const FSlateBrush* Thumb(const FString& Name);
	const FSlateBrush* Round(float Radius, const FLinearColor& Edge, float EdgeWidth);
	const FSlateBrush* Plain();
	void Forget();
private:
	TSharedPtr<const FCompositeFont> Fonts[(int32)ESatFont::Num];
	TMap<FString, TSharedPtr<FSlateBrush>> Icons, Thumbs;
	TMap<uint64, TSharedPtr<FSlateBrush>> Rounds;
	TSharedPtr<FSlateBrush> White;
};
