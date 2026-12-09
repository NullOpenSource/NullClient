#include "intro.h"

#include <base/color.h>
#include <base/math.h>

#include <engine/graphics.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/null/style.h>
#include <game/client/ui.h>

#include <algorithm>
#include <cmath>

namespace {

// The palette. Two colours and their mixtures, which is what keeps a generated
// picture from looking generated: the temptation is to reach for another hue
// every time something needs to stand out, and the result is a fruit bowl.
const ColorRGBA COLOR_DEEP(0.05f, 0.07f, 0.13f, 1.0f); // the space between things
const ColorRGBA COLOR_COLD(0.24f, 0.55f, 0.95f, 1.0f); // far out, barely lit
const ColorRGBA COLOR_HOT(0.75f, 0.92f, 1.0f, 1.0f); // close in, falling fast

// How hard the centre pulls, as a fraction of a point's distance. Past about
// 0.6 the lattice folds through itself and the illusion becomes an artefact.
constexpr float WARP_STRENGTH = 0.62f;

// Lattice spacing and how finely each line is sampled. A line is straight
// between samples, so this is really "how curved is a curve allowed to look".
constexpr float GRID_STEP = 30.0f;
constexpr float GRID_SAMPLE = 9.0f;

// Things falling in. Stateless - a mote's whole life is a function of its index
// and the clock - so there is nothing to seed, nothing to update, and no way for
// two frames to disagree about where anything is.
constexpr int MOTES = 140;
constexpr float MOTE_LIFETIME = 6.5f;

// How many turns the spiral makes on its way in. This was nearly twice as much,
// and the reason that was wrong is worth writing down: the sweep goes as one over
// the radius, so close in the angle moves enormously between one sample and the
// next, and a streak drawn as a straight line between two points a radian apart
// is not a streak at all - it is a chord straight across the picture. Which is
// what the screen was full of.
constexpr float MOTE_SWIRL = 13.0f;

// How far back a streak reaches, and the length it is never allowed to exceed.
// The cap is what actually holds the picture together: the honest arc still gets
// longer as a mote speeds up, it simply stops being able to become a spoke.
constexpr float MOTE_TRAIL = 0.010f;
constexpr float MOTE_MAX_LENGTH = 0.16f; // of the warp's reach

// Where they come from. Small enough that they arrive in the part of the picture
// the eye is already on, rather than crossing the whole screen to get there.
constexpr float MOTE_OUTER = 1.75f; // of the warp's reach

ColorRGBA Mix(const ColorRGBA &From, const ColorRGBA &To, float Amount)
{
	return ColorRGBA(
		mix(From.r, To.r, Amount),
		mix(From.g, To.g, Amount),
		mix(From.b, To.b, Amount),
		mix(From.a, To.a, Amount));
}

// A hash rather than a random number generator, so that mote seventeen is in the
// same place on every machine, every launch, at the same point in the loop.
float Hash(uint32_t Seed)
{
	Seed = (Seed << 13u) ^ Seed;
	Seed = Seed * (Seed * Seed * 15731u + 789221u) + 1376312589u;
	return (float)(Seed & 0x00ffffffu) / (float)0x01000000;
}

float Fract(float Value)
{
	return Value - std::floor(Value);
}

} // namespace

void CNullIntro::Measure(const CUIRect &Screen, vec2 Focus)
{
	// Placed by the caller, and that is the whole point of it being a parameter.
	// Whoever is putting controls on this screen knows where they are going, and
	// the one thing that must never happen is the hole ending up behind them: a
	// lattice being wrung out and a column of menu entries in the same square of
	// screen cannot both be read, however dim either of them is made.
	m_Centre = vec2(Screen.x + Screen.w * Focus.x, Screen.y + Screen.h * Focus.y);
	m_Horizon = Screen.h * 0.075f;
	m_Reach = Screen.h * 0.30f;
	m_Time = LocalTime();
}

vec2 CNullIntro::Warp(vec2 Pos) const
{
	const vec2 Offset = Pos - m_Centre;
	const float Distance = length(Offset);
	if(Distance < 0.001f)
		return Pos;

	// Falls off with the square of distance, so the lattice is undisturbed at the
	// edges of the screen and only bends where the eye is already looking. The
	// breathing is small on purpose - enough that the picture is never quite
	// still, not enough to read as a wobble.
	const float Breath = 1.0f + 0.06f * std::sin(m_Time * 0.6f) + 0.14f * m_Charge;
	const float Falloff = (m_Reach * m_Reach) / (m_Reach * m_Reach + Distance * Distance);
	const float Pull = WARP_STRENGTH * Falloff * Breath * (1.0f - m_Dissolve * 1.45f);
	vec2 Warped = m_Centre + Offset * (1.0f - Pull);
	if(m_Dissolve > 0.001f)
	{
		// Gravitational shockwave ripple + outward left/right scatter as the singularity shatters.
		const float WaveR = m_Reach * (0.25f + 2.35f * m_Dissolve);
		const float Band = (Distance - WaveR) / std::max(1.0f, m_Reach * 0.38f);
		const float Ripple = std::exp(-Band * Band) * (1.0f - m_Dissolve);
		const float Scatter = m_Dissolve * m_Dissolve;
		const float Swirl = std::sin(Pos.y * 0.055f + m_Time * 2.2f) * 0.55f;
		const vec2 OutDir = Offset / Distance;
		const vec2 Tangent(-OutDir.y, OutDir.x);
		const vec2 Push = OutDir * (1.45f * Scatter + 0.55f * Ripple) + Tangent * (0.35f * Scatter) + vec2(Swirl * Scatter, 0.0f);
		Warped += Push * (m_Reach * 1.25f);
	}
	return Warped;
}

void CNullIntro::RenderBackdrop(const CUIRect &Screen, float Intensity, vec2 Focus)
{
	Measure(Screen, Focus);
	m_Intensity = Intensity;
	m_Charge = 0.0f;
	m_Dissolve = 0.0f;

	DrawField(Screen);

	// Soft, slowly rotating frosted-glass ambient orbs in the client's own palette,
	// visible gently on the start screen and drifting behind the translucent panels
	// of Settings / Browser / Demos.
	Graphics()->BlendAdditive();
	DrawGlassBlur(Screen);
	DrawSheen(Screen);
	Graphics()->BlendNormal();

	// The lattice at the bottom, under everything that lives in it. It is the shape
	// of the space rather than a thing in the space, so nothing it contains should
	// ever pass behind it.
	DrawGrid(Screen);

	// Everything that emits light is additive, so overlapping motes pile up into
	// a genuine glow instead of the flat wash that alpha blending gives.
	Graphics()->BlendAdditive();
	DrawStars(Screen);
	DrawInfall();
	Graphics()->BlendNormal();

	DrawDisc();
	DrawVignette(Screen);
}

void CNullIntro::RenderStartBackdrop(const CUIRect &Screen, vec2 Focus, float IntroAge, float *pOutStageAlpha)
{
	Measure(Screen, Focus);
	m_Intensity = 1.0f;

	// Snappy, cinematic singularity opening:
	//   0.00s .. 0.42s : black hole holds cleanly on screen
	//   0.42s .. 0.88s : pre-collapse compression & hot accretion spin-up
	//   0.88s .. 1.92s : core implodes to zero, gravitational shockwave & 14 shattered arcs burst outward, lattice scatters
	//   1.32s .. 1.95s : live CNullStage gameplay vignettes fade in smoothly behind the clearing shockwave
	constexpr float CHARGE_START = 0.42f;
	constexpr float COLLAPSE_START = 0.88f;
	constexpr float SHATTER_DUR = 1.04f;

	const float RawCharge = std::clamp((IntroAge - CHARGE_START) / (COLLAPSE_START - CHARGE_START), 0.0f, 1.0f);
	m_Charge = RawCharge * RawCharge * (3.0f - 2.0f * RawCharge);

	const float RawDissolve = std::clamp((IntroAge - COLLAPSE_START) / SHATTER_DUR, 0.0f, 1.0f);
	// Fast initial burst easing gently into dissipation
	m_Dissolve = 1.0f - (1.0f - RawDissolve) * (1.0f - RawDissolve);

	DrawField(Screen);

	Graphics()->BlendAdditive();
	DrawGlassBlur(Screen);
	DrawSheen(Screen);
	Graphics()->BlendNormal();

	const float SingularityVis = 1.0f - RawDissolve;
	if(SingularityVis > 0.005f)
	{
		m_Intensity = SingularityVis;
		DrawGrid(Screen);
		m_Intensity = 1.0f;
	}

	Graphics()->BlendAdditive();
	DrawStars(Screen);
	if(SingularityVis > 0.005f)
	{
		m_Intensity = SingularityVis;
		DrawInfall();
		m_Intensity = 1.0f;
	}
	Graphics()->BlendNormal();

	if(SingularityVis > 0.005f)
	{
		DrawDisc();
	}
	if(m_Dissolve > 0.002f && m_Dissolve < 0.998f)
	{
		DrawCollapseShockwave();
	}

	DrawVignette(Screen);
	m_Charge = 0.0f;
	m_Dissolve = 0.0f;

	if(pOutStageAlpha)
	{
		const float st = std::clamp((IntroAge - 1.32f) / 0.65f, 0.0f, 1.0f);
		*pOutStageAlpha = st * st * (3.0f - 2.0f * st);
	}
}

void CNullIntro::RenderGlassOverlay(const CUIRect &Screen, float Strength)
{
	m_Intensity = std::clamp(Strength, 0.0f, 1.0f);
	Graphics()->BlendAdditive();
	DrawGlassBlur(Screen);
	Graphics()->BlendNormal();
}

void CNullIntro::DrawField(const CUIRect &Screen)
{
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// A cold wash top to bottom, darkest where the horizon will sit. Two stops
	// would be flat, so the screen is drawn in bands and the colour is evaluated
	// per band against distance from the centre - the same relationship
	// everything else in the picture obeys.
	constexpr int Bands = 24;
	for(int i = 0; i < Bands; i++)
	{
		const float Top = Screen.y + Screen.h * i / Bands;
		const float Bottom = Screen.y + Screen.h * (i + 1) / Bands;

		const auto Shade = [&](float Y) {
			const float Distance = std::abs(Y - m_Centre.y) / Screen.h;
			const float Lift = std::clamp(Distance * 1.4f, 0.0f, 1.0f);
			return Mix(ColorRGBA(0.01f, 0.01f, 0.02f, 1.0f), COLOR_DEEP, Lift);
		};

		Graphics()->SetColor4(Shade(Top), Shade(Top), Shade(Bottom), Shade(Bottom));
		const IGraphics::CQuadItem Quad(Screen.x, Top, Screen.w, Bottom - Top + 0.5f);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::DrawGrid(const CUIRect &Screen)
{
	Graphics()->TextureClear();
	Graphics()->LinesBegin();

	// Brightness is a function of where a segment ended up, not where it started,
	// so the lattice lights up exactly where it is being stretched. That is the
	// whole trick: the geometry says something is there, and the light agrees.
	const auto Shade = [&](vec2 At) {
		const float Distance = distance(At, m_Centre);

		// A dim presence around the hole, so the room has a floor. Tighter than it
		// was: spread across the whole screen it stopped being the space bending
		// near something and became a wireframe backdrop with a menu on it.
		// Quieter than it was. The lattice is the floor of the room, and a floor
		// that can be read line by line has stopped being a floor and become a
		// pattern - which is the one thing a backdrop must not be, since a pattern
		// is something the eye keeps going back to count.
		const float Ambient = 0.014f * std::exp(-Distance / (Screen.h * 0.30f));

		// And a bright band hugging the horizon, where the compression is.
		const float Band = (Distance - m_Horizon * 1.9f) / (m_Horizon * 1.7f);
		// Down again, and the reason is what the lattice was doing to the things
		// inside it. The motes are the only part of this picture that moves; drawn
		// against a lattice bright enough to read line by line they were simply lost
		// in it, and what should have been the one living thing on the screen was
		// invisible. A floor is not supposed to compete with what is standing on it.
		const float Glow = 0.28f * std::exp(-Band * Band);

		// Inside the horizon there is nothing to see, and drawing it anyway
		// leaves a bright smudge behind a disc that is supposed to be a hole.
		const float Inside = std::clamp((Distance - m_Horizon * 0.9f) / (m_Horizon * 0.4f), 0.0f, 1.0f);

		ColorRGBA Color = Mix(COLOR_COLD, COLOR_HOT, std::clamp(Glow, 0.0f, 1.0f));
		Color.a = (Ambient + Glow) * Inside * m_Intensity;
		return Color;
	};

	// Drawn over more than the screen, because the warp drags distant points
	// inwards and a lattice that stops at the edge peels away from it.
	const float Left = Screen.x - Screen.w * 0.35f;
	const float Right = Screen.x + Screen.w * 1.35f;
	const float Top = Screen.y - Screen.h * 0.35f;
	const float Bottom = Screen.y + Screen.h * 1.35f;

	// The lattice drifts rather than sitting still, which reads as depth without
	// anybody having to be told there is any.
	const float Drift = Fract(m_Time * 0.02f) * GRID_STEP;

	// One at a time, deliberately. The colour is copied into the vertices when
	// the segment is handed over, so buffering a batch and setting the colour as
	// they go would give the whole batch whichever colour happened to be set
	// last. It is not a draw call each - they all land in the same vertex buffer
	// and go to the card together at LinesEnd.
	const auto Segment = [&](vec2 From, vec2 To, const ColorRGBA &Color) {
		if(Color.a < 0.004f)
			return;
		Graphics()->SetColor(Color);
		const IGraphics::CLineItem Item(From.x, From.y, To.x, To.y);
		Graphics()->LinesDraw(&Item, 1);
	};

	for(float y = Top + Drift; y <= Bottom; y += GRID_STEP)
	{
		vec2 Previous = Warp(vec2(Left, y));
		for(float x = Left + GRID_SAMPLE; x <= Right; x += GRID_SAMPLE)
		{
			const vec2 Current = Warp(vec2(x, y));
			Segment(Previous, Current, Shade((Previous + Current) * 0.5f));
			Previous = Current;
		}
	}

	for(float x = Left + Drift; x <= Right; x += GRID_STEP)
	{
		vec2 Previous = Warp(vec2(x, Top));
		for(float y = Top + GRID_SAMPLE; y <= Bottom; y += GRID_SAMPLE)
		{
			const vec2 Current = Warp(vec2(x, y));
			Segment(Previous, Current, Shade((Previous + Current) * 0.5f));
			Previous = Current;
		}
	}

	Graphics()->LinesEnd();
}

void CNullIntro::DrawSheen(const CUIRect &Screen)
{
	// Light moving across frosted glass, and it is the deepest thing in the picture.
	//
	// A menu background made only of a lattice and a hole is a diagram. What it is
	// missing is not more objects - more objects is the thing every overdone
	// background has - it is the sense that any of it is being lit by something. One
	// very soft band, drifting slowly enough that nobody catches it moving, gives the
	// whole screen a direction of light and costs a few dozen quads.
	//
	// The numbers are all at the bottom of their useful range on purpose. This is
	// supposed to be the thing you would only notice by turning it off.
	const float Time = LocalTime();

	// Twenty seconds to cross, which is far slower than anything else here. At this
	// speed it reads as the light changing rather than as an object going past, and
	// the difference between those two is the whole effect.
	const float Sweep = Fract(Time * 0.05f) * 2.4f - 0.7f;

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	constexpr int Slices = 56;
	for(int i = 0; i < Slices; i++)
	{
		const float Start = (float)i / Slices;
		const float End = (float)(i + 1) / Slices;

		// Diagonal, because a vertical band on a rectangular screen reads as a seam
		// in the picture. Measured along x plus a share of y, so the band leans.
		const auto Glow = [&](float At) {
			const float Along = At + 0.35f;
			const float Delta = Along - Sweep;
			return 0.030f * std::exp(-Delta * Delta * 7.0f) * m_Intensity;
		};

		const float Left = Screen.x + Screen.w * Start;
		const float Right = Screen.x + Screen.w * End;

		// Brighter at the top and gone by the bottom, so it is light falling into the
		// room rather than a stripe painted on it.
		const ColorRGBA Tint = Mix(GameClient()->m_NullStyle.Accent(0.45f), COLOR_HOT, 0.35f);
		const ColorRGBA Top = ColorRGBA(Tint.r, Tint.g, Tint.b, Glow(Start));
		const ColorRGBA Bottom = ColorRGBA(Tint.r, Tint.g, Tint.b, Glow(Start) * 0.15f);
		const ColorRGBA TopNext = ColorRGBA(Tint.r, Tint.g, Tint.b, Glow(End));
		const ColorRGBA BottomNext = ColorRGBA(Tint.r, Tint.g, Tint.b, Glow(End) * 0.15f);
		Graphics()->SetColor4(Top, TopNext, Bottom, BottomNext);

		const IGraphics::CQuadItem Quad(Left, Screen.y, Right - Left, Screen.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::DrawGlassBlur(const CUIRect &Screen)
{
	// Four wide, softly-feathered elliptical light clouds drifting on slow, independent
	// orbits in the client's own accent palette. Multi-ring Gaussian falloff eliminates
	// hard edges and banding so it reads as ambient light diffused behind frosted glass
	// — subtle on the start screen, and gently alive behind the translucent Settings,
	// Browser and Demos panels.
	const float Time = LocalTime();
	const ColorRGBA ColNear = GameClient()->m_NullStyle.Accent(0.0f);
	const ColorRGBA ColMid = GameClient()->m_NullStyle.Accent(0.48f);
	const ColorRGBA ColFar = GameClient()->m_NullStyle.Accent(1.0f);
	const ColorRGBA ColSoft = Mix(ColMid, COLOR_HOT, 0.28f);

	// Keep the glass blur clearly legible behind translucent menu panels (where
	// m_Intensity is 0.35 and panels cover with ~0.66 dark glass) while staying
	// refined and unobtrusive on the full start screen.
	const float Scale = mix(2.05f, 1.0f, std::clamp(m_Intensity, 0.0f, 1.0f));
	const float BaseDim = std::min(Screen.w, Screen.h);

	struct SBlurOrb
	{
		vec2 m_Anchor; // normalized screen centre of orbit
		vec2 m_Orbit; // normalized orbit radii
		float m_OrbitSpeed; // radians/sec
		float m_OrbitPhase;
		float m_RadiusX; // fraction of BaseDim
		float m_RadiusY; // fraction of BaseDim
		float m_SpinSpeed; // self-rotation speed
		float m_SpinPhase;
		ColorRGBA m_Color;
		float m_Alpha;
	};

	const SBlurOrb aOrbs[] = {
		{vec2(0.28f, 0.34f), vec2(0.18f, 0.14f), 0.17f, 0.4f, 0.54f, 0.38f, 0.11f, 0.3f, ColNear, 0.118f},
		{vec2(0.72f, 0.62f), vec2(0.19f, 0.16f), -0.14f, 2.3f, 0.58f, 0.40f, -0.09f, 1.7f, ColFar, 0.112f},
		{vec2(0.52f, 0.24f), vec2(0.22f, 0.12f), 0.11f, 4.1f, 0.48f, 0.34f, 0.08f, 3.1f, ColMid, 0.095f},
		{vec2(0.46f, 0.74f), vec2(0.16f, 0.13f), -0.19f, 5.2f, 0.46f, 0.32f, -0.13f, 0.9f, ColSoft, 0.072f},
	};

	constexpr int RINGS = 10;
	constexpr int SEGS = 32;

	const auto GaussianFalloff = [](float t) {
		const float Inv = 1.0f - t;
		return std::exp(-t * t * 3.1f) * Inv * Inv;
	};

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	for(const SBlurOrb &Orb : aOrbs)
	{
		const float OrbitAngle = Time * Orb.m_OrbitSpeed + Orb.m_OrbitPhase;
		const vec2 Centre(
			Screen.x + Screen.w * (Orb.m_Anchor.x + std::cos(OrbitAngle) * Orb.m_Orbit.x),
			Screen.y + Screen.h * (Orb.m_Anchor.y + std::sin(OrbitAngle * 0.85f) * Orb.m_Orbit.y));

		const float Breath = 1.0f + 0.07f * std::sin(Time * 0.42f + Orb.m_OrbitPhase);
		const float Rx = BaseDim * Orb.m_RadiusX * Breath;
		const float Ry = BaseDim * Orb.m_RadiusY * Breath;
		const float Spin = Time * Orb.m_SpinSpeed + Orb.m_SpinPhase;
		const float CosS = std::cos(Spin);
		const float SinS = std::sin(Spin);

		const float PeakAlpha = Orb.m_Alpha * Scale;

		const auto PointAt = [&](float RadiusFrac, float Angle) {
			const float Lx = std::cos(Angle) * Rx * RadiusFrac;
			const float Ly = std::sin(Angle) * Ry * RadiusFrac;
			return vec2(
				Centre.x + Lx * CosS - Ly * SinS,
				Centre.y + Lx * SinS + Ly * CosS);
		};

		for(int r = 0; r < RINGS; r++)
		{
			const float t0 = (float)r / RINGS;
			const float t1 = (float)(r + 1) / RINGS;
			const float a0 = PeakAlpha * GaussianFalloff(t0);
			const float a1 = PeakAlpha * GaussianFalloff(t1);
			if(a0 < 0.0005f && a1 < 0.0005f)
				continue;

			const ColorRGBA C0(Orb.m_Color.r, Orb.m_Color.g, Orb.m_Color.b, a0);
			const ColorRGBA C1(Orb.m_Color.r, Orb.m_Color.g, Orb.m_Color.b, a1);
			Graphics()->SetColor4(C0, C0, C1, C1);

			for(int s = 0; s < SEGS; s++)
			{
				const float Ang0 = (float)s * (2.0f * pi / SEGS);
				const float Ang1 = (float)(s + 1) * (2.0f * pi / SEGS);
				const vec2 P00 = PointAt(t0, Ang0);
				const vec2 P01 = PointAt(t0, Ang1);
				const vec2 P10 = PointAt(t1, Ang0);
				const vec2 P11 = PointAt(t1, Ang1);
				const IGraphics::CFreeformItem Quad(P00, P01, P10, P11);
				Graphics()->QuadsDrawFreeform(&Quad, 1);
			}
		}
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::DrawStars(const CUIRect &Screen)
{
	// Sparse on purpose, and small enough to be doubted.
	//
	// A starfield is the easiest thing in the world to overdo, and overdone it stops
	// being depth and becomes noise - a hundred bright points is a texture, and a
	// texture in the background of a menu is something the eye keeps returning to.
	// Forty faint ones across a whole screen is a room with air in it. The test for
	// whether there are too many is whether you can count them without trying.
	//
	// Stateless like everything else here: a star's place and its phase are a
	// function of its index, so there is nothing to seed and no way for two frames
	// to disagree.
	constexpr int STARS = 44;
	const float Time = LocalTime();

	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	for(int i = 0; i < STARS; i++)
	{
		const uint32_t Seed = (uint32_t)i * 2654435761u + 12289u;
		const vec2 At(
			Screen.x + Screen.w * Hash(Seed),
			Screen.y + Screen.h * Hash(Seed + 7919u));

		// Nothing close in. The hole already has the eye; a point of light beside it
		// is competing with the one thing on this screen that is meant to be looked
		// at, and losing.
		const float Clear = distance(At, m_Centre);
		if(Clear < m_Reach * 0.85f)
			continue;

		// Each on its own slow cycle, so they do not breathe together. A field that
		// pulses in unison is a field with a heartbeat, which is a thing nobody puts
		// in a background twice.
		const float Rate = mix(0.25f, 0.65f, Hash(Seed + 4271u));
		const float Phase = Hash(Seed + 3313u) * 2.0f * pi;
		const float Twinkle = 0.55f + 0.45f * std::sin(Time * Rate + Phase);

		// Faint, but not invisible - which is what the first numbers were.
		//
		// These are drawn additively onto something very close to black, and an
		// additive fifth of a dim blue adds about a fiftieth of white. Being sparing
		// with the alpha of an additive thing is not restraint, it is switching it
		// off. The restraint that matters here is the count and the size; the
		// brightness has to be enough to survive the blend.
		const float Size = mix(0.9f, 1.8f, Hash(Seed + 1471u));
		ColorRGBA Color = Mix(COLOR_COLD, COLOR_HOT, Hash(Seed + 8191u));
		Color.a = mix(0.22f, 0.55f, Hash(Seed + 5077u)) * Twinkle * m_Intensity;
		if(Color.a < 0.004f)
			continue;

		Graphics()->SetColor(Color);
		const IGraphics::CQuadItem Star(At.x - Size, At.y - Size, Size * 2.0f, Size * 2.0f);
		Graphics()->QuadsDrawTL(&Star, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::DrawInfall()
{
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	const float Outer = m_Reach * MOTE_OUTER;
	const float MaxLength = m_Reach * MOTE_MAX_LENGTH;

	for(int i = 0; i < MOTES; i++)
	{
		const float Phase = Hash(i * 7919u + 13u);
		const float Lane = Hash(i * 104729u + 71u);
		const float Rate = mix(0.75f, 1.35f, Hash(i * 2749u + 5u));

		// One number carries a mote's entire existence: nought is the moment it
		// appears at the edge, one is the moment it is gone. Wrapping it is what
		// recycles them, and because it is derived from the clock rather than
		// accumulated, a dropped frame moves nothing out of step.
		const float Life = Fract(m_Time / (MOTE_LIFETIME / Rate) + Phase);

		// Falling in, not drifting in. The last tenth of the journey is most of
		// the speed, which is what makes the horizon look like it is pulling
		// rather than like a line things happen to stop at.
		const auto RadiusAt = [&](float At) {
			const float Fall = At * At * At;
			const float BaseR = mix(Outer, m_Horizon * 0.92f, std::clamp(Fall, 0.0f, 1.0f));
			return BaseR + m_Dissolve * m_Dissolve * m_Reach * (1.4f + Rate * 0.6f);
		};

		// Angular momentum: the tighter the orbit the faster the sweep, so the
		// paths wind up into a spiral on their own rather than being drawn as one.
		const auto AngleAt = [&](float At) {
			const float Radius = RadiusAt(At);
			return Lane * 2.0f * pi + MOTE_SWIRL * (m_Horizon / Radius) + m_Time * 0.12f;
		};

		const float Radius = RadiusAt(Life);
		const float Angle = AngleAt(Life);
		const vec2 Head = m_Centre + vec2(std::cos(Angle), std::sin(Angle)) * Radius;

		// The streak is where the mote was a moment ago, so it lengthens by
		// itself as the thing speeds up. No separate notion of a trail.
		const float Was = std::max(0.0f, Life - MOTE_TRAIL);
		const float WasAngle = AngleAt(Was);
		const float WasRadius = RadiusAt(Was);
		vec2 Tail = m_Centre + vec2(std::cos(WasAngle), std::sin(WasAngle)) * WasRadius;

		// Fades up out of nothing at the edge and is snuffed out at the horizon,
		// so nothing ever pops into or out of existence in plain sight.
		const float Arrive = std::clamp(Life * 6.0f, 0.0f, 1.0f);
		const float Vanish = std::clamp((1.0f - Life) * 9.0f, 0.0f, 1.0f);
		const float Heat = std::clamp(Life * 1.3f, 0.0f, 1.0f);

		// And held to the part of the picture the hole is actually in. Motes
		// spread evenly over the whole screen are not an accretion, they are
		// scattered light, and against a menu they are noise the eye has to work
		// past on its way to a word it is trying to read.
		const float Fringe = std::clamp((Outer * 0.92f - Radius) / (Outer * 0.30f), 0.0f, 1.0f);

		ColorRGBA Color = Mix(COLOR_COLD, COLOR_HOT, Heat);
		Color.a = 0.17f * Arrive * Vanish * Fringe * mix(0.45f, 1.0f, Heat) * m_Intensity;
		if(Color.a < 0.004f)
			continue;
		Graphics()->SetColor(Color);

		vec2 Along = Head - Tail;
		float Length = length(Along);
		if(Length < 0.001f)
			continue;

		// A straight line between two points a radian apart is a chord across the
		// picture, not a trail. Shortened towards the head rather than skipped, so
		// the fastest motes still read as the fastest - they just cannot turn into
		// spokes on the way.
		if(Length > MaxLength)
		{
			Tail = Head - Along * (MaxLength / Length);
			Along = Head - Tail;
			Length = MaxLength;
		}

		const vec2 Across = vec2(-Along.y, Along.x) / Length * mix(0.5f, 1.6f, Heat);

		const IGraphics::CFreeformItem Streak(
			Tail + Across, Head + Across,
			Tail - Across, Head - Across);
		Graphics()->QuadsDrawFreeform(&Streak, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::DrawDisc()
{
	Graphics()->TextureClear();

	// The rim first, additively, so it sits on top of whatever fell past it.
	// During pre-collapse charge it accelerates and compresses slightly; during shatter it
	// breaks into 14 curving luminous shards flung out on tangential trajectories.
	const ColorRGBA AccentNear = GameClient()->m_NullStyle.Accent(0.20f);
	const float ChargeCompress = 1.0f - 0.16f * m_Charge * (1.0f - m_Dissolve);
	const float RimFade = (1.0f - m_Dissolve) * (1.0f - m_Dissolve);
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();
	constexpr int Segments = 98;
	constexpr int ShardCount = 14;
	for(int i = 0; i < Segments; i++)
	{
		const int Shard = (i * ShardCount) / Segments;
		const float ShardSeed = Hash((uint32_t)Shard * 977u + 31u);
		const float ShardSpin = (ShardSeed - 0.5f) * 1.4f * m_Dissolve;
		const float ShardPush = m_Dissolve * m_Dissolve * m_Reach * (0.55f + ShardSeed * 1.15f);
		const float ShardMidAng = 2.0f * pi * ((float)Shard + 0.5f) / ShardCount + m_Dissolve * 0.65f;
		const vec2 ShardOffset = vec2(std::cos(ShardMidAng), std::sin(ShardMidAng)) * ShardPush +
			vec2(-std::sin(ShardMidAng), std::cos(ShardMidAng)) * (ShardPush * 0.45f * (Shard % 2 == 0 ? 1.0f : -1.0f));

		const float Angle = 2.0f * pi * i / Segments + ShardSpin;
		const float Next = 2.0f * pi * (i + 1) / Segments + ShardSpin;
		const vec2 Direction(std::cos(Angle), std::sin(Angle));
		const vec2 NextDirection(std::cos(Next), std::sin(Next));

		const float Facing = 0.5f + 0.5f * std::cos(Angle - m_Time * (0.35f + 2.4f * m_Charge));
		const float Brightness = mix(0.20f, 1.0f, Facing * Facing);

		ColorRGBA BaseCol = Mix(COLOR_COLD, AccentNear, 0.35f + 0.45f * m_Charge);
		ColorRGBA Color = Mix(BaseCol, COLOR_HOT, std::clamp(Facing + 0.35f * m_Charge, 0.0f, 1.0f));
		Color.a = (0.55f + 0.38f * m_Charge) * Brightness * m_Intensity * RimFade;
		Graphics()->SetColor(Color);

		const float Inner = m_Horizon * 1.02f * ChargeCompress;
		const float Outer = m_Horizon * (1.10f + 0.08f * Brightness + 0.06f * m_Charge) * ChargeCompress;
		const IGraphics::CFreeformItem Item(
			m_Centre + ShardOffset + Direction * Outer, m_Centre + ShardOffset + NextDirection * Outer,
			m_Centre + ShardOffset + Direction * Inner, m_Centre + ShardOffset + NextDirection * Inner);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	}
	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();

	// And then the hole itself: compresses during charge, then implodes cleanly to zero.
	const float CoreVis = std::clamp(1.0f - m_Dissolve * 2.2f, 0.0f, 1.0f);
	const float CoreR = m_Horizon * ChargeCompress * (CoreVis * CoreVis);
	if(CoreVis <= 0.005f)
		return;

	Graphics()->QuadsBegin();
	for(int i = 0; i < Segments; i++)
	{
		const float Angle = 2.0f * pi * i / Segments;
		const float Next = 2.0f * pi * (i + 1) / Segments;
		const vec2 Direction(std::cos(Angle), std::sin(Angle));
		const vec2 NextDirection(std::cos(Next), std::sin(Next));

		constexpr int Rings = 5;
		for(int r = 0; r < Rings; r++)
		{
			const float From = CoreR * (1.0f - 0.09f * r);
			const float To = CoreR * (1.0f - 0.09f * (r + 1));
			Graphics()->SetColor(ColorRGBA(0.0f, 0.0f, 0.0f, (r == 0 ? 0.55f : 1.0f) * CoreVis));
			const IGraphics::CFreeformItem Item(
				m_Centre + Direction * From, m_Centre + NextDirection * From,
				m_Centre + Direction * To, m_Centre + NextDirection * To);
			Graphics()->QuadsDrawFreeform(&Item, 1);
		}
	}

	Graphics()->SetColor(ColorRGBA(0.0f, 0.0f, 0.0f, CoreVis));
	for(int i = 0; i < Segments; i++)
	{
		const float Angle = 2.0f * pi * i / Segments;
		const float Next = 2.0f * pi * (i + 1) / Segments;
		const float Radius = CoreR * 0.56f;
		const IGraphics::CFreeformItem Item(
			m_Centre, m_Centre,
			m_Centre + vec2(std::cos(Angle), std::sin(Angle)) * Radius,
			m_Centre + vec2(std::cos(Next), std::sin(Next)) * Radius);
		Graphics()->QuadsDrawFreeform(&Item, 1);
	}
	Graphics()->QuadsEnd();
}

void CNullIntro::DrawCollapseShockwave()
{
	// Dual-ring chromatic gravitational lensing shockwave + brief core implosion flash.
	const float d = m_Dissolve;
	const float Fade = (1.0f - d) * (1.0f - d);
	const ColorRGBA AccentNear = GameClient()->m_NullStyle.Accent(0.15f);
	const ColorRGBA AccentFar = GameClient()->m_NullStyle.Accent(0.85f);

	Graphics()->TextureClear();
	Graphics()->BlendAdditive();
	Graphics()->QuadsBegin();

	// Brief core implosion flash right as the event horizon pinches shut
	const float Flash = std::exp(-((d - 0.14f) * (d - 0.14f)) / 0.012f);
	if(Flash > 0.01f)
	{
		constexpr int HaloRings = 5;
		constexpr int HaloSegs = 28;
		const float MaxR = m_Horizon * (1.6f + 1.4f * d);
		for(int r = 0; r < HaloRings; r++)
		{
			const float t0 = (float)r / HaloRings;
			const float t1 = (float)(r + 1) / HaloRings;
			const float a0 = 0.55f * Flash * (1.0f - t0) * (1.0f - t0);
			const float a1 = 0.55f * Flash * (1.0f - t1) * (1.0f - t1);
			const ColorRGBA C0 = Mix(COLOR_HOT, AccentNear, t0 * 0.6f).WithAlpha(a0);
			const ColorRGBA C1 = Mix(COLOR_HOT, AccentNear, t1 * 0.6f).WithAlpha(a1);
			Graphics()->SetColor4(C0, C0, C1, C1);
			for(int s = 0; s < HaloSegs; s++)
			{
				const float a = (float)s * (2.0f * pi / HaloSegs);
				const float b = (float)(s + 1) * (2.0f * pi / HaloSegs);
				const vec2 D0(std::cos(a), std::sin(a));
				const vec2 D1(std::cos(b), std::sin(b));
				const IGraphics::CFreeformItem Q(
					m_Centre + D0 * (MaxR * t0), m_Centre + D1 * (MaxR * t0),
					m_Centre + D0 * (MaxR * t1), m_Centre + D1 * (MaxR * t1));
				Graphics()->QuadsDrawFreeform(&Q, 1);
			}
		}
	}

	// Expanding dual-band gravitational wave (lead crisp ring + trailing accent echo)
	const auto DrawWaveRing = [&](float Radius, float HalfThick, ColorRGBA Col, float Alpha) {
		if(Alpha <= 0.002f || Radius <= 1.0f)
			return;
		constexpr int Segs = 72;
		const float Inner = std::max(0.0f, Radius - HalfThick);
		const float Outer = Radius + HalfThick;
		const ColorRGBA MidC = Col.WithAlpha(Alpha);
		const ColorRGBA ZeroC = Col.WithAlpha(0.0f);
		for(int s = 0; s < Segs; s++)
		{
			const float a0 = (float)s * (2.0f * pi / Segs);
			const float a1 = (float)(s + 1) * (2.0f * pi / Segs);
			const vec2 D0(std::cos(a0), std::sin(a0));
			const vec2 D1(std::cos(a1), std::sin(a1));
			// Inner feathered ramp
			Graphics()->SetColor4(ZeroC, ZeroC, MidC, MidC);
			const IGraphics::CFreeformItem QIn(m_Centre + D0 * Inner, m_Centre + D1 * Inner, m_Centre + D0 * Radius, m_Centre + D1 * Radius);
			Graphics()->QuadsDrawFreeform(&QIn, 1);
			// Outer feathered ramp
			Graphics()->SetColor4(MidC, MidC, ZeroC, ZeroC);
			const IGraphics::CFreeformItem QOut(m_Centre + D0 * Radius, m_Centre + D1 * Radius, m_Centre + D0 * Outer, m_Centre + D1 * Outer);
			Graphics()->QuadsDrawFreeform(&QOut, 1);
		}
	};

	const float LeadR = m_Horizon * 0.8f + m_Reach * 2.25f * d;
	const float EchoR = m_Horizon * 0.5f + m_Reach * 1.65f * d;
	DrawWaveRing(LeadR, m_Horizon * (0.28f + 0.55f * d), Mix(COLOR_HOT, AccentNear, 0.45f), 0.34f * Fade);
	DrawWaveRing(EchoR, m_Horizon * (0.22f + 0.42f * d), AccentFar, 0.22f * Fade);

	// 24 radial sparks ejected tangentially as the event horizon shatters
	for(int i = 0; i < 24; i++)
	{
		const float Seed = Hash((uint32_t)i * 4219u + 73u);
		const float BaseAng = (float)i * (2.0f * pi / 24.0f) + Seed * 0.25f;
		const float Spd = 0.85f + Seed * 1.35f;
		const float RHead = m_Horizon * 0.9f + m_Reach * 1.95f * d * Spd;
		const float RTail = std::max(0.0f, RHead - m_Horizon * (0.35f + 0.45f * (1.0f - d)));
		const float Swirl = d * 0.45f * (i % 2 == 0 ? 1.0f : -1.0f);
		const vec2 Head = m_Centre + vec2(std::cos(BaseAng + Swirl), std::sin(BaseAng + Swirl)) * RHead;
		const vec2 Tail = m_Centre + vec2(std::cos(BaseAng + Swirl * 0.7f), std::sin(BaseAng + Swirl * 0.7f)) * RTail;
		const vec2 Along = Head - Tail;
		const float Len = length(Along);
		if(Len < 0.5f)
			continue;
		const vec2 Across = vec2(-Along.y, Along.x) / Len * (1.1f * (1.0f - d * 0.5f));
		const ColorRGBA CHead = Mix(COLOR_HOT, AccentNear, Seed).WithAlpha(0.75f * Fade);
		const ColorRGBA CTail = CHead.WithAlpha(0.0f);
		Graphics()->SetColor4(CTail, CHead, CTail, CHead);
		const IGraphics::CFreeformItem Streak(Tail + Across, Head + Across, Tail - Across, Head - Across);
		Graphics()->QuadsDrawFreeform(&Streak, 1);
	}

	Graphics()->QuadsEnd();
	Graphics()->BlendNormal();
}

void CNullIntro::DrawVignette(const CUIRect &Screen)
{
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// Corners pulled down, so the eye is sent to the middle and the menu text
	// along the edges has something quiet to sit on.
	constexpr float Depth = 0.55f;
	const float Band = Screen.h * 0.30f;
	const ColorRGBA Dark(0.0f, 0.0f, 0.0f, Depth);
	const ColorRGBA Clear(0.0f, 0.0f, 0.0f, 0.0f);

	Graphics()->SetColor4(Dark, Dark, Clear, Clear);
	const IGraphics::CQuadItem TopBand(Screen.x, Screen.y, Screen.w, Band);
	Graphics()->QuadsDrawTL(&TopBand, 1);

	Graphics()->SetColor4(Clear, Clear, Dark, Dark);
	const IGraphics::CQuadItem BottomBand(Screen.x, Screen.y + Screen.h - Band, Screen.w, Band);
	Graphics()->QuadsDrawTL(&BottomBand, 1);

	const float Side = Screen.w * 0.22f;
	Graphics()->SetColor4(Dark, Clear, Dark, Clear);
	const IGraphics::CQuadItem LeftBand(Screen.x, Screen.y, Side, Screen.h);
	Graphics()->QuadsDrawTL(&LeftBand, 1);

	Graphics()->SetColor4(Clear, Dark, Clear, Dark);
	const IGraphics::CQuadItem RightBand(Screen.x + Screen.w - Side, Screen.y, Side, Screen.h);
	Graphics()->QuadsDrawTL(&RightBand, 1);

	Graphics()->QuadsEnd();
}

void CNullIntro::RenderPanel(const CUIRect &Where)
{
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	constexpr int Slices = 40;
	const auto Shade = [](float At) {
		const float Fall = std::clamp((At - 0.58f) / 0.42f, 0.0f, 1.0f);
		return ColorRGBA(0.0f, 0.0f, 0.0f, 0.74f * (1.0f - Fall * Fall));
	};
	for(int i = 0; i < Slices; i++)
	{
		const float Start = (float)i / Slices;
		const float End = (float)(i + 1) / Slices;
		const ColorRGBA From = Shade(Start);
		const ColorRGBA To = Shade(End);
		Graphics()->SetColor4(From, To, From, To);
		// Exact edges rather than a slice widened to cover rounding. A translucent
		// quad drawn over its neighbour does not merge with it, it blends twice - so
		// the overlap that was there to close gaps was instead drawing forty faint
		// vertical lines down the panel.
		const float Left = Where.x + Where.w * Start;
		const float Right = Where.x + Where.w * End;
		const IGraphics::CQuadItem Quad(Left, Where.y, Right - Left, Where.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::RenderPanelEdge(const CUIRect &Where, float Reveal)
{
	if(Reveal <= 0.001f)
		return;

	// A hairline down the right edge of the panel, drawn from the top as the screen
	// arrives.
	//
	// The panel has no border anywhere, which is right - a box outline around half
	// the screen is a window frame, and this is not a window. But a gradient that
	// fades to nothing has no edge at all, and something with no edge cannot be seen
	// to arrive. One faint line, brightest at the top and gone by the bottom, is
	// enough to say where the column ends without drawing a wall around it.
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	constexpr int Slices = 48;
	const int Drawn = std::max(1, (int)(Slices * Reveal));
	for(int i = 0; i < Drawn; i++)
	{
		const float Start = (float)i / Slices;
		const float End = (float)(i + 1) / Slices;

		// Faded out towards the bottom, so it is a highlight catching the top of an
		// edge rather than a rule ending abruptly in the middle of nothing.
		const auto Shade = [](float At) {
			return ColorRGBA(0.55f, 0.72f, 1.0f, 0.10f * (1.0f - At) * (1.0f - At));
		};
		const ColorRGBA From = Shade(Start);
		const ColorRGBA To = Shade(End);
		Graphics()->SetColor4(From, From, To, To);

		const float Top = Where.y + Where.h * Start;
		const float Bottom = Where.y + Where.h * End;
		const IGraphics::CQuadItem Quad(Where.x + Where.w - 1.0f, Top, 1.0f, Bottom - Top);
		Graphics()->QuadsDrawTL(&Quad, 1);
	}

	Graphics()->QuadsEnd();
}

void CNullIntro::RenderScrim(const CUIRect &Where)
{
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();

	// Fades in from both sides rather than starting somewhere, so there is no
	// edge to notice. Three columns: dark through the middle, nothing at the far
	// left and right.
	const ColorRGBA Dark(0.0f, 0.0f, 0.0f, 0.45f);
	const ColorRGBA Clear(0.0f, 0.0f, 0.0f, 0.0f);
	const float Feather = Where.w * 0.35f;

	Graphics()->SetColor4(Clear, Dark, Clear, Dark);
	const IGraphics::CQuadItem Left(Where.x - Feather, Where.y, Feather, Where.h);
	Graphics()->QuadsDrawTL(&Left, 1);

	Graphics()->SetColor4(Dark, Dark, Dark, Dark);
	const IGraphics::CQuadItem Middle(Where.x, Where.y, Where.w, Where.h);
	Graphics()->QuadsDrawTL(&Middle, 1);

	Graphics()->SetColor4(Dark, Clear, Dark, Clear);
	const IGraphics::CQuadItem Right(Where.x + Where.w, Where.y, Feather, Where.h);
	Graphics()->QuadsDrawTL(&Right, 1);

	Graphics()->QuadsEnd();
}

void CNullIntro::RenderWordmark(const CUIRect &Where, float Alpha)
{
	// The name and the line under it are both pieces of the shared language now,
	// so all that is decided here is how large they are and whether the glitch is
	// wanted - which on the start screen it very much is. The drawing itself was
	// lifted out wholesale: a loading screen signing itself in a slightly
	// different hand is exactly the kind of thing a house style exists to stop.
	const float Size = Where.h * 0.72f;
	GameClient()->m_NullStyle.Wordmark(Where, Size, true, Alpha);
	GameClient()->m_NullStyle.Rule(CNullStyle::Underline(Where, Size), 0.35f, Alpha);
}
