/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "menus_start.h"

#include <base/color.h>
#include <base/math.h>
#include <base/time.h>

#include <engine/client/updater.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <generated/client_data.h>

#include <game/client/gameclient.h>
#include <game/client/null/style.h>
#include <game/client/ui.h>
#include <game/localization.h>
#include <game/version.h>

#if defined(CONF_PLATFORM_ANDROID)
#include <android/android_main.h>
#endif

#include <algorithm>

// Green is the one colour that is not the accent, because it does not mean
// "this is ours" - it means the server is up, or there is unsaved work. A state
// worth calling out has to be able to say so in a colour the decoration is not
// already using.
ColorRGBA CMenusStart::MarkColor(bool Flagged) const
{
	if(Flagged)
		return ColorRGBA(0.35f, 1.0f, 0.55f, 1.0f);
	return GameClient()->m_NullStyle.Accent(0.35f);
}

float CMenusStart::NextRow()
{
	// Each row a fraction of the run behind the one above it, and each taking the
	// same share of what is left. Eased at both ends, so nothing starts or stops
	// abruptly - a linear slide is a thing being moved, an eased one is a thing
	// settling.
	constexpr float STAGGER = 0.09f;
	const float Start = m_Row * STAGGER;
	m_Row++;

	const float t = std::clamp((m_Reveal - Start) / std::max(0.01f, 1.0f - Start), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

bool CMenusStart::DoButton_Null(CButtonContainer *pId, float *pFade, const char *pText, const CUIRect *pRect, bool Flagged, float Reveal)
{
	// Slid in from the left and not answering the pointer until it has arrived.
	//
	// A control that can be pressed while it is still moving is a control you press
	// by accident on the way past, and the whole reason for the movement is that
	// this screen is meant to feel deliberate.
	CUIRect Slid = *pRect;
	Slid.x -= (1.0f - Reveal) * 22.0f;
	pRect = &Slid;

	const bool Clicked = Reveal > 0.98f && Ui()->DoButtonLogic(pId, 0, pRect, BUTTONFLAG_LEFT) != 0;

	// Faded rather than switched. ButtonColorMul is a step, and a step is what
	// makes a menu feel like a form; the whole point of this screen is that it
	// does not.
	const float Target = Ui()->HotItem() == pId ? 1.0f : 0.0f;
	*pFade += (Target - *pFade) * std::clamp(Client()->RenderFrameTime() * 12.0f, 0.0f, 1.0f);
	const float Lit = *pFade;
	const ColorRGBA Accent = MarkColor(Flagged);

	CUIRect Body = *pRect;
	Body.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, mix(0.40f, 0.62f, Lit) * Reveal), IGraphics::CORNER_ALL, 3.0f);

	// Grows out of the middle of the leading edge, which keeps it clear of the
	// panel corners. A straight bar run into a rounded box is two shapes
	// disagreeing about where the edge is, and it reads as a mistake.
	CUIRect Mark = *pRect;
	Mark.w = 3.0f;
	const float Grow = mix(0.34f, 0.86f, Lit);
	Mark.y += Mark.h * (1.0f - Grow) * 0.5f;
	Mark.h *= Grow;
	Mark.Draw(Accent.WithAlpha(mix(0.45f, 1.0f, Lit) * Reveal), IGraphics::CORNER_ALL, Mark.w / 2.0f);

	// No picture. Bringing the stock button images along was a mistake and the
	// screenshot settled it: five greyscale photographs of tees, each wider than
	// half the row it sat in, over a lattice and a black disc. cl_show_start_menu
	// _images is a DDNet setting about a DDNet start screen, and this is no longer
	// that screen.
	CUIRect Label = *pRect;
	Label.VSplitLeft(16.0f + 5.0f * Lit, nullptr, &Label);
	SLabelProperties Props;
	Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.70f, 1.0f, Lit)));
	Ui()->DoLabel(&Label, pText, 15.0f, TEXTALIGN_ML, Props);

	return Clicked;
}

bool CMenusStart::DoButton_NullLink(CButtonContainer *pId, float *pFade, const char *pText, const CUIRect *pRect, bool Flagged, float Reveal)
{
	const bool Clicked = Ui()->DoButtonLogic(pId, 0, pRect, BUTTONFLAG_LEFT) != 0;

	const float Target = Ui()->HotItem() == pId ? 1.0f : 0.0f;
	*pFade += (Target - *pFade) * std::clamp(Client()->RenderFrameTime() * 12.0f, 0.0f, 1.0f);
	const float Lit = *pFade;
	const ColorRGBA Accent = MarkColor(Flagged);

	// No panel at all. Five of these stacked in a corner as grey slabs is a
	// toolbar; as five words it is a footnote, which is what they are.
	if(Lit > 0.01f || Flagged)
	{
		CUIRect Mark = *pRect;
		Mark.w = 2.0f;
		const float Grow = Flagged ? std::max(0.55f, Lit * 0.7f) : Lit * 0.7f;
		Mark.y += Mark.h * (1.0f - Grow) * 0.5f;
		Mark.h *= Grow;
		Mark.Draw(Accent.WithAlpha((Flagged ? 0.9f : Lit) * Reveal), IGraphics::CORNER_ALL, Mark.w / 2.0f);
	}

	CUIRect Label = *pRect;
	Label.VSplitLeft(8.0f + 3.0f * Lit, nullptr, &Label);
	SLabelProperties Props;
	Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.45f, 1.0f, Lit)));
	Ui()->DoLabel(&Label, pText, 12.0f, TEXTALIGN_ML, Props);

	return Clicked;
}

void CMenusStart::RenderStartMenu(CUIRect MainView)
{
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_START);

	// The hole to the right of centre, everything pressable down the left, and
	// not one pixel shared between them.
	//
	// This screen used to be a centred stack of buttons with the singularity
	// directly behind it, and the two were unreadable together - a lattice, a
	// black disc and a column of tinted panels all wanting the same ground. No
	// amount of dimming fixes that, because the trouble was never how loud the
	// backdrop is; it is that it was in the same place as the menu. Moved apart,
	// both get to be at full strength.
	// How far through arriving this screen is.
	//
	// Restarted whenever it has not been drawn for a moment, which is the honest
	// definition of "opened": there is no event to hook - the start screen is simply
	// whatever is being rendered - so the thing to notice is the gap. A few frames
	// of absence is somebody coming back to it; no gap at all is the same screen
	// still being drawn, and nothing should move.
	const int64_t Now = time_get();
	if(m_LastRender == 0 || Now - m_LastRender > time_freq() / 4)
		m_Reveal = 0.0f;
	m_LastRender = Now;
	m_Reveal = std::min(1.0f, m_Reveal + Client()->RenderFrameTime() * 2.6f);
	m_IntroAge += std::clamp(Client()->RenderFrameTime(), 0.0f, 0.05f);
	m_Row = 0;

	const CUIRect Screen = *Ui()->Screen();
	const float ColumnW = std::clamp(MainView.w * 0.30f, 240.0f, 330.0f);
	const float ColumnX = MainView.x + std::max(20.0f, MainView.w * 0.06f);
	const float PanelRight = Screen.x + (ColumnX - Screen.x) + ColumnW + MainView.w * 0.11f;

	float StageAlpha = 0.0f;
	GameClient()->m_NullIntro.RenderStartBackdrop(Screen, vec2(0.70f, 0.46f), m_IntroAge, &StageAlpha);
	if(StageAlpha > 0.005f)
	{
		GameClient()->m_NullStage.Render(Screen, PanelRight - MainView.w * 0.05f, StageAlpha);
	}

	// The surface under the column, run off the left edge of the screen so it has
	// no border on that side to notice.
	{
		CUIRect Panel;
		Panel.x = Screen.x;
		Panel.y = Screen.y;
		Panel.w = PanelRight - Screen.x;
		Panel.h = Screen.h;
		GameClient()->m_NullIntro.RenderPanel(Panel);
	}

	int NewPage = -1;

	CUIRect Wordmark;
	Wordmark.x = ColumnX;
	Wordmark.w = ColumnW;
	Wordmark.y = MainView.y + MainView.h * 0.09f;
	Wordmark.h = MainView.h * 0.15f;
	// The name arrives first and from above, which is the order it is read in. A
	// column whose entries slide in under a title that was simply already there
	// reads as a list being filled; the title moving first makes it one thing
	// opening.
	if(!m_TriggeredBrowserRefresh && ServerBrowser()->NumServers() == 0 && !ServerBrowser()->IsRefreshing() && !ServerBrowser()->IsGettingServerlist())
	{
		m_TriggeredBrowserRefresh = true;
		ServerBrowser()->Refresh(IServerBrowser::TYPE_INTERNET);
	}
	RefreshOnlineSummary();

	const float NameReveal = NextRow();
	Wordmark.y -= (1.0f - NameReveal) * 14.0f;
	GameClient()->m_NullIntro.RenderWordmark(Wordmark, NameReveal);

	// Downwards from under the name, which is the order it gets read in. Built
	// upwards from the bottom edge before, which is why the space before Quit had
	// to be a hundred units of nothing rather than simply the end of the list.
	CUIRect Stack;
	Stack.x = ColumnX;
	Stack.w = ColumnW;
	Stack.y = Wordmark.y + Wordmark.h + MainView.h * 0.07f;
	Stack.h = (MainView.y + MainView.h) - Stack.y - MainView.h * 0.11f;

	// Off the bottom before anything is taken off the top, so leaving is at the
	// far end of the column however many entries are above it.
	CUIRect QuitRow;
	Stack.HSplitBottom(38.0f, &Stack, &QuitRow);

	CUIRect Button;
	const auto Row = [&](float Height) {
		CUIRect Item;
		Stack.HSplitTop(Height, &Item, &Stack);
		Stack.HSplitTop(7.0f, nullptr, &Stack);
		return Item;
	};

	Button = Row(38.0f);
	static CButtonContainer s_PlayButton;
	static float s_PlayFade = 0.0f;
	if(DoButton_Null(&s_PlayButton, &s_PlayFade, Localize("Play", "Start menu"), &Button, false, NextRow()) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || CheckHotKey(KEY_P))
	{
		NewPage = g_Config.m_UiPage >= CMenus::PAGE_INTERNET && g_Config.m_UiPage <= CMenus::PAGE_RECENT ? g_Config.m_UiPage : CMenus::PAGE_INTERNET;
	}

	Button = Row(38.0f);
	static CButtonContainer s_DemoButton;
	static float s_DemoFade = 0.0f;
	if(DoButton_Null(&s_DemoButton, &s_DemoFade, Localize("Demos"), &Button, false, NextRow()) || CheckHotKey(KEY_D))
	{
		NewPage = CMenus::PAGE_DEMOS;
	}

	Button = Row(38.0f);
	static CButtonContainer s_MapEditorButton;
	static float s_MapEditorFade = 0.0f;
	if(DoButton_Null(&s_MapEditorButton, &s_MapEditorFade, Localize("Editor"), &Button, GameClient()->Editor()->HasUnsavedData(), NextRow()) || CheckHotKey(KEY_E))
	{
		g_Config.m_ClEditor = 1;
		Input()->MouseModeRelative();
	}

	Button = Row(38.0f);
	static CButtonContainer s_LocalServerButton;
	static float s_LocalServerFade = 0.0f;
	const bool LocalServerRunning = GameClient()->m_LocalServer.IsServerRunning();
	if(DoButton_Null(&s_LocalServerButton, &s_LocalServerFade, LocalServerRunning ? Localize("Stop server") : Localize("Run server"), &Button, LocalServerRunning, NextRow()) || (CheckHotKey(KEY_R) && Input()->KeyPress(KEY_R)))
	{
		if(LocalServerRunning)
		{
			GameClient()->m_LocalServer.KillServer();
		}
		else
		{
			GameClient()->m_LocalServer.RunServer({});
		}
	}

	Button = Row(38.0f);
	static CButtonContainer s_SettingsButton;
	static float s_SettingsFade = 0.0f;
	if(DoButton_Null(&s_SettingsButton, &s_SettingsFade, Localize("Settings"), &Button, false, NextRow()) || CheckHotKey(KEY_S))
		NewPage = CMenus::PAGE_SETTINGS;

	if(!GameClient()->m_NullRecent.Empty() && Stack.h >= 82.0f)
	{
		CUIRect LastCard;
		Stack.HSplitTop(10.0f, nullptr, &Stack);
		const float CardH = std::min(74.0f, Stack.h - 10.0f);
		Stack.HSplitTop(CardH, &LastCard, &Stack);
		RenderLastServerCard(LastCard, NextRow());
	}

	static CButtonContainer s_QuitButton;
	static float s_QuitFade = 0.0f;
	bool UsedEscape = false;
	if(DoButton_Null(&s_QuitButton, &s_QuitFade, Localize("Quit"), &QuitRow, false, NextRow()) || (UsedEscape = Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE)) || CheckHotKey(KEY_Q))
	{
		if(UsedEscape || GameClient()->Editor()->HasUnsavedData() || (GameClient()->CurrentRaceTime() / 60 >= g_Config.m_ClConfirmQuitTime && g_Config.m_ClConfirmQuitTime >= 0))
		{
			GameClient()->m_Menus.ShowQuitPopup();
		}
		else
		{
			Client()->Quit();
		}
	}

	// The outside links, in a line along the bottom rather than stacked in the corner.
	// This is a Null client, not a DDNet skin, so the row is ours: our site and our
	// Discord, and nothing that sends somebody to the project we are built on. Two
	// footnotes rather than five, which is all a menu ever needed down here.
	CUIRect Links;
	MainView.HSplitBottom(20.0f, nullptr, &Links);
	Links.VSplitLeft(ColumnX - MainView.x, nullptr, &Links);
	const auto Link = [&](CButtonContainer *pId, float *pFade, const char *pText, bool Flagged) {
		CUIRect Item;
		Links.VSplitLeft(TextRender()->TextWidth(12.0f, pText) + 16.0f, &Item, &Links);
		Links.VSplitLeft(6.0f, nullptr, &Links);
		const bool Hot = Ui()->HotItem() == pId;
		*pFade += ((Hot ? 1.0f : 0.0f) - *pFade) * std::clamp(Client()->RenderFrameTime() * 12.0f, 0.0f, 1.0f);
		const ColorRGBA Accent = GameClient()->m_NullStyle.Accent();
		Item.Draw(ColorRGBA(Accent.r, Accent.g, Accent.b, (0.05f + 0.12f * *pFade) * m_Reveal), IGraphics::CORNER_ALL, 4.0f);
		SLabelProperties Props;
		Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, (0.55f + 0.35f * *pFade) * m_Reveal));
		Ui()->DoLabel(&Item, pText, 11.0f, TEXTALIGN_MC, Props);
		return Ui()->DoButtonLogic(pId, 0, &Item, BUTTONFLAG_LEFT);
	};

	static CButtonContainer s_WebsiteButton;
	static float s_WebsiteFade = 0.0f;
	if(Link(&s_WebsiteButton, &s_WebsiteFade, Localize("Website"), false))
		Client()->ViewLink("https://nullclient.fun/");

	static CButtonContainer s_DiscordButton;
	static float s_DiscordFade = 0.0f;
	if(Link(&s_DiscordButton, &s_DiscordFade, Localize("Discord"), false))
		Client()->ViewLink("https://discord.gg/pdZchF2G6m");

	static CButtonContainer s_SourceButton;
	static float s_SourceFade = 0.0f;
	if(Link(&s_SourceButton, &s_SourceFade, Localize("Source"), false))
		Client()->ViewLink("https://github.com/NullOpenSource/NullClient");

	// Kept for the version and update row below, which is still laid out the way
	// the stock screen laid it out.
	const float VMargin = std::max(20.0f, MainView.w / 2.0f - 190.0f);

	// render version
	CUIRect CurVersion, ConsoleButton;
	MainView.HSplitBottom(45.0f, nullptr, &CurVersion);
	CurVersion.VSplitRight(40.0f, &CurVersion, nullptr);
	CurVersion.HSplitTop(20.0f, &ConsoleButton, &CurVersion);
	CurVersion.HSplitTop(5.0f, nullptr, &CurVersion);
	ConsoleButton.VSplitRight(40.0f, nullptr, &ConsoleButton);
	// Two versions, and they answer different questions. The base's number says
	// which protocol and which features; this client's says which build of its own
	// work somebody is looking at, which is the one a bug report needs.
	//
	// Set quietly on purpose - dim, small, and in the corner nothing else uses. It
	// has to be findable and must never be the second thing anybody reads.
	char aVersion[64];
	str_format(aVersion, sizeof(aVersion), "NULL %s  ·  %s", NULL_VERSION, GAME_RELEASE_VERSION);
	SLabelProperties VersionProps;
	VersionProps.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.30f * m_Reveal));
	Ui()->DoLabel(&CurVersion, aVersion, 11.0f, TEXTALIGN_MR, VersionProps);

	// Live online summary (friends & warlist targets) tucked quietly above the welcome/notice line.
	if(m_OnlineFriends > 0 || m_OnlineWar > 0)
	{
		CUIRect Summary;
		MainView.HSplitBottom(84.0f, nullptr, &Summary);
		Summary.HSplitTop(16.0f, &Summary, nullptr);
		Summary.VSplitRight(40.0f, &Summary, nullptr);

		char aSummary[96];
		if(m_OnlineFriends > 0 && m_OnlineWar > 0)
			str_format(aSummary, sizeof(aSummary), "%d %s  ·  %d %s", m_OnlineFriends, m_OnlineFriends == 1 ? Localize("friend") : Localize("friends"), m_OnlineWar, Localize("war online"));
		else if(m_OnlineFriends > 0)
			str_format(aSummary, sizeof(aSummary), "%d %s", m_OnlineFriends, m_OnlineFriends == 1 ? Localize("friend online") : Localize("friends online"));
		else
			str_format(aSummary, sizeof(aSummary), "%d %s", m_OnlineWar, Localize("war online"));

		const float TextW = TextRender()->TextWidth(11.0f, aSummary);
		CUIRect Hit = Summary;
		Hit.VSplitRight(TextW + 12.0f, nullptr, &Hit);

		static CButtonContainer s_OnlineSummaryBtn;
		static float s_SummaryFade = 0.0f;
		const bool Hot = Ui()->HotItem() == &s_OnlineSummaryBtn;
		s_SummaryFade += ((Hot ? 1.0f : 0.0f) - s_SummaryFade) * std::clamp(Client()->RenderFrameTime() * 12.0f, 0.0f, 1.0f);

		if(s_SummaryFade > 0.01f)
		{
			const ColorRGBA Accent = GameClient()->m_NullStyle.Accent();
			Hit.Draw(ColorRGBA(Accent.r, Accent.g, Accent.b, 0.12f * s_SummaryFade * m_Reveal), IGraphics::CORNER_ALL, 4.0f);
		}

		ColorRGBA BaseCol = m_OnlineWar > 0 ? ColorRGBA(1.0f, 0.62f, 0.52f, mix(0.62f, 0.98f, s_SummaryFade) * m_Reveal) : ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.42f, 0.92f, s_SummaryFade) * m_Reveal);
		SLabelProperties P;
		P.SetColor(BaseCol);
		CUIRect LabelRect = Hit;
		LabelRect.VMargin(6.0f, &LabelRect);
		Ui()->DoLabel(&LabelRect, aSummary, 11.0f, TEXTALIGN_MR, P);

		if(Ui()->DoButtonLogic(&s_OnlineSummaryBtn, 0, &Hit, BUTTONFLAG_LEFT) != 0)
		{
			NewPage = CMenus::PAGE_INTERNET;
			g_Config.m_UiToolboxPage = CMenus::UI_TOOLBOX_PAGE_FRIENDS;
		}
	}

	// A line of its own, clear above the version/console cluster in the corner, so it no longer
	// lands on top of the version. When the server has turned this build away for being too old it
	// carries a bright update notice (the one thing worth shouting here); otherwise it is the quiet
	// greeting, at the version's weight.
	CUIRect Notice;
	MainView.HSplitBottom(66.0f, nullptr, &Notice);
	Notice.HSplitTop(16.0f, &Notice, nullptr);
	Notice.VSplitRight(40.0f, &Notice, nullptr);
	if(GameClient()->m_NullAuth.Enforcement() == CNullAuth::ENFORCE_WARN)
	{
		// The server flagged unusual activity on this account. Not a block - a red-amber nudge to the
		// Discord ticket flow, shown above every other notice because it is the one that matters most.
		// Kept to the same length as the update line so it never runs off this corner slot; ellipsis is
		// on as a final guard against a narrow window.
		SLabelProperties P;
		P.SetColor(ColorRGBA(1.0f, 0.55f, 0.30f, 0.95f * m_Reveal));
		P.m_MaxWidth = Notice.w;
		P.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&Notice, Localize("Unusual account activity — open a ticket on our Discord"), 11.0f, TEXTALIGN_MR, P);
	}
	else if(GameClient()->m_NullAuth.Outdated())
	{
		SLabelProperties P;
		P.SetColor(ColorRGBA(1.0f, 0.72f, 0.20f, 0.95f * m_Reveal));
		Ui()->DoLabel(&Notice, Localize("Your client is out of date — update at nullclient.fun"), 11.0f, TEXTALIGN_MR, P);
	}
	else if(GameClient()->m_NullAuth.UpdateAvailable())
	{
		// Signed in and playing fine, just not on the newest build - a quiet accent note, not a block.
		char aUpdate[128];
		str_format(aUpdate, sizeof(aUpdate), Localize("A new version (%s) is available — nullclient.fun"),
			GameClient()->m_NullAuth.Latest());
		SLabelProperties P;
		P.SetColor(ColorRGBA(0.45f, 0.85f, 1.0f, 0.85f * m_Reveal));
		Ui()->DoLabel(&Notice, aUpdate, 11.0f, TEXTALIGN_MR, P);
	}
	else if(g_Config.m_PlayerName[0] != '\0')
	{
		char aWelcome[128];
		str_format(aWelcome, sizeof(aWelcome), Localize("Welcome, %s"), g_Config.m_PlayerName);
		SLabelProperties P;
		P.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.30f * m_Reveal));
		Ui()->DoLabel(&Notice, aWelcome, 11.0f, TEXTALIGN_MR, P);
	}

	static CButtonContainer s_ConsoleButton;
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
	if(GameClient()->m_Menus.DoButton_Menu(&s_ConsoleButton, FontIcon::TERMINAL, 0, &ConsoleButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.1f)))
	{
		GameClient()->m_GameConsole.Toggle(CGameConsole::CONSOLETYPE_LOCAL);
	}
	TextRender()->SetRenderFlags(0);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);

	CUIRect VersionUpdate;
	MainView.HSplitBottom(20.0f, nullptr, &VersionUpdate);
	VersionUpdate.VMargin(VMargin, &VersionUpdate);
#if defined(CONF_AUTOUPDATE)
	CUIRect UpdateButton;
	VersionUpdate.VSplitRight(100.0f, &VersionUpdate, &UpdateButton);
	VersionUpdate.VSplitRight(10.0f, &VersionUpdate, nullptr);

	char aBuf[128];
	const IUpdater::EUpdaterState State = Updater()->GetCurrentState();
	const bool NeedUpdate = str_comp(Client()->LatestVersion(), "0");

	if(State == IUpdater::CLEAN && NeedUpdate)
	{
		static CButtonContainer s_VersionUpdate;
		if(GameClient()->m_Menus.DoButton_Menu(&s_VersionUpdate, Localize("Update now"), 0, &UpdateButton, BUTTONFLAG_LEFT, 0, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Updater()->InitiateUpdate();
		}
	}
	else if(State == IUpdater::NEED_RESTART)
	{
		static CButtonContainer s_VersionUpdate;
		if(GameClient()->m_Menus.DoButton_Menu(&s_VersionUpdate, Localize("Restart"), 0, &UpdateButton, BUTTONFLAG_LEFT, 0, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Client()->Restart();
		}
	}
	else if(State >= IUpdater::GETTING_MANIFEST && State < IUpdater::NEED_RESTART)
	{
		Ui()->RenderProgressBar(UpdateButton, Updater()->GetCurrentPercent() / 100.0f);
	}

	if(State == IUpdater::CLEAN && NeedUpdate)
	{
		str_format(aBuf, sizeof(aBuf), Localize("DDNet %s is out!"), Client()->LatestVersion());
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	else if(State == IUpdater::CLEAN)
	{
		aBuf[0] = '\0';
	}
	else if(State >= IUpdater::GETTING_MANIFEST && State < IUpdater::NEED_RESTART)
	{
		char aCurrentFile[64];
		Updater()->GetCurrentFile(aCurrentFile, sizeof(aCurrentFile));
		str_format(aBuf, sizeof(aBuf), Localize("Downloading %s:"), aCurrentFile);
	}
	else if(State == IUpdater::FAIL)
	{
		str_copy(aBuf, Localize("Update failed! Check log…"));
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	else if(State == IUpdater::NEED_RESTART)
	{
		str_copy(aBuf, Localize("DDNet Client updated!"));
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	Ui()->DoLabel(&VersionUpdate, aBuf, 14.0f, TEXTALIGN_ML);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
#elif defined(CONF_INFORM_UPDATE)
	// The upstream DDNet "DDNet X is out! / Download" banner is deliberately suppressed. It points at
	// ddnet.org and confuses our users (we ship our own build and handle version messaging through
	// NullAuth -> nullclient.fun, in the notice block above). We fold upstream releases in on our own
	// schedule, so this nag is only noise. (void) the unused splits so the layout math still compiles.
	(void)VersionUpdate;
#endif

	if(NewPage != -1)
	{
		GameClient()->m_Menus.SetShowStart(false);
		GameClient()->m_Menus.SetMenuPage(NewPage);
	}
}

void CMenusStart::RefreshOnlineSummary()
{
	const int64_t Now = time_get();
	if(m_OnlineSummaryAt != 0 && Now - m_OnlineSummaryAt < time_freq())
		return;
	m_OnlineSummaryAt = Now;

	int Friends = 0;
	int War = 0;
	const bool HasWar = GameClient()->m_NullWarlist.NumCategories() > 0;
	const int NumServers = ServerBrowser()->NumServers();
	for(int s = 0; s < NumServers; s++)
	{
		const CServerInfo *pInfo = ServerBrowser()->Get(s);
		if(pInfo == nullptr)
			continue;
		const bool CheckFriends = pInfo->m_FriendState != IFriends::FRIEND_NO;
		if(!CheckFriends && !HasWar)
			continue;
		for(const CServerInfo::CClient &C : pInfo->m_vClients)
		{
			if(CheckFriends && C.m_FriendState == IFriends::FRIEND_PLAYER)
				Friends++;
			if(HasWar)
			{
				ColorRGBA Dummy;
				if(GameClient()->m_NullWarlist.ColorForName(C.m_aName, &Dummy))
					War++;
			}
		}
	}
	m_OnlineFriends = Friends;
	m_OnlineWar = War;
}

void CMenusStart::RenderLastServerCard(const CUIRect &Rect, float Reveal)
{
	const CNullRecent::SEntry *pLatest = GameClient()->m_NullRecent.Latest();
	if(pLatest == nullptr)
		return;

	CUIRect Slid = Rect;
	Slid.x -= (1.0f - Reveal) * 22.0f;

	static CButtonContainer s_LastServerBtn;
	static float s_LastServerFade = 0.0f;
	const bool Clicked = Reveal > 0.98f && Ui()->DoButtonLogic(&s_LastServerBtn, 0, &Slid, BUTTONFLAG_LEFT) != 0;

	const float Target = Ui()->HotItem() == &s_LastServerBtn ? 1.0f : 0.0f;
	s_LastServerFade += (Target - s_LastServerFade) * std::clamp(Client()->RenderFrameTime() * 12.0f, 0.0f, 1.0f);
	const float Lit = s_LastServerFade;

	const CServerInfo *pLive = GameClient()->m_NullRecent.FindLiveServer(pLatest->m_aAddress);
	const bool Online = pLive != nullptr;
	const ColorRGBA Accent = MarkColor(Online);

	Slid.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, mix(0.42f, 0.64f, Lit) * Reveal), IGraphics::CORNER_ALL, 4.0f);

	CUIRect Mark = Slid;
	Mark.w = 3.0f;
	const float Grow = mix(0.45f, 0.88f, Lit);
	Mark.y += Mark.h * (1.0f - Grow) * 0.5f;
	Mark.h *= Grow;
	Mark.Draw(Accent.WithAlpha(mix(Online ? 0.65f : 0.35f, 1.0f, Lit) * Reveal), IGraphics::CORNER_ALL, Mark.w / 2.0f);

	CUIRect Inner = Slid;
	Inner.VSplitLeft(14.0f + 4.0f * Lit, nullptr, &Inner);
	Inner.VSplitRight(10.0f, &Inner, nullptr);
	Inner.HMargin(6.0f, &Inner);

	// Top meta row: LAST SERVER  ...  12/16 · 28ms
	CUIRect TopRow, NameRow, SubRow, PlayersRow;
	Inner.HSplitTop(12.0f, &TopRow, &Inner);
	Inner.HSplitTop(2.0f, nullptr, &Inner);
	Inner.HSplitTop(16.0f, &NameRow, &Inner);
	Inner.HSplitTop(2.0f, nullptr, &Inner);
	Inner.HSplitTop(12.0f, &SubRow, &Inner);
	Inner.HSplitTop(2.0f, nullptr, &Inner);
	Inner.HSplitTop(12.0f, &PlayersRow, &Inner);

	{
		SLabelProperties MetaProps;
		MetaProps.SetColor(Accent.WithAlpha(mix(0.65f, 0.95f, Lit) * Reveal));
		Ui()->DoLabel(&TopRow, Localize("LAST SERVER"), 9.0f, TEXTALIGN_ML, MetaProps);

		char aRight[48];
		if(Online)
		{
			if(pLive->m_LatencyIsEstimated || pLive->m_Latency >= 999)
				str_format(aRight, sizeof(aRight), "%d/%d", pLive->m_NumClients, pLive->m_MaxClients);
			else
				str_format(aRight, sizeof(aRight), "%d/%d  ·  %dms", pLive->m_NumClients, pLive->m_MaxClients, pLive->m_Latency);
		}
		else
		{
			str_copy(aRight, Localize("offline"));
		}
		SLabelProperties RightProps;
		RightProps.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, (Online ? mix(0.60f, 0.92f, Lit) : 0.32f) * Reveal));
		Ui()->DoLabel(&TopRow, aRight, 9.5f, TEXTALIGN_MR, RightProps);
	}

	// Server name
	{
		const char *pName = (Online && pLive->m_aName[0] != '\0') ? pLive->m_aName : (pLatest->m_aName[0] != '\0' ? pLatest->m_aName : pLatest->m_aAddress);
		SLabelProperties NameProps;
		NameProps.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.78f, 1.0f, Lit) * Reveal));
		NameProps.m_MaxWidth = NameRow.w;
		NameProps.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&NameRow, pName, 12.5f, TEXTALIGN_ML, NameProps);
	}

	// Map · GameType
	{
		const char *pMap = (Online && pLive->m_aMap[0] != '\0') ? pLive->m_aMap : pLatest->m_aMap;
		const char *pType = (Online && pLive->m_aGameType[0] != '\0') ? pLive->m_aGameType : pLatest->m_aGameType;
		char aSub[128];
		if(pMap[0] != '\0' && pType[0] != '\0')
			str_format(aSub, sizeof(aSub), "%s  ·  %s", pMap, pType);
		else if(pMap[0] != '\0')
			str_copy(aSub, pMap);
		else
			str_copy(aSub, pLatest->m_aAddress);

		SLabelProperties SubProps;
		SubProps.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.45f, 0.68f, Lit) * Reveal));
		SubProps.m_MaxWidth = SubRow.w;
		SubProps.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&SubRow, aSub, 9.5f, TEXTALIGN_ML, SubProps);
	}

	// Live player preview (friends / warlist first, then regular players)
	if(Online && !pLive->m_vClients.empty() && PlayersRow.h >= 9.0f)
	{
		char aPlayers[160] = {};
		int Shown = 0;
		int WarInServer = 0;
		int FriendsInServer = 0;
		const auto AppendName = [&](const char *pPlayerName) {
			if(Shown >= 3 || pPlayerName[0] == '\0')
				return;
			if(aPlayers[0] != '\0')
				str_append(aPlayers, ", ");
			str_append(aPlayers, pPlayerName);
			Shown++;
		};

		// Priority 1: warlist & friends
		for(const CServerInfo::CClient &C : pLive->m_vClients)
		{
			ColorRGBA Dummy;
			const bool IsWar = GameClient()->m_NullWarlist.ColorForName(C.m_aName, &Dummy);
			const bool IsFriend = C.m_FriendState == IFriends::FRIEND_PLAYER;
			if(IsWar)
				WarInServer++;
			if(IsFriend)
				FriendsInServer++;
			if(IsWar || IsFriend)
				AppendName(C.m_aName);
		}
		// Priority 2: remaining active players
		for(const CServerInfo::CClient &C : pLive->m_vClients)
		{
			if(Shown >= 3)
				break;
			ColorRGBA Dummy;
			if(GameClient()->m_NullWarlist.ColorForName(C.m_aName, &Dummy) || C.m_FriendState == IFriends::FRIEND_PLAYER)
				continue;
			AppendName(C.m_aName);
		}

		const int Remaining = (int)pLive->m_vClients.size() - Shown;
		if(Remaining > 0)
		{
			char aMore[24];
			str_format(aMore, sizeof(aMore), " +%d", Remaining);
			str_append(aPlayers, aMore);
		}

		ColorRGBA PlayersCol = ColorRGBA(1.0f, 1.0f, 1.0f, mix(0.36f, 0.58f, Lit) * Reveal);
		if(WarInServer > 0)
			PlayersCol = ColorRGBA(1.0f, 0.58f, 0.48f, mix(0.58f, 0.88f, Lit) * Reveal);
		else if(FriendsInServer > 0)
			PlayersCol = ColorRGBA(0.55f, 0.92f, 0.65f, mix(0.55f, 0.85f, Lit) * Reveal);

		SLabelProperties PlayersProps;
		PlayersProps.SetColor(PlayersCol);
		PlayersProps.m_MaxWidth = PlayersRow.w;
		PlayersProps.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&PlayersRow, aPlayers, 9.0f, TEXTALIGN_ML, PlayersProps);
	}

	if(Clicked)
	{
		GameClient()->m_Menus.Connect(pLatest->m_aAddress);
	}
}

bool CMenusStart::CheckHotKey(int Key) const
{
	return !Input()->ShiftIsPressed() && !Input()->ModifierIsPressed() && !Input()->AltIsPressed() && // no modifier
	       Input()->KeyPress(Key) &&
	       !GameClient()->m_GameConsole.IsActive();
}
