/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "ui_listbox.h"

#include <base/color.h>
#include <base/math.h>
#include <base/vmath.h>

#include <engine/config.h>
#include <engine/shared/config.h>

#include <game/localization.h>

#include <algorithm>

namespace {

/**
 * The house accent, read the same way CNullStyle reads it.
 *
 * Looked up here rather than reached for, because a listbox belongs to the engine's
 * UI and has no route to the game client. Two lines of the same lookup is a smaller
 * price than a dependency in that direction, and since it is the same two config
 * values the colour cannot drift apart from the rest of the client.
 */
ColorRGBA Accent(float At)
{
	const ColorRGBA Near = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_NullPathLinerColorNear));
	const ColorRGBA Far = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_NullPathLinerColorFar));
	const float t = std::clamp(At, 0.0f, 1.0f);
	return ColorRGBA(mix(Near.r, Far.r, t), mix(Near.g, Far.g, t), mix(Near.b, Far.b, t), 1.0f);
}

/**
 * The mark on the leading edge of a row, which is this client's word for "this one".
 *
 * Grown from the middle rather than run corner to corner: a straight bar meeting a
 * rounded box is two shapes disagreeing about where the edge is, and it reads as a
 * mistake. It is the same gesture the start screen and the settings headings use, so
 * a selected row is recognisably the same idea as a selected anything else.
 */
void EdgeMark(const CUIRect &Row, float Grow, const ColorRGBA &Color)
{
	CUIRect Mark = Row;
	Mark.w = 2.0f;
	Mark.y += Mark.h * (1.0f - Grow) * 0.5f;
	Mark.h *= Grow;
	Mark.Draw(Color, IGraphics::CORNER_ALL, Mark.w / 2.0f);
}

} // namespace

CListBox::CListBox()
{
	Reset();
}

void CListBox::Reset()
{
	m_ListBoxView = m_RowView = CUIRect{0.0f, 0.0f, 0.0f, 0.0f};
	m_ListBoxUpdateScroll = false;
	m_ScrollbarShown = false;
	m_AutoSpacing = 0.0f;
	m_ScrollRegion.Reset();
	m_ScrollbarWidth = 20.0f;
	m_ScrollbarMargin = 5.0f;
	m_HasHeader = false;
	m_Active = true;
}

void CListBox::DoHeader(const CUIRect *pRect, const char *pTitle, float HeaderHeight, float Spacing)
{
	CUIRect View = *pRect;
	CUIRect Header;

	// background
	View.HSplitTop(HeaderHeight + Spacing, &Header, nullptr);
	Header.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.15f), m_BackgroundCorners & IGraphics::CORNER_T, 5.0f);

	// draw header
	View.HSplitTop(HeaderHeight, &Header, &View);
	Ui()->DoLabel(&Header, pTitle, Header.h * CUi::ms_FontmodHeight * 0.8f, TEXTALIGN_MC);

	// One hairline under the title, in the accent, tapered away at both ends.
	//
	// A heading with no edge floats on the list it is heading; a full-width rule
	// boxes it in. Tapered, it reads as underlining a word rather than drawing a
	// border - which is the difference between a heading and the top row of a table.
	{
		constexpr int Slices = 24;
		for(int i = 0; i < Slices; i++)
		{
			const float At = ((float)i + 0.5f) / Slices;
			CUIRect Slice;
			Slice.x = Header.x + Header.w * ((float)i / Slices);
			Slice.w = Header.w / Slices + 0.5f;
			Slice.h = 1.0f;
			Slice.y = Header.y + Header.h - 1.0f;
			Slice.Draw(Accent(0.5f).WithAlpha(0.22f * std::sin(At * pi)), IGraphics::CORNER_NONE, 0.0f);
		}
	}

	View.HSplitTop(Spacing, &Header, &View);

	// setup the variables
	m_ListBoxView = View;
	m_HasHeader = true;
}

void CListBox::DoSpacing(float Spacing)
{
	CUIRect View = m_ListBoxView;
	View.HSplitTop(Spacing, nullptr, &View);
	m_ListBoxView = View;
}

void CListBox::DoStart(float RowHeight, int NumItems, int ItemsPerRow, int RowsPerScroll, int SelectedIndex, const CUIRect *pRect, bool Background, int BackgroundCorners, bool ForceShowScrollbar)
{
	CUIRect View;
	if(pRect)
		View = *pRect;
	else
		View = m_ListBoxView;

	// background
	m_BackgroundCorners = BackgroundCorners;
	if(Background)
		View.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.15f), m_BackgroundCorners & (m_HasHeader ? IGraphics::CORNER_B : IGraphics::CORNER_ALL), 5.0f);

	// setup the variables
	m_ListBoxView = View;
	m_RowView = {};
	m_ListBoxSelectedIndex = SelectedIndex;
	m_ListBoxNewSelected = SelectedIndex;
	m_ListBoxNewSelOffset = 0;
	m_ListBoxItemIndex = 0;
	m_ListBoxRowHeight = RowHeight;
	m_ListBoxNumItems = NumItems;
	m_ListBoxItemsPerRow = ItemsPerRow;
	m_ListBoxItemActivated = false;
	m_ListBoxItemSelected = false;

	// handle input
	if(m_Active && !Input()->ModifierIsPressed() && !Input()->ShiftIsPressed() && !Input()->AltIsPressed())
	{
		if(Ui()->ConsumeHotkey(CUi::HOTKEY_DOWN))
			m_ListBoxNewSelOffset += m_ListBoxItemsPerRow;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_UP))
			m_ListBoxNewSelOffset -= m_ListBoxItemsPerRow;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_RIGHT) && m_ListBoxItemsPerRow > 1)
			m_ListBoxNewSelOffset += 1;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_LEFT) && m_ListBoxItemsPerRow > 1)
			m_ListBoxNewSelOffset -= 1;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_PAGE_UP))
			m_ListBoxNewSelOffset = -ItemsPerRow * RowsPerScroll * 4;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_PAGE_DOWN))
			m_ListBoxNewSelOffset = ItemsPerRow * RowsPerScroll * 4;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_HOME))
			m_ListBoxNewSelOffset = 1 - m_ListBoxNumItems;
		else if(Ui()->ConsumeHotkey(CUi::HOTKEY_END))
			m_ListBoxNewSelOffset = m_ListBoxNumItems - 1;
	}

	// setup the scrollbar
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollbarThickness = ScrollbarWidthMax();
	ScrollParams.m_ScrollbarMargin = ScrollbarMargin();
	ScrollParams.m_ScrollUnit = (m_ListBoxRowHeight + m_AutoSpacing) * RowsPerScroll;
	ScrollParams.m_ForceShowScrollbar = ForceShowScrollbar;
	m_ScrollRegion.Begin(&m_ListBoxView, &ScrollParams);
}

CListboxItem CListBox::DoNextRow()
{
	CListboxItem Item = {};

	if(m_ListBoxItemIndex % m_ListBoxItemsPerRow == 0)
		m_ListBoxView.HSplitTop(m_ListBoxRowHeight, &m_RowView, &m_ListBoxView);
	m_ScrollRegion.AddRect(m_RowView);
	if(m_ListBoxUpdateScroll && m_ListBoxSelectedIndex == m_ListBoxItemIndex)
	{
		m_ScrollRegion.ScrollHere(CScrollRegion::SCROLLHERE_KEEP_IN_VIEW);
		m_ListBoxUpdateScroll = false;
	}

	m_RowView.VSplitLeft(m_RowView.w / (m_ListBoxItemsPerRow - m_ListBoxItemIndex % m_ListBoxItemsPerRow), &Item.m_Rect, &m_RowView);

	Item.m_Selected = m_ListBoxSelectedIndex == m_ListBoxItemIndex;
	Item.m_Visible = !m_ScrollRegion.RectClipped(Item.m_Rect);

	m_ListBoxItemIndex++;
	return Item;
}

CListboxItem CListBox::DoNextItem(const void *pId, bool Selected, float CornerRadius)
{
	if(m_AutoSpacing > 0.0f && m_ListBoxItemIndex > 0)
		DoSpacing(m_AutoSpacing);

	const int ThisItemIndex = m_ListBoxItemIndex;
	if(Selected)
	{
		if(m_ListBoxSelectedIndex == m_ListBoxNewSelected)
			m_ListBoxNewSelected = ThisItemIndex;
		m_ListBoxSelectedIndex = ThisItemIndex;
	}

	CListboxItem Item = DoNextRow();
	const int ItemClicked = Item.m_Visible ? Ui()->DoButtonLogic(pId, 0, &Item.m_Rect, BUTTONFLAG_LEFT) : 0;
	if(ItemClicked)
	{
		m_ListBoxNewSelected = ThisItemIndex;
		m_ListBoxItemSelected = true;
		m_Active = true;
	}

	// process input, regard selected index
	if(m_ListBoxNewSelected == ThisItemIndex)
	{
		if(m_Active)
		{
			if(Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || (ItemClicked == 1 && Ui()->DoDoubleClickLogic(pId)))
			{
				m_ListBoxItemActivated = true;
				Ui()->SetActiveItem(nullptr);
			}
		}

		// Dark ground and a mark, rather than a pale slab.
		//
		// A white wash over a row is the loudest thing a dark window can contain, and
		// it is also the gesture a greyed-out control uses - so the stock list says
		// "this is the one" in the same breath it says "this is unavailable". Ground
		// the row DOWN instead and put the colour on its edge: the row stays readable,
		// the selection is unmistakable, and nothing has to shout.
		Item.m_Rect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, m_Active ? 0.55f : 0.38f),
			IGraphics::CORNER_ALL, CornerRadius);
		EdgeMark(Item.m_Rect, m_Active ? 0.82f : 0.55f,
			Accent(0.35f).WithAlpha(m_Active ? 1.0f : 0.55f));
	}
	if(Ui()->HotItem() == pId && !m_ScrollRegion.Animating())
	{
		// The same shape one step quieter, so hovering reads as the beginning of
		// selecting rather than as a second state competing with it.
		Item.m_Rect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.30f), IGraphics::CORNER_ALL, CornerRadius);
		if(m_ListBoxNewSelected != ThisItemIndex)
			EdgeMark(Item.m_Rect, 0.40f, Accent(0.35f).WithAlpha(0.40f));
	}

	return Item;
}

CListboxItem CListBox::DoSubheader()
{
	CListboxItem Item = DoNextRow();

	// A band rather than a slab. A subheader divides; it is not a row anybody can
	// pick, and giving it the brightest surface in the list says the opposite of
	// that in the loudest voice available.
	Item.m_Rect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.35f), IGraphics::CORNER_NONE, 0.0f);

	CUIRect Rule = Item.m_Rect;
	Rule.h = 1.0f;
	Rule.y = Item.m_Rect.y + Item.m_Rect.h - 1.0f;
	Rule.Draw(Accent(0.5f).WithAlpha(0.28f), IGraphics::CORNER_NONE, 0.0f);
	return Item;
}

int CListBox::DoEnd()
{
	m_ScrollRegion.End();
	m_Active |= m_ScrollRegion.Active();

	m_ScrollbarShown = m_ScrollRegion.ScrollbarShown();
	if(m_ListBoxNewSelOffset != 0 && m_ListBoxNumItems > 0 && m_ListBoxSelectedIndex == m_ListBoxNewSelected)
	{
		if(m_ListBoxNewSelected == -1)
			m_ListBoxNewSelected = 0;
		else
			m_ListBoxNewSelected = std::clamp(m_ListBoxNewSelected + m_ListBoxNewSelOffset, 0, m_ListBoxNumItems - 1);
		ScrollToSelected();
	}
	return m_ListBoxNewSelected;
}
