#include "menus.h"

#include <engine/client.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>
#include <game/client/gameclient.h>
#include <game/localization.h>

#include <algorithm>

void CMenus::RenderUsageNotice(CUIRect Screen)
{
	CUIRect Panel;
	Panel.w = std::min(460.0f, Screen.w - 30.0f);
	Panel.h = std::min(290.0f, Screen.h - 20.0f);
	Panel.x = Screen.x + (Screen.w - Panel.w) / 2;
	Panel.y = Screen.y + (Screen.h - Panel.h) / 2;
	Panel.Draw(ColorRGBA(0.045f, 0.055f, 0.075f, 0.98f), IGraphics::CORNER_ALL, 12.0f);
	CUIRect View;
	Panel.Margin(22.0f, &View);
	CUIRect Languages, Row;
	View.HSplitTop(28.0f, &Languages, &View);
	static CButtonContainer s_aLanguages[3];
	const char *apNames[] = {"Türkçe", "English", "Русский"};
	const char *apFiles[] = {"languages/turkish.txt", "", "languages/russian.txt"};
	for(int i = 0; i < 3; ++i)
	{
		Row = Languages;
		Row.x += i * (Languages.w + 6.0f) / 3.0f;
		Row.w = (Languages.w - 12.0f) / 3.0f;
		const bool Selected = str_comp(g_Config.m_ClLanguagefile, apFiles[i]) == 0;
		if(DoButton_Menu(&s_aLanguages[i], apNames[i], Selected, &Row))
		{
			str_copy(g_Config.m_ClLanguagefile, apFiles[i]);
			GameClient()->OnLanguageChange();
			Ui()->SetActiveItem(nullptr);
		}
	}
	View.HSplitTop(20.0f, nullptr, &View);
	View.HSplitTop(30.0f, &Row, &View);
	Ui()->DoLabel(&Row, Localize("Responsible use"), 22.0f, TEXTALIGN_ML);
	View.HSplitTop(10.0f, nullptr, &View);
	CUIRect Buttons;
	View.HSplitBottom(30.0f, &View, &Buttons);
	View.HSplitBottom(12.0f, &View, nullptr);
	SLabelProperties Text;
	Text.m_MaxWidth = View.w;
	Ui()->DoLabel(&View, Localize("Null is a mathematics and simulation project. Some features automate gameplay and may give an advantage. Use them only where permitted; follow server rules and do not disrupt other players' experience."), 14.0f, TEXTALIGN_TL, Text);
	static CButtonContainer s_Continue, s_Cancel;
	CUIRect Continue, Cancel;
	Buttons.VSplitRight(152.0f, &Cancel, &Continue);
	const bool Connecting = m_NullUsageNotice.Connection();
	if(Connecting)
	{
		Cancel.w = std::min(110.0f, Cancel.w - 8.0f);
		if(DoButton_Menu(&s_Cancel, Localize("Cancel"), 0, &Cancel) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			m_NullUsageNotice.Cancel();
			return;
		}
	}
	// Explicit acknowledgement, not a keyboard event left over from clicking Connect.
	if(DoButton_Menu(&s_Continue, Localize("I understand"), 0, &Continue))
	{
		g_Config.m_NullUsageNoticeSeen = 1;
		g_Config.m_ClShowWelcome = 0; // The notice already provides the initial language choice.
		m_NullUsageNotice.Accept([&](const char *pAddress, const char *pPassword) { Client()->Connect(pAddress, pPassword); });
		Ui()->SetActiveItem(nullptr);
	}
}
