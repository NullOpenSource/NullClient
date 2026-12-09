/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef GAME_CLIENT_COMPONENTS_MENUS_START_H
#define GAME_CLIENT_COMPONENTS_MENUS_START_H

#include <game/client/component.h>
#include <game/client/ui_rect.h>

#include <cstdint>

class CMenusStart : public CComponentInterfaces
{
public:
	void RenderStartMenu(CUIRect MainView);

private:
	bool CheckHotKey(int Key) const;

	/**
	 * How far through arriving this screen is, and which row is being drawn.
	 *
	 * A menu that is simply there the instant it is asked for is a menu that
	 * appears; one whose parts settle into place over a fifth of a second is one
	 * that opens. The difference costs two floats and is most of what separates a
	 * screen that looks made from a screen that looks assembled.
	 *
	 * Staggered by row rather than faded as a block, because a block fade is a
	 * dissolve and a stagger is a sequence: the eye is walked down the column in
	 * the order the column is meant to be read, and by the time it reaches the
	 * bottom the whole thing is already solid.
	 */
	float m_Reveal = 0.0f;
	float m_IntroAge = 0.0f;
	int m_Row = 0;
	int64_t m_LastRender = 0;

	bool m_TriggeredBrowserRefresh = false;
	int64_t m_OnlineSummaryAt = 0;
	int m_OnlineFriends = 0;
	int m_OnlineWar = 0;

	void RefreshOnlineSummary();
	void RenderLastServerCard(const CUIRect &Rect, float Reveal);

	/**
	 * The reveal for the row about to be drawn, and steps to the next one.
	 *
	 * Each row starts a little after the one above it and takes the same time, so
	 * the last lands about a third of a second after the first. Long enough to be a
	 * movement, short enough that nobody waiting to press Play ever waits.
	 */
	float NextRow();

	/** The mark colour: the house accent, or green for a state worth noticing. */
	ColorRGBA MarkColor(bool Flagged) const;

	/**
	 * A button in the client's own language, for the start screen only.
	 *
	 * The generated backdrop behind this screen is the one place the client says
	 * anything about itself, and the stock menu button - a fat rounded slab of
	 * flat grey - was talking over it. This is the same control with the volume
	 * turned down: a dark panel with a squarer edge, and the accent colour as a
	 * mark on the leading edge that grows out of the middle when the pointer
	 * arrives. Nothing about where it is or what it does has changed.
	 *
	 * pFade is the hover state, owned by the caller because there is one per
	 * button and it has to survive between frames. Flagged is the same green the
	 * stock buttons used for "the server is running" and "there is unsaved work".
	 */
	bool DoButton_Null(class CButtonContainer *pId, float *pFade, const char *pText, const CUIRect *pRect, bool Flagged = false, float Reveal = 1.0f);

	/** The same idea at the size of a side link: no panel, just the mark. */
	bool DoButton_NullLink(class CButtonContainer *pId, float *pFade, const char *pText, const CUIRect *pRect, bool Flagged = false, float Reveal = 1.0f);
};

#endif
