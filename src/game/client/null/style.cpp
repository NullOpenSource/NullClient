#include "style.h"

#include <base/math.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>

#include <algorithm>
#include <cmath>

namespace {

ColorRGBA Mix(const ColorRGBA &From, const ColorRGBA &To, float Amount)
{
	return ColorRGBA(
		mix(From.r, To.r, Amount),
		mix(From.g, To.g, Amount),
		mix(From.b, To.b, Amount),
		mix(From.a, To.a, Amount));
}

float Fract(float Value)
{
	return Value - std::floor(Value);
}

// Deterministic, so the same instant looks the same everywhere and a glitch is
// not something that happens differently on two machines.
float Hash(uint32_t Seed)
{
	Seed = (Seed << 13u) ^ Seed;
	Seed = Seed * (Seed * Seed * 15731u + 789221u) + 1376312589u;
	return (float)(Seed & 0x00ffffffu) / (float)0x01000000;
}

} // namespace

ColorRGBA CNullStyle::Accent(float At) const
{
	const ColorRGBA Near = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_NullPathLinerColorNear));
	const ColorRGBA Far = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_NullPathLinerColorFar));
	return Mix(Near, Far, std::clamp(At, 0.0f, 1.0f));
}

void CNullStyle::Surface(const CUIRect &Where, float Alpha, int Corners, float Rounding) const
{
	Where.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, Alpha), Corners, Rounding);
}

void CNullStyle::Mark(const CUIRect &Heading, float Alpha) const
{
	CUIRect Pill = Heading;
	Pill.w = MARK_WIDTH;
	Pill.y = Heading.y + 1.0f;
	Pill.h = std::max(2.0f, Heading.h - 2.0f);
	Pill.Draw(Accent().WithAlpha(Alpha), IGraphics::CORNER_ALL, MARK_WIDTH / 2.0f);
}

void CNullStyle::Switch(const CUIRect &Where, bool On, float Anim) const
{
	const float Radius = Where.h / 2.0f;

	// The track carries the colour, not just the knob. A switch whose only
	// difference between states is where a dot sits is one you have to look at
	// twice; one that changes colour along its whole length is one you can read
	// out of the corner of your eye.
	const ColorRGBA Off(1.0f, 1.0f, 1.0f, 0.13f);
	const ColorRGBA On_ = Accent(0.45f).WithAlpha(0.85f);
	Where.Draw(ColorRGBA(
			   mix(Off.r, On_.r, Anim),
			   mix(Off.g, On_.g, Anim),
			   mix(Off.b, On_.b, Anim),
			   mix(Off.a, On_.a, Anim)),
		IGraphics::CORNER_ALL, Radius);

	CUIRect Knob;
	Knob.w = Where.h - 4.0f;
	Knob.h = Knob.w;
	Knob.y = Where.y + 2.0f;
	Knob.x = Where.x + 2.0f + (Where.w - Knob.w - 4.0f) * Anim;
	Knob.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.45f, 1.0f, Anim)), IGraphics::CORNER_ALL, Knob.w / 2.0f);
}

void CNullStyle::Guide(const CUIRect &Where, float Alpha) const
{
	CUIRect Line = Where;
	Line.w = 1.0f;
	Line.Draw(Accent().WithAlpha(Alpha), IGraphics::CORNER_NONE, 0.0f);
}

void CNullStyle::Rule(const CUIRect &Where, float Speed, float Alpha) const
{
	if(Alpha <= 0.001f)
		return;

	const float Time = LocalTime();

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// More of them, and no overlap between them, which is what the banding was.
	//
	// Each slice used to be drawn half a unit wider than its share so that rounding
	// could not leave a gap - and with a translucent colour, overlapping quads do
	// not merge, they blend twice. So the line had a faint vertical stripe at every
	// one of its seams: seventy-two little lines inside the one line. Laid out from
	// exact edges instead there is nothing to double, and at twice the count each
	// step of the gradient is under a unit wide.
	constexpr int Slices = 160;
	const auto ColorAt = [&](float At) {
		// Wrapped distance, so the highlight leaves one end and arrives at the
		// other without a seam in the middle of the line.
		const float Sweep = Fract(Time * Speed);
		float Delta = std::abs(At - Sweep);
		Delta = std::min(Delta, 1.0f - Delta);
		// A wider, softer travelling highlight. Sharp, it reads as an object sliding
		// along a bar; spread out, it reads as the bar itself being lit - which is
		// the thing that was wanted, and it also hides the last of the stepping.
		const float Highlight = std::exp(-Delta * Delta * 120.0f);

		// Dimmer at the ends, so it is a line and not the top edge of a box.
		const float Taper = std::sin(At * pi);
		ColorRGBA Color = Mix(Accent(0.1f), Accent(0.9f), Highlight);
		Color.a = (0.22f + 0.78f * Highlight) * mix(0.25f, 1.0f, Taper) * Alpha;
		return Color;
	};
	for(int i = 0; i < Slices; i++)
	{
		const float Start = (float)i / Slices;
		const float End = (float)(i + 1) / Slices;
		const ColorRGBA From = ColorAt(Start);
		const ColorRGBA To = ColorAt(End);
		Graphics()->SetColor4(From, To, From, To);
		const float Left = Where.x + Where.w * Start;
		const float Right = Where.x + Where.w * End;
		const IGraphics::CQuadItem Quad(Left, Where.y, Right - Left, Where.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullStyle::Progress(const CUIRect &Where, float Fraction) const
{
	const float Rounding = std::min(3.0f, Where.h / 2.0f);
	Where.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.08f), IGraphics::CORNER_ALL, Rounding);

	const float Filled = std::clamp(Fraction, 0.0f, 1.0f) * Where.w;
	if(Filled < 1.0f)
		return;

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// Drawn in slices so the fill carries the gradient rather than a flat colour,
	// and so the leading edge can be brightest - which is what tells you which way
	// the work is going, and is the only thing a progress bar is for.
	constexpr int Slices = 48;
	for(int i = 0; i < Slices; i++)
	{
		const float Start = (float)i / Slices;
		const float End = (float)(i + 1) / Slices;
		const auto ColorAt = [&](float At) {
			ColorRGBA Color = Accent(mix(0.0f, 0.85f, At));
			Color = Mix(Color, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), std::pow(At, 6.0f) * 0.8f);
			Color.a = 0.95f;
			return Color;
		};
		const ColorRGBA From = ColorAt(Start);
		const ColorRGBA To = ColorAt(End);
		Graphics()->SetColor4(From, To, From, To);
		const IGraphics::CQuadItem Quad(Where.x + Filled * Start, Where.y,
			Filled / Slices + 0.5f, Where.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullStyle::Wordmark(const CUIRect &Where, float Size, bool Glitch, float Alpha) const
{
	if(Alpha <= 0.001f)
		return;

	const float Time = LocalTime();
	const char *pName = "NULL";
	const float Width = TextRender()->TextWidth(Size, pName);
	const float x = Where.x + (Where.w - Width) / 2.0f;
	const float y = Where.y + (Where.h - Size) / 2.0f;

	// On its own schedule, and over before it can be looked at directly. Roughly
	// one every few seconds, which is often enough to notice and rare enough that
	// it never becomes the point.
	const int Frame = (int)std::floor(Time * 3.0f);
	const bool Glitching = Glitch && Hash((uint32_t)Frame * 2654435761u) > 0.86f;
	const float Slip = Glitching ? (Hash((uint32_t)Frame + 17u) - 0.5f) * Size * 0.22f : 0.0f;
	const float Split = Size * 0.022f + std::abs(Slip) * 0.5f;

	TextRender()->TextColor(ColorRGBA(1.0f, 0.16f, 0.42f, 0.55f * Alpha));
	TextRender()->Text(x - Split, y, Size, pName, -1.0f);
	TextRender()->TextColor(ColorRGBA(0.20f, 0.95f, 1.0f, 0.55f * Alpha));
	TextRender()->Text(x + Split, y, Size, pName, -1.0f);

	TextRender()->TextColor(ColorRGBA(1.0f, 1.0f, 1.0f, Alpha));
	TextRender()->Text(x, y, Size, pName, -1.0f);

	// Clipped rather than drawn differently, so it is the same glyphs cut and
	// shifted - which is what the artefact being imitated actually is.
	if(Glitching)
	{
		CUIRect Slice;
		Slice.x = Where.x - Where.w;
		Slice.w = Where.w * 3.0f;
		Slice.y = y + Size * mix(0.25f, 0.62f, Hash((uint32_t)Frame + 91u));
		Slice.h = Size * 0.11f;
		Ui()->ClipEnable(&Slice);
		TextRender()->TextColor(ColorRGBA(0.20f, 0.95f, 1.0f, 0.9f * Alpha));
		TextRender()->Text(x + Slip, y, Size, pName, -1.0f);
		Ui()->ClipDisable();
	}

	TextRender()->TextColor(TextRender()->DefaultTextColor());
}

CUIRect CNullStyle::Underline(const CUIRect &Where, float Size)
{
	// Placed from the wordmark rather than measured by the caller, so the gap
	// between the name and the line under it is the same wherever it is used.
	CUIRect Line;
	Line.w = Where.w + Size * 0.2f;
	Line.x = Where.x - Size * 0.1f;
	// A little further under the name than the glyphs strictly need, because the
	// name has descender room it never uses - measured from the box, the line sat
	// tight against letters that end well above it.
	Line.y = Where.y + (Where.h - Size) / 2.0f + Size * 1.20f;
	Line.h = std::max(1.5f, Size * 0.030f);
	return Line;
}

CUIRect CNullStyle::Dialog(const CUIRect &Screen, float Height) const
{
	// The backdrop first, so a message never appears over whatever the last thing
	// on screen happened to be. Pushed into a corner and dimmed right down: here
	// it is the room the message is standing in, not the thing being read.
	if(g_Config.m_NullMenuBackdrop)
		GameClient()->m_NullIntro.RenderBackdrop(Screen, 0.30f, vec2(0.16f, 0.20f));

	CUIRect Box;
	Box.w = std::clamp(Screen.w * 0.52f, 300.0f, 520.0f);
	Box.h = Height;
	Box.x = Screen.x + (Screen.w - Box.w) / 2.0f;
	Box.y = Screen.y + (Screen.h - Box.h) / 2.0f;

	// A dark panel with one lit edge, not a pale wash.
	//
	// A translucent white box over a moving backdrop is the worst of both: the
	// backdrop shows through it so the words sit on something that is still moving,
	// and the box itself is the brightest thing on the screen. Grounded down, the
	// message is the only lit thing in the frame, which is what a message is for.
	Box.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.80f), IGraphics::CORNER_ALL, 4.0f);

	CUIRect Lit = Box;
	Lit.h = 2.0f;
	Lit.Draw(Accent(0.15f).WithAlpha(0.80f), IGraphics::CORNER_T, 2.0f);

	CUIRect Inner;
	Box.Margin(MARGIN * 1.6f, &Inner);

	// The name small and to the left, then the rule under it. Not centred and not
	// large: this is a signature on a message, and a signature that takes up half
	// the note is not a signature.
	constexpr float NameSize = 15.0f;
	CUIRect Name, Line;
	Inner.HSplitTop(20.0f, &Name, &Inner);
	Mark(Name, 0.9f);
	Name.VSplitLeft(MARK_WIDTH + 8.0f, nullptr, &Name);
	Name.VSplitLeft(TextRender()->TextWidth(NameSize, "NULL"), &Name, nullptr);
	Wordmark(Name, NameSize, false);

	Inner.HSplitTop(MARGIN, nullptr, &Inner);
	Inner.HSplitTop(1.5f, &Line, &Inner);
	Rule(Line);
	Inner.HSplitTop(MARGIN * 1.4f, nullptr, &Inner);

	return Inner;
}
