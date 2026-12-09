#include "menus.h"

#include <base/time.h>
#include <engine/graphics.h>
#include <engine/textrender.h>

#include <game/client/animstate.h>
#include <game/client/components/skins.h>
#include <game/client/gameclient.h>
#include <game/client/null/style.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

void CMenus::RenderSettingsCredits(CUIRect MainView)
{
	static bool s_NullPage = true;
	// A small independent ASCII starfield: wide perspective, sparse stars, slow drift.
	if(s_NullPage)
	{
		Ui()->ClipEnable(&MainView);
		const double Seconds = static_cast<double>(time_get()) / time_freq();
		const vec2 Center(MainView.x + MainView.w / 2.0f, MainView.y + MainView.h / 2.0f);
		for(unsigned i = 0; i < 40; ++i)
		{
			const unsigned Seed = (i + 1) * 2654435761u;
			const float X = static_cast<float>(Seed & 65535u) / 32767.5f - 1.0f;
			const float Y = static_cast<float>((Seed >> 16) & 65535u) / 32767.5f - 1.0f;
			const float Z = 1.1f - static_cast<float>(std::fmod(Seconds * 0.025 + i * 0.61803398875, 1.0));
			const vec2 Position = Center + vec2(X * MainView.w, Y * MainView.h) * (0.35f / (Z * 1.43f));
			CUIRect Star;
			Star.x = Position.x;
			Star.y = Position.y;
			Star.w = 10.0f;
			Star.h = 10.0f;
			SLabelProperties Props;
			Props.SetColor(ColorRGBA(0.72f, 0.83f, 1.0f, 0.10f + (1.1f - Z) * 0.15f));
			Ui()->DoLabel(&Star, Z < 0.3f ? "+" : Z < 0.6f ? "*" : ".", 10.0f, TEXTALIGN_MC, Props);
		}
		Ui()->ClipDisable();
	}
	CUIRect Footer;
	MainView.HSplitBottom(18.0f, &MainView, &Footer);
	char aVersion[96];
	str_format(aVersion, sizeof(aVersion), Localize("Your Null version: %s"), NULL_VERSION);
	SLabelProperties VersionProps;
	VersionProps.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.45f));
	Ui()->DoLabel(&Footer, aVersion, 10.0f, TEXTALIGN_ML, VersionProps);
	MainView.HSplitBottom(10.0f, &MainView, nullptr);
	static CButtonContainer s_NullTab, s_DDNetTab;
	CUIRect Tabs, NullTab, DDNetTab;
	MainView.HSplitTop(30.0f, &Tabs, &MainView);
	Tabs.VSplitMid(&NullTab, &DDNetTab, 10.0f);
	if(Ui()->DoButtonLogic(&s_NullTab, 0, &NullTab, BUTTONFLAG_LEFT))
		s_NullPage = true;
	if(Ui()->DoButtonLogic(&s_DDNetTab, 0, &DDNetTab, BUTTONFLAG_LEFT))
		s_NullPage = false;
	const auto DrawTab = [&](CUIRect Tab, CButtonContainer *pButton, const char *pLabel, bool Selected) {
		const bool Hot = Ui()->HotItem() == pButton;
		if(Hot && !Selected)
			Tab.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.06f), IGraphics::CORNER_T, 6.0f);
		SLabelProperties Props;
		Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, Selected ? 1.0f : Hot ? 0.8f : 0.5f));
		Ui()->DoLabel(&Tab, pLabel, 14.0f, TEXTALIGN_MC, Props);
	};
	DrawTab(NullTab, &s_NullTab, "NullClient", s_NullPage);
	DrawTab(DDNetTab, &s_DDNetTab, "DDNet", !s_NullPage);
	CUIRect Rule = Tabs;
	Rule.HSplitBottom(2.0f, nullptr, &Rule);
	Rule.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.1f), IGraphics::CORNER_NONE, 0.0f);
	CUIRect SelectedLine = s_NullPage ? NullTab : DDNetTab;
	SelectedLine.HSplitBottom(2.0f, nullptr, &SelectedLine);
	SelectedLine.VMargin(SelectedLine.w * 0.12f, &SelectedLine);
	SelectedLine.Draw(GameClient()->m_NullStyle.Accent(0.5f), IGraphics::CORNER_NONE, 0.0f);
	MainView.HSplitTop(15.0f, nullptr, &MainView);
	if(s_NullPage)
	{
		static CScrollRegion s_NullScroll;
		s_NullScroll.Begin(&MainView);
		CUIRect Portrait, Name, Links, Website, Discord, Description;
		MainView.HSplitTop(105.0f, &Portrait, &MainView);
		if(s_NullScroll.AddRect(Portrait))
		{
			CTeeRenderInfo Info;
			Info.Apply(GameClient()->m_Skins.Find("10Chinesebop"));
			Info.m_Size = 70.0f;
			vec2 Offset;
			CRenderTools::GetRenderTeeOffsetToRenderedTee(CAnimState::GetIdle(), &Info, Offset);
			const vec2 Position(Portrait.x + Portrait.w / 2.0f, Portrait.y + Portrait.h / 2.0f + Offset.y);
			const vec2 Delta = Ui()->MousePos() - Position;
			const bool Happy = length(Delta) < 28.0f;
			const vec2 Direction = normalize(vec2(Delta.x, Happy ? std::max(Delta.y, 0.5f) : Delta.y));
			RenderTools()->RenderTee(CAnimState::GetIdle(), &Info, Happy ? EMOTE_HAPPY : EMOTE_NORMAL, Direction, Position);
		}
		MainView.HSplitTop(30.0f, &Name, &MainView);
		if(s_NullScroll.AddRect(Name))
			Ui()->DoLabel(&Name, "Jorse", 22.0f, TEXTALIGN_MC);
		MainView.HSplitTop(34.0f, nullptr, &MainView);
		MainView.HSplitTop(30.0f, &Links, &MainView);
		Links.VMargin(std::max(0.0f, (Links.w - 360.0f) / 2.0f), &Links);
		Links.VSplitMid(&Website, &Discord, 12.0f);
		static CButtonContainer s_Website, s_Discord;
		if(s_NullScroll.AddRect(Links))
		{
			if(DoButton_Menu(&s_Website, Localize("Website"), 0, &Website))
				Client()->ViewLink("https://nullclient.fun/");
			if(DoButton_Menu(&s_Discord, "Discord", 0, &Discord))
				Client()->ViewLink("https://discord.gg/pdZchF2G6m");
		}
		MainView.HSplitTop(48.0f, nullptr, &MainView);
		MainView.VMargin(std::max(0.0f, (MainView.w - 520.0f) / 2.0f), &MainView);
		std::vector<std::string> Lines;
		const auto AddParagraph = [&](const char *pText) {
			std::istringstream Words(pText);
			std::string Word, Line;
			while(Words >> Word)
			{
				const std::string Next = Line.empty() ? Word : Line + " " + Word;
				if(!Line.empty() && TextRender()->TextWidth(13.0f, Next.c_str()) > MainView.w)
				{
					Lines.push_back(Line);
					Line = Word;
				}
				else
					Line = Next;
			}
			if(!Line.empty())
				Lines.push_back(Line);
		};
		AddParagraph(Localize("I was just bored, and this is what came out..."));
		AddParagraph(Localize("Please do not get in the way of people trying to play the game. You know where and against whom to use it."));
		Lines.emplace_back();
		AddParagraph(Localize("Oh, and don't use cracked versions, dammit."));
		MainView.HSplitTop(Lines.size() * 21.0f, &Description, &MainView);
		if(s_NullScroll.AddRect(Description))
		{
			SLabelProperties Props;
			Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.75f));
			for(const auto &Text : Lines)
			{
				CUIRect TextLine;
				Description.HSplitTop(21.0f, &TextLine, &Description);
				Ui()->DoLabel(&TextLine, Text.c_str(), 13.0f, TEXTALIGN_MC, Props);
			}
		}
		s_NullScroll.End();
		return;
	}

	static constexpr const char *const CREDITS =
		"\n"
		"Help and code by eeeee, HMH, east, CookieMichal, Learath2, "
		"Savander, laxa, Tobii, BeaR, Wohoo, nuborn, timakro, Shiki, "
		"trml, Soreu, hi_leute_gll, Lady Saavik, Chairn, heinrich5991, "
		"swick, oy, necropotame, Ryozuki, Redix, d3fault, marcelherd, "
		"BannZay, ACTom, SiuFuWong, PathosEthosLogos, TsFreddie, "
		"Jupeyy, noby, ChillerDragon, ZombieToad, weez15, z6zzz, "
		"Piepow, QingGo, RafaelFF, sctt, jao, daverck, fokkonaut, "
		"Bojidar, FallenKN, ardadem, archimede67, sirius1242, Aerll, "
		"trafilaw, Zwelf, Patiga, Konsti, ElXreno, MikiGamer, "
		"Fireball, Banana090, axblk, yangfl, Kaffeine, Zodiac, "
		"c0d3d3v, GiuCcc, Ravie, Robyt3, simpygirl, Tater, Cellegen, "
		"srdante, Nouaa, Voxel, luk51, Vy0x2, Avolicious, louis, "
		"Marmare314, hus3h, ArijanJ, tarunsamanta2k20, Possseidon, "
		"+KZ, Teero, furo, dobrykafe, Moiman, JSaurusRex, "
		"Steinchen, ewancg, gerdoe-jr, melon, KebsCS, bencie, "
		"DynamoFox, MilkeeyCat, iMilchshake, SchrodingerZhu, "
		"catseyenebulous, Rei-Tw, Matodor, Emilcha, art0007i, SollyBunny, "
		"0xfaulty, AssassinTee, Pioooooo, ASKLL-STAR, K1nop1c0, "
		"Bamcane, qxdFox, ZerolAcqua, swarfeya, Scrumplex, 12944qwerty, "
		"Pointer31, ProfSapphire, 0xpixty, GlimmeR, horoni & others\n"
		"\n"
		"Based on DDRace by the DDRace developers,";
	const float FontSize = 16.0f;

	static CScrollRegion s_ScrollRegion;
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 3.0f * FontSize;
	s_ScrollRegion.Begin(&MainView, &ScrollParams);

	const auto &&RenderCreditsLink = [&](const void *pLinkId, const char *pPrefix, const char *pLink, const char *pSuffix, const char *pUrl) {
		const float LineHeight = TextRender()->TextBoundingBox(FontSize, pLink).m_H;
		const float PrefixWidth = TextRender()->TextWidth(FontSize, pPrefix);
		const bool PrefixOwnLine = PrefixWidth + TextRender()->TextWidth(FontSize, pLink) + TextRender()->TextWidth(FontSize, pSuffix) > MainView.w;

		CUIRect Line, Prefix, LinkRect;
		MainView.HSplitTop(LineHeight, &Line, &MainView);
		s_ScrollRegion.AddRect(Line);
		if(PrefixOwnLine)
		{
			Ui()->DoLabel(&Line, pPrefix, FontSize, TEXTALIGN_ML);
			MainView.HSplitTop(LineHeight, &Line, &MainView);
			s_ScrollRegion.AddRect(Line);
		}
		else
		{
			Line.VSplitLeft(PrefixWidth, &Prefix, &Line);
			Ui()->DoLabel(&Prefix, pPrefix, FontSize, TEXTALIGN_ML);
		}

		Line.VSplitLeft(TextRender()->TextWidth(FontSize, pLink), &LinkRect, &Line);
		const ColorRGBA LinkColor = Ui()->HotItem() == pLinkId ? ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f) : ColorRGBA(0.4f, 0.7f, 1.0f, 1.0f);
		TextRender()->TextColor(LinkColor);
		Ui()->DoLabel(&LinkRect, pLink, FontSize, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		CUIRect Underline;
		LinkRect.HSplitBottom(1.0f, nullptr, &Underline);
		Underline.Draw(LinkColor, IGraphics::CORNER_NONE, 0.0f);

		if(Ui()->DoButtonLogic(pLinkId, 0, &LinkRect, BUTTONFLAG_LEFT))
		{
			Client()->ViewLink(pUrl);
		}

		Ui()->DoLabel(&Line, pSuffix, FontSize, TEXTALIGN_ML);
	};

	static char s_StaffLinkId;
	RenderCreditsLink(&s_StaffLinkId, "DDNet is run by the ", "DDNet staff", ".", "https://ddnet.org/staff");
	static char s_MapsLinkId;
	RenderCreditsLink(&s_MapsLinkId, "", "Great maps", " and many ideas from the community.", "https://ddnet.org/releases/");

	CTextCursor Cursor;
	Cursor.m_FontSize = FontSize;
	Cursor.m_LineWidth = MainView.w;

	const unsigned OldRenderFlags = TextRender()->GetRenderFlags();
	TextRender()->SetRenderFlags(OldRenderFlags | TEXT_RENDER_FLAG_ONE_TIME_USE);
	STextContainerIndex CreditsTextContainer;
	TextRender()->CreateTextContainer(CreditsTextContainer, &Cursor, CREDITS);
	TextRender()->SetRenderFlags(OldRenderFlags);
	if(CreditsTextContainer.Valid())
	{
		CUIRect CreditsLabel;
		MainView.HSplitTop(TextRender()->GetBoundingBoxTextContainer(CreditsTextContainer).m_H, &CreditsLabel, &MainView);
		s_ScrollRegion.AddRect(CreditsLabel);
		TextRender()->RenderTextContainer(CreditsTextContainer, TextRender()->DefaultTextColor(), TextRender()->DefaultTextOutlineColor(), CreditsLabel.x, CreditsLabel.y);
		TextRender()->DeleteTextContainer(CreditsTextContainer);
	}

	static char s_TeeworldsLinkId;
	RenderCreditsLink(&s_TeeworldsLinkId, "which is a mod of ", "Teeworlds", " by the Teeworlds developers.", "https://teeworlds.com/");

	s_ScrollRegion.End();
}
