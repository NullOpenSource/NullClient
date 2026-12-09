#ifndef GAME_CLIENT_NULL_INTRO_H
#define GAME_CLIENT_NULL_INTRO_H

#include <base/vmath.h>

#include <game/client/component.h>

class CUIRect;

/**
 * The start screen: a singularity, and the client's name sitting in front of it.
 *
 * The whole picture is generated - there is no image file behind any of it - so
 * it costs nothing to ship, scales to any resolution without going soft, and can
 * react to the moment it is being looked at. Everything moves off one clock, so
 * the grid, the disc and the wordmark are always describing the same instant.
 *
 * The idea is the name. Null is nothing, and the most interesting nothing there
 * is is the one with a horizon around it: a place where everything that comes
 * near bends towards it, goes faster the closer it gets, and then is simply not
 * there any more. So the background is a lattice being pulled out of shape by
 * something at the centre, matter spiralling in and lighting up as it falls, and
 * a black disc in the middle that is drawn by drawing nothing at all.
 *
 * Deliberately cheap. Every layer is flat-shaded geometry - no shaders, no
 * render targets, no textures - and colours ride along in the vertices, so the
 * entire screen is a handful of draw calls. It runs at the same cost on a laptop
 * that struggles with the menu background map.
 */
class CNullIntro : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }

	/**
	 * Everything behind the menu, drawn full bleed.
	 *
	 * Takes the whole screen rather than the margined rect the menu is laid out
	 * in, because a backdrop with a ten unit border around it is a picture of a
	 * backdrop.
	 */
	void RenderBackdrop(const CUIRect &Screen, float Intensity = 1.0f, vec2 Focus = vec2(0.5f, 0.38f));

	/**
	 * Start-screen backdrop with the opening singularity reveal -> core dissolve ->
	 * scatter transition, smoothly handing off to the live CNullStage vignettes.
	 */
	void RenderStartBackdrop(const CUIRect &Screen, vec2 Focus, float IntroAge, float *pOutStageAlpha);

	/** Just the softly rotating frosted-glass ambient blur orbs, for menus without the full backdrop. */
	void RenderGlassOverlay(const CUIRect &Screen, float Strength = 1.0f);

	/** The wordmark, in the space the old banner image used to occupy. */
	void RenderWordmark(const CUIRect &Where, float Alpha = 1.0f);

	/**
	 * The surface a column of controls sits on, anchored to the left edge.
	 *
	 * Holds its weight under the controls and only then lets go. A gradient that
	 * starts falling from its first pixel reads as a smudge; one that holds and
	 * then goes reads as a surface whose far edge is simply out of shot, which is
	 * what this is meant to be.
	 */
	void RenderPanel(const CUIRect &Where);

	/**
	 * A soft darkening behind a column of buttons.
	 *
	 * The backdrop is busy on purpose and menu buttons are barely more than
	 * tinted glass, so without this the two fight and the text loses. Kept as a
	 * gradient with no edge of its own: a visible panel would read as a second
	 * window sitting on top of the first.
	 */
	/**
	 * One faint line down the right edge of the panel, drawn from the top.
	 *
	 * The panel deliberately has no border - a box outline around half the screen is
	 * a window frame, and this is not a window - but a gradient that fades to nothing
	 * has no edge, and a thing with no edge cannot be seen to arrive. This is the
	 * smallest mark that gives the column somewhere to end.
	 */
	void RenderPanelEdge(const CUIRect &Where, float Reveal);

	void RenderScrim(const CUIRect &Where);

private:
	// Where the hole is and how big it reads, both derived from the screen every
	// frame so nothing here is tied to one resolution.
	vec2 m_Centre = vec2(0.0f, 0.0f);
	float m_Horizon = 1.0f;
	float m_Reach = 1.0f;
	float m_Time = 0.0f;
	// Everything that emits light is scaled by this, so the same picture can be
	// the start screen and then step back and be a wall behind a server list.
	float m_Intensity = 1.0f;
	// Opening collapse/shatter progress:
	//   m_Charge   [0..1] pre-collapse compression & acceleration
	//   m_Dissolve [0..1] implosion, shockwave & outward scatter
	float m_Charge = 0.0f;
	float m_Dissolve = 0.0f;

	void Measure(const CUIRect &Screen, vec2 Focus);

	/** Where a point ends up once the mass at the centre has had its way. */
	vec2 Warp(vec2 Pos) const;

	void DrawField(const CUIRect &Screen);
	void DrawGrid(const CUIRect &Screen);
	/**
	 * A very sparse, very faint field of points, well away from the hole.
	 *
	 * Sparse is the whole design. A starfield overdone stops being depth and becomes
	 * texture, and a texture in the background of a menu is something the eye keeps
	 * going back to. The test is whether they can be counted without trying.
	 */
	/**
	 * One very soft band of light drifting across the whole screen, deepest of all.
	 *
	 * What a background made only of a lattice and a hole is missing is not more
	 * objects - more objects is what every overdone background has - it is the sense
	 * that any of it is being lit. Slow enough that nobody catches it moving, which
	 * is what makes it read as the light changing rather than as something going
	 * past.
	 */
	void DrawSheen(const CUIRect &Screen);
	void DrawGlassBlur(const CUIRect &Screen);

	void DrawStars(const CUIRect &Screen);

	void DrawInfall();
	void DrawDisc();
	void DrawCollapseShockwave();
	void DrawVignette(const CUIRect &Screen);
};

#endif
