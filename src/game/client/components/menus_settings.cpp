#include "reiv_island_transition.h"

#include <engine/font_icons.h>

// Настройки Reiv, профиль игрока, список друзей и просмотр чужих профилей.

/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "menus.h"

#include <base/dbg.h>
#include <base/io.h>
#include <base/math.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/external/json-parser/json.h>
#include <engine/friends.h>
#include <engine/graphics.h>
#include <engine/http.h>
#include <engine/input.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/animstate.h>
#include <game/client/components/binds.h>
#include <game/client/components/key_binder.h>
#include <game/client/components/menu_background.h>
#include <game/client/components/skins.h>
#include <game/client/gameclient.h>
#include <game/client/reiv_bay.h>
#include <game/client/reiv_style.h>
#include <game/client/reiv_war.h>
#include <game/client/ui.h>
#include <game/client/ui_animation.h>
#include <game/client/ui_listbox.h>
#include <game/client/ui_scrollregion.h>
#include <game/client/ui_visibility.h>
#include <game/localization.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

void CMenus::SetNeedSendInfo()
{
	if(m_Dummy)
		m_NeedSendDummyinfo = true;
	else
		m_NeedSendinfo = true;
}

void CMenus::RenderSettings(CUIRect MainView)
{
	// render background
	CUIRect Button, TabBar, RestartBar;
	using namespace ReivStyle::Bay;
	const bool BayMenu = g_Config.m_ClReivMenus;
	const bool Offline = Client()->State() == IClient::STATE_OFFLINE;
	if(BayMenu)
	{
		MainView.VSplitLeft(ReivStyle::Bay::RailWidth(MainView.w), &TabBar, &MainView);
		MainView.VSplitLeft(Medium, nullptr, &MainView);
		ReivStyle::Bay::Panel(TabBar, Ui()->m_DrawOpacity);
		ReivStyle::Bay::Panel(MainView, Ui()->m_DrawOpacity);
		MainView.Margin(Large, &MainView);
		TabBar.Margin(Medium, &TabBar);
	}
	else
	{
		MainView.VSplitRight(150.0f, &MainView, &TabBar);
		MainView.Draw(ms_ColorTabbarActive, IGraphics::CORNER_B, 10.0f);
		MainView.Margin(20.0f, &MainView);
	}

	const bool NeedRestart = m_NeedRestartGraphics || m_NeedRestartSound || m_NeedRestartUpdate;
	if(NeedRestart)
	{
		MainView.HSplitBottom(20.0f, &MainView, &RestartBar);
		MainView.HSplitBottom(10.0f, &MainView, nullptr);
	}

	if(g_Config.m_ClReivMenus)
	{
		if(Offline)
		{
			static CButtonContainer s_Back;
			CUIRect Back;
			TabBar.HSplitBottom(32.0f, &TabBar, &Back);
			if(ReivStyle::Bay::Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Navigation, "\uF060"))
				SetShowStart(true);
		}
	}
	else
	{
		TabBar.HSplitTop(50.0f, &Button, &TabBar);
		Button.Draw(ms_ColorTabbarActive, IGraphics::CORNER_BL, 10.0f);
	}

	const char *apTabs[SETTINGS_LENGTH] = {
		Localize("Language"),
		Localize("General"),
		Localize("Player"),
		Client()->IsSixup() ? "Tee 0.7" : Localize("Tee"),
		Localize("Appearance"),
		Localize("Controls"),
		Localize("Graphics"),
		Localize("Sound"),
		Localize("DDNet"),
		Localize("Assets"),
		Localize("Credits"),
		Localize("Integrations"),
		Localize("War list"),
		Localize("Dynamic Island"),
		Localize("Sounds"),
		Localize("Quick messages"),
		Localize("Chat"),
		Localize("Interface"),
		Localize("Effects"),
		Localize("Game"),
		Localize("Camera")};
	static constexpr const char *apIcons[] = {
		"\uF0AC", "\uF1DE", "\uF007", "\uF553", "\uF53F", "\uF11C", "\uF108", "\uF028", "\uF11B", "\uF1B3", "\uF005", "\uF0C1", "\uF132", "\uF5FD", "\uF001", "\uF0E7", "\uF075", "\uF2D0", "\uF0D0", "\uF11B", "\uF030"};
	static_assert(std::size(apIcons) == SETTINGS_LENGTH);
	static CButtonContainer s_aTabButtons[SETTINGS_LENGTH];

	static int s_aLastPage[] = {SETTINGS_GENERAL, SETTINGS_INTEGRATIONS};
	static CButtonContainer s_aGroups[2];
	const int Group = g_Config.m_UiSettingsPage >= SETTINGS_INTEGRATIONS;
	s_aLastPage[Group] = g_Config.m_UiSettingsPage;
	CUIRect Switch, aGroups[2];
	TabBar.HSplitTop(26.0f, &Switch, &TabBar);
	Switch.VSplitMid(&aGroups[0], &aGroups[1], 4.0f);
	for(int Index = 0; Index < 2; ++Index)
	{
		const bool Selected = Index == Group;
		if(BayMenu)
		{
			if(ReivStyle::Bay::Button(Ui(), Graphics(), &s_aGroups[Index], aGroups[Index], Index ? "REIV" : "DDNet", Selected ? ERole::Selected : ERole::Segment))
				g_Config.m_UiSettingsPage = s_aLastPage[Index];
		}
		else if(DoButton_Menu(&s_aGroups[Index], Index ? "Reiv" : "DDNet", Selected, &aGroups[Index], BUTTONFLAG_LEFT, nullptr,
				IGraphics::CORNER_ALL, 6.0f, 0.22f, ReivStyle::SURFACE.WithAlpha(0.5f)))
			g_Config.m_UiSettingsPage = s_aLastPage[Index];
	}
	TabBar.HSplitTop(6.0f, nullptr, &TabBar);
	CUIRect Search;
	if(BayMenu)
	{
		TabBar.HSplitTop(26.0f, &Search, &TabBar);
		TabBar.HSplitTop(6.0f, nullptr, &TabBar);
	}
	static constexpr int aPages[] = {
		SETTINGS_LANGUAGE, SETTINGS_GENERAL, SETTINGS_PLAYER, SETTINGS_TEE, SETTINGS_APPEARANCE, SETTINGS_CONTROLS,
		SETTINGS_GRAPHICS, SETTINGS_SOUND, SETTINGS_DDNET, SETTINGS_ASSETS, SETTINGS_CREDITS,
		SETTINGS_INTEGRATIONS, SETTINGS_REIV_SOUND, SETTINGS_REIV_CHAT, SETTINGS_INTERFACE, SETTINGS_EFFECTS,
		SETTINGS_GAME, SETTINGS_CAMERA, SETTINGS_WAR, SETTINGS_ISLAND, SETTINGS_QUICK_MESSAGES};
	const float TabHeight = std::min(40.0f, TabBar.h / 11.0f);
	for(int i : aPages)
	{
		if((i >= SETTINGS_INTEGRATIONS) != (g_Config.m_UiSettingsPage >= SETTINGS_INTEGRATIONS))
			continue;
		if(!g_Config.m_ClReivMenus)
		{
			TabBar.HSplitTop(10.0f, nullptr, &TabBar);
			TabBar.HSplitTop(26.0f, &Button, &TabBar);
			if(DoButton_MenuTab(&s_aTabButtons[i], apTabs[i], g_Config.m_UiSettingsPage == i, &Button, IGraphics::CORNER_R, &m_aAnimatorsSettingsTab[i]))
				g_Config.m_UiSettingsPage = i;
			continue;
		}
		TabBar.HSplitTop(TabHeight, &Button, &TabBar);
		Button.HMargin(2.0f, &Button);
		const bool Active = g_Config.m_UiSettingsPage == i;
		if(ReivStyle::Bay::Button(Ui(), Graphics(), &s_aTabButtons[i], Button, apTabs[i], Active ? ERole::Selected : ERole::Navigation, apIcons[i]))
			g_Config.m_UiSettingsPage = i;
	}

	static CLineInputBuffered<96> s_SettingsQuery;
	static std::string s_HighlightLabel;
	static int64_t s_HighlightUntil = 0;
	static int s_HighlightPage = -1;
	static CButtonContainer s_aSearchResults[6], s_SearchPrevious, s_SearchNext;
	static std::string s_LastQuery;
	static std::string s_LastSearchLanguage;
	static size_t s_SearchPage = 0;
	struct SSearchEntry
	{
		int m_Page;
		const char *m_pLabel;
		const char *m_pKeywords = "";
		const char *m_pBindCommand = nullptr;
	};
	static constexpr SSearchEntry s_aSearchEntries[] = {
#include "settings_search_entries.h"
	};
	struct SSearchResult
	{
		int m_Page;
		std::string m_Label;
		std::string m_BindCommand;
	};
	static std::vector<SSearchResult> s_vMatches;
	if(BayMenu)
	{
		CUIRect Heading;
		MainView.HSplitTop(25.0f, &Heading, &MainView);
		Ui()->DoLabel(&Heading, apTabs[g_Config.m_UiSettingsPage], 21.0f, TEXTALIGN_ML);
	}
	else
		MainView.HSplitTop(25.0f, &Search, &MainView);
	s_SettingsQuery.SetEmptyText(BayMenu ? Localize("Search") : Localize("Search all settings"));
	Ui()->DoEditBox(&s_SettingsQuery, &Search, 12.0f);
	const char *pQuery = str_utf8_skip_whitespaces(s_SettingsQuery.GetString());
	if(s_LastQuery != pQuery || s_LastSearchLanguage != g_Config.m_ClLanguagefile)
	{
		s_LastQuery = pQuery;
		s_LastSearchLanguage = g_Config.m_ClLanguagefile;
		s_SearchPage = 0;
		s_vMatches.clear();
		static constexpr const char *aAliases[][2] = {
			{"лазер", "laser"}, {"луч", "laser"}, {"фпс", "fps"}, {"fps", "refresh rate"},
			{"погода", "weather"}, {"снег", "weather"}, {"дождь", "weather"},
			{"питомец", "pet"}, {"питомца", "pet"}, {"крюк", "hook"}, {"хук", "hook"},
			{"блюр", "blur"}, {"размытие", "blur"}, {"остров", "island"},
			{"прицел", "cursor"}, {"бинд", "key"}, {"выстрел", "shot"}, {"непрозрачность", "opacity"},
			{"толщина", "width"}, {"прозрачность", "opacity"}, {"длина", "length"},
			{"импульс", "pulse"}, {"пучок", "pulse"}, {"цвет", "color"}, {"скорость", "speed"},
			{"затухание", "fade"}, {"частицы", "particle"}, {"дальность", "distance"},
			{"уведомления", "notification"}, {"скругление", "radius"}, {"колесо", "wheel"}, {"клавиша", "key"}};
		std::vector<std::string> vTokens;
		char aToken[96];
		for(const char *pRest = pQuery; (pRest = str_next_token(pRest, " \t", aToken, sizeof(aToken))) != nullptr;)
			vTokens.emplace_back(aToken);
		const auto MatchEntry = [&](const SSearchEntry &Entry) {
			const char *pLabel = Localize(Entry.m_pLabel);
			const bool Matches = std::all_of(vTokens.begin(), vTokens.end(), [&](const auto &Token) {
				if(str_utf8_find_nocase(pLabel, Token.c_str()) || str_utf8_find_nocase(Entry.m_pLabel, Token.c_str()) ||
					str_utf8_find_nocase(Entry.m_pKeywords, Token.c_str()))
					return true;
				return std::any_of(std::begin(aAliases), std::end(aAliases), [&](const auto &Alias) {
					return str_utf8_comp_nocase(Token.c_str(), Alias[0]) == 0 &&
					       (str_utf8_find_nocase(Entry.m_pLabel, Alias[1]) || str_utf8_find_nocase(Entry.m_pKeywords, Alias[1]));
				});
			});
			if(Matches)
				s_vMatches.push_back({Entry.m_Page, pLabel, Entry.m_pBindCommand ? Entry.m_pBindCommand : ""});
		};
		if(!vTokens.empty())
		{
			for(const auto &Entry : s_aSearchEntries)
				MatchEntry(Entry);
			for(const auto &Bind : m_MenusSettingsControls.BindOptions())
				if(Bind.m_Group != EBindOptionGroup::CUSTOM)
					MatchEntry({SETTINGS_CONTROLS, Bind.m_pLabel, Bind.m_Command.c_str(), Bind.m_Command.c_str()});
		}
	}
	if(*pQuery)
	{
		constexpr size_t PageSize = std::size(s_aSearchResults);
		const size_t Pages = std::max<size_t>(1, (s_vMatches.size() + PageSize - 1) / PageSize);
		s_SearchPage = std::min(s_SearchPage, Pages - 1);
		if(s_vMatches.empty())
		{
			CUIRect Empty;
			MainView.HSplitTop(20.0f, &Empty, &MainView);
			Ui()->DoLabel(&Empty, Localize("No matching settings"), 11.0f, TEXTALIGN_ML);
		}
		if(Pages > 1)
		{
			CUIRect Navigation, Previous, Next;
			MainView.HSplitTop(20.0f, &Navigation, &MainView);
			Navigation.VSplitLeft(27.0f, &Previous, &Navigation);
			Navigation.VSplitRight(27.0f, &Navigation, &Next);
			if(s_SearchPage > 0 && DoButton_Menu(&s_SearchPrevious, "‹", 0, &Previous))
				--s_SearchPage;
			if(s_SearchPage + 1 < Pages && DoButton_Menu(&s_SearchNext, "›", 0, &Next))
				++s_SearchPage;
			char aPage[32];
			str_format(aPage, sizeof(aPage), "%d / %d", static_cast<int>(s_SearchPage + 1), static_cast<int>(Pages));
			Ui()->DoLabel(&Navigation, aPage, 11.0f, TEXTALIGN_MC);
		}
		for(size_t Index = s_SearchPage * PageSize, End = std::min(s_vMatches.size(), Index + PageSize); Index < End; ++Index)
		{
			const auto &Entry = s_vMatches[Index];
			CUIRect MatchRow;
			MainView.HSplitTop(21.0f, &MatchRow, &MainView);
			char aResult[256];
			str_format(aResult, sizeof(aResult), "%s · %s", Entry.m_Label.c_str(), Entry.m_Page == PROFILE_PET ? Localize("Pet") : apTabs[Entry.m_Page]);
			const size_t Slot = Index % PageSize;
			if(DoButton_Menu(&s_aSearchResults[Slot], aResult, 0, &MatchRow) ||
				(Slot == 0 && s_SettingsQuery.IsActive() && Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER)))
			{
				if(Entry.m_Page == PROFILE_PET)
				{
					s_SettingsQuery.Clear();
					m_OpenPetTab = true;
					m_FriendProfileId.clear();
					m_ProfileReturnToMessenger = false;
					if(Client()->State() == IClient::STATE_ONLINE)
						m_GamePage = PAGE_PROFILE;
					else
					{
						SetMenuPage(PAGE_PROFILE);
					}
					return;
				}
				g_Config.m_UiSettingsPage = Entry.m_Page;
				s_HighlightPage = Entry.m_Page;
				s_HighlightLabel = Entry.m_Label;
				s_HighlightUntil = time_get() + time_freq() * 5;
				Ui()->m_SettingsSearchReveal = true;
				Ui()->m_SettingsSearchDepth = 0;
				if(!Entry.m_BindCommand.empty())
					m_MenusSettingsControls.RevealBind(Entry.m_BindCommand.c_str());
				s_SettingsQuery.Clear();
				break;
			}
		}
	}
	MainView.HSplitTop(BayMenu ? Medium : 5.0f, nullptr, &MainView);
	Ui()->m_pSettingsSearchHighlight = s_HighlightPage == g_Config.m_UiSettingsPage && time_get() < s_HighlightUntil ? s_HighlightLabel.c_str() : nullptr;

	if(g_Config.m_UiSettingsPage == SETTINGS_LANGUAGE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_LANGUAGE);
		RenderLanguageSettings(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_GENERAL)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GENERAL);
		RenderSettingsGeneral(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_PLAYER)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_PLAYER);
		RenderSettingsPlayer(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_TEE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_TEE);
		if(Client()->IsSixup())
			RenderSettingsTee7(MainView);
		else
			RenderSettingsTee(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_APPEARANCE)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_APPEARANCE);
		RenderSettingsAppearance(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_CONTROLS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_CONTROLS);
		m_MenusSettingsControls.Render(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_GRAPHICS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_GRAPHICS);
		RenderSettingsGraphics(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_SOUND)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_SOUND);
		RenderSettingsSound(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_DDNET)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_DDNET);
		RenderSettingsDDNet(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_ASSETS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_ASSETS);
		RenderSettingsAssets(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_CREDITS)
	{
		GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_CREDITS);
		RenderSettingsCredits(MainView);
	}
	else if(g_Config.m_UiSettingsPage == SETTINGS_WAR)
		RenderWarSettings(MainView);
	else if(g_Config.m_UiSettingsPage == SETTINGS_ISLAND)
		RenderIslandSettings(MainView);
	else if(g_Config.m_UiSettingsPage == SETTINGS_QUICK_MESSAGES)
		RenderQuickMessageSettings(MainView);
	else
		RenderReivSettings(MainView);

	Ui()->m_pSettingsSearchHighlight = nullptr;
	Ui()->m_SettingsSearchDepth = 0;

	if(NeedRestart)
	{
		CUIRect RestartWarning, RestartButton;
		RestartBar.VSplitRight(125.0f, &RestartWarning, &RestartButton);
		RestartWarning.VSplitRight(10.0f, &RestartWarning, nullptr);
		if(m_NeedRestartUpdate)
		{
			TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
			Ui()->DoLabel(&RestartWarning, Localize("DDNet Client needs to be restarted to complete update!"), 14.0f, TEXTALIGN_ML);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
		}
		else
		{
			Ui()->DoLabel(&RestartWarning, Localize("You must restart the game for all settings to take effect."), 14.0f, TEXTALIGN_ML);
		}

		static CButtonContainer s_RestartButton;
		if(DoButton_Menu(&s_RestartButton, Localize("Restart"), 0, &RestartButton))
		{
			if(Client()->State() == IClient::STATE_ONLINE || GameClient()->Editor()->HasUnsavedData())
			{
				m_Popup = POPUP_RESTART;
			}
			else
			{
				Client()->Restart();
			}
		}
	}
}

void CMenus::RenderWarSettings(CUIRect View)
{
	static CLineInput s_WarImport(g_Config.m_ClReivWarImport, sizeof(g_Config.m_ClReivWarImport));
	CUIRect Row, Button;

	struct SWarGroup
	{
		int m_Index;
		std::string m_Name;
		int m_Color;
	};
	struct SWarEntry
	{
		std::string m_Group;
		std::string m_Name;
		std::string m_Clan;
		std::string m_Reason;
	};
	static std::string s_SelectedWarGroup = "enemy";
	static int s_EditWarEntry = -1;
	static CLineInputBuffered<65> s_WarType, s_WarName, s_WarClan, s_WarReason;
	static CButtonContainer s_AddWarType, s_AddWarEntry, s_CancelWarEntry;
	static std::deque<CButtonContainer> s_aWarTypes, s_aWarEntryEdit;
	static CButtonContainer s_RemoveGroup, s_RemoveEntry;
	std::vector<SWarGroup> vWarGroups;
	std::vector<SWarEntry> vWarEntries;
	{
		std::istringstream Lines(ReivWar::Data(Storage()));
		std::string Line;
		while(std::getline(Lines, Line))
		{
			std::istringstream Fields(Line);
			std::string Command;
			Fields >> Command;
			if(Command == "update_war_group")
			{
				int Index, Color;
				std::string Name;
				if(Fields >> Index >> std::quoted(Name) >> Color)
					vWarGroups.push_back({Index, std::move(Name), Color});
			}
			else if(Command == "add_war_entry")
			{
				SWarEntry Entry;
				if(Fields >> std::quoted(Entry.m_Group) >> std::quoted(Entry.m_Name) >> std::quoted(Entry.m_Clan) >> std::quoted(Entry.m_Reason))
					vWarEntries.push_back(std::move(Entry));
			}
		}
	}
	if(vWarGroups.empty())
	{
		vWarGroups.push_back({0, "enemy", static_cast<int>(ColorHSLA(0.0f, 0.8f, 0.55f).Pack())});
		vWarGroups.push_back({1, "team", static_cast<int>(ColorHSLA(0.34f, 0.8f, 0.52f).Pack())});
	}
	if(std::none_of(vWarGroups.begin(), vWarGroups.end(), [&](const SWarGroup &Group) { return Group.m_Name == s_SelectedWarGroup; }))
	{
		s_SelectedWarGroup = vWarGroups.front().m_Name;
		s_WarType.Set(s_SelectedWarGroup.c_str());
	}
	const auto SaveWarList = [&]() {
		std::ostringstream Data;
		for(size_t Index = 0; Index < vWarGroups.size(); ++Index)
			Data << "update_war_group " << Index << ' ' << std::quoted(vWarGroups[Index].m_Name) << ' ' << vWarGroups[Index].m_Color << '\n';
		for(const auto &Entry : vWarEntries)
			Data << "add_war_entry " << std::quoted(Entry.m_Group) << ' ' << std::quoted(Entry.m_Name) << ' ' << std::quoted(Entry.m_Clan) << ' ' << std::quoted(Entry.m_Reason) << '\n';
		if(!ReivWar::Save(Storage(), Data.str()))
			PopupMessage(Localize("War list"), Localize("Could not save the war list."), Localize("Ok"));
	};
	if(!ReivWar::Data(Storage()).empty() && !ReivWar::Data(Storage()).starts_with("# Rise war list\n"))
		SaveWarList();
	while(s_aWarTypes.size() < vWarGroups.size())
		s_aWarTypes.emplace_back();
	while(s_aWarEntryEdit.size() < vWarEntries.size())
		s_aWarEntryEdit.emplace_back();
	static CLineInputBuffered<96> s_Search;
	static std::string s_FilterGroup;
	static CButtonContainer s_All, s_PreviousGroup, s_NextGroup, s_CreateGroup, s_ManageGroup;
	static bool s_GroupEditor = false, s_NewGroup = false;
	static int s_WarTab = 0;
	static CButtonContainer s_aWarTabs[3];
	const char *apWarTabs[] = {Localize("Entries"), Localize("Groups"), Localize("Editor")};
	const bool Bay = g_Config.m_ClReivMenus;
	CUIRect Groups, Table, Editor;
	if(Bay)
	{
		s_WarTab = ReivStyle::Bay::Tabs(Ui(), View, s_aWarTabs, apWarTabs, s_WarTab);
		View.HSplitTop(8.0f, nullptr, &View);
		Groups = Table = Editor = View;
	}
	else
	{
		View.Margin(8.0f, &View);
		View.VSplitLeft(View.w * 0.22f, &Groups, &Table);
		Table.VSplitLeft(6.0f, nullptr, &Table);
		Table.VSplitRight(View.w * 0.27f, &Table, &Editor);
		Table.VSplitRight(6.0f, &Table, nullptr);
		for(CUIRect *pPanel : {&Groups, &Table, &Editor})
		{
			ReivStyle::DrawProfilePanel(*pPanel, 0.82f);
			pPanel->Margin(7.0f, pPanel);
		}
	}
	static CScrollRegion s_GroupScroll, s_TableScroll, s_EditorScroll;
	const auto Label = [&](CUIRect Rect, const char *pText, float Size = 11.0f, ColorRGBA Color = ReivStyle::TEXT) {
		SLabelProperties Props;
		Props.m_MaxWidth = Rect.w;
		Props.m_EllipsisAtEnd = true;
		Props.SetColor(Color);
		Ui()->DoLabel(&Rect, pText, Bay ? std::min(16.0f, Size + 3.0f) : Size, TEXTALIGN_ML, Props);
	};
	const auto ClearEntry = [&] {
		s_EditWarEntry = -1;
		s_WarName.Clear();
		s_WarClan.Clear();
		s_WarReason.Clear();
	};
	const auto GroupColor = [&](const std::string &Name) {
		for(const auto &Group : vWarGroups)
			if(Group.m_Name == Name)
				return color_cast<ColorRGBA>(ColorHSLA(static_cast<unsigned>(Group.m_Color)));
		return ReivStyle::MUTED;
	};
	const auto GroupRow = [&](CUIRect Rect, const void *pId, const char *pName, size_t Count, bool Selected, ColorRGBA Color) {
		const bool Clicked = Ui()->DoButtonLogic(pId, Selected, &Rect, BUTTONFLAG_LEFT);
		ReivStyle::Bay::Face(Ui(), Graphics(), pId, Rect, Selected ? ReivStyle::Bay::ERole::Selected : ReivStyle::Bay::ERole::Navigation);
		Rect.Margin(5.0f, &Rect);
		CUIRect Stripe, CountBox;
		Rect.VSplitLeft(3.0f, &Stripe, &Rect);
		Stripe.Draw(Color, IGraphics::CORNER_ALL, 1.0f);
		Rect.VSplitLeft(5.0f, nullptr, &Rect);
		Rect.VSplitRight(16.0f, &Rect, &CountBox);
		Label(Rect, pName);
		char aCount[12];
		str_format(aCount, sizeof(aCount), "%u", static_cast<unsigned>(Count));
		Label(CountBox, aCount, 9.0f, ReivStyle::MUTED);
		return Clicked;
	};
	if(!Bay || s_WarTab == 1)
	{
		Groups.HSplitTop(Bay ? 36.0f : 20.0f, &Row, &Groups);
		Label(Row, Localize("Groups"), 13.0f);
		Groups.HSplitTop(Bay ? 36.0f : 23.0f, &Row, &Groups);
		if(GroupRow(Row, &s_All, Localize("All entries"), vWarEntries.size(), s_FilterGroup.empty(), ReivStyle::VIOLET))
		{
			s_FilterGroup.clear();
			s_WarTab = 0;
		}
		Groups.HSplitBottom(Bay ? 36.0f : 23.0f, &Groups, &Button);
		if(DoButton_Menu(&s_CreateGroup, Localize("Create group"), 0, &Button))
		{
			s_WarTab = 2;
			s_GroupEditor = s_NewGroup = true;
			s_WarType.Clear();
		}
		Groups.HSplitBottom(4.0f, &Groups, nullptr);
		Groups.HSplitBottom(Bay ? 36.0f : 23.0f, &Groups, &Button);
		if(DoButton_Menu(&s_ManageGroup, Localize("Edit group"), 0, &Button))
		{
			if(!s_FilterGroup.empty())
				s_SelectedWarGroup = s_FilterGroup;
			s_WarType.Set(s_SelectedWarGroup.c_str());
			s_WarTab = 2;
			s_GroupEditor = true;
			s_NewGroup = false;
		}
		Groups.HSplitBottom(4.0f, &Groups, nullptr);
		s_GroupScroll.Begin(&Groups);
		for(size_t Index = 0; Index < vWarGroups.size(); ++Index)
		{
			const auto &Group = vWarGroups[Index];
			Groups.HSplitTop(Bay ? 36.0f : 24.0f, &Row, &Groups);
			if(!s_GroupScroll.AddRect(Row))
				continue;
			Row.HMargin(2.0f, &Row);
			const size_t Count = std::count_if(vWarEntries.begin(), vWarEntries.end(), [&](const SWarEntry &Entry) { return Entry.m_Group == Group.m_Name; });
			if(GroupRow(Row, &s_aWarTypes[Index], Group.m_Name.c_str(), Count, s_FilterGroup == Group.m_Name, GroupColor(Group.m_Name)))
			{
				s_WarTab = 0;
				s_FilterGroup = s_SelectedWarGroup = Group.m_Name;
				s_GroupEditor = false;
				ClearEntry();
			}
		}
		s_GroupScroll.End();
		if(Bay)
			return;
	}

	if(!Bay || s_WarTab == 0)
	{
		Table.HSplitTop(Bay ? 28.0f : 23.0f, &Row, &Table);
		if(Bay)
		{
			static CButtonContainer s_Add;
			CUIRect Add;
			Row.VSplitRight(140.0f, &Row, &Add);
			Row.VSplitRight(10.0f, &Row, nullptr);
			if(ReivStyle::Bay::Button(Ui(), Graphics(), &s_Add, Add, Localize("Add"), ReivStyle::Bay::ERole::Segment, "\uF067"))
			{
				ClearEntry();
				s_GroupEditor = false;
				s_WarTab = 2;
			}
		}
		s_Search.SetEmptyText(Localize("Search nickname, clan or reason"));
		Ui()->DoEditBox(&s_Search, &Row, 11.0f);
		const auto Columns = [](CUIRect Rect, CUIRect &Name, CUIRect &Clan, CUIRect &Group, CUIRect &Reason) {
			const float Width = Rect.w;
			Rect.VSplitLeft(Width * 0.29f, &Name, &Rect);
			Rect.VSplitLeft(Width * 0.19f, &Clan, &Rect);
			Rect.VSplitLeft(Width * 0.22f, &Group, &Reason);
		};
		Table.HSplitTop(Bay ? 36.0f : 22.0f, &Row, &Table);
		Row.VMargin(6.0f, &Row);
		CUIRect Name, Clan, Group, Reason;
		Columns(Row, Name, Clan, Group, Reason);
		Label(Name, Localize("Nickname"), 9.0f, ReivStyle::MUTED);
		Label(Clan, Localize("Clan"), 9.0f, ReivStyle::MUTED);
		Label(Group, Localize("Group"), 9.0f, ReivStyle::MUTED);
		Label(Reason, Localize("Reason"), 9.0f, ReivStyle::MUTED);
		Table.HSplitBottom(17.0f, &Table, &Button);
		const CUIRect CountRow = Button;
		std::vector<size_t> vVisible;
		for(size_t Index = 0; Index < vWarEntries.size(); ++Index)
		{
			const auto &Entry = vWarEntries[Index];
			const std::string Search = Entry.m_Name + " " + Entry.m_Clan + " " + Entry.m_Reason;
			if((s_FilterGroup.empty() || s_FilterGroup == Entry.m_Group) &&
				(s_Search.IsEmpty() || str_utf8_find_nocase(Search.c_str(), s_Search.GetString())))
				vVisible.push_back(Index);
		}
		std::stable_sort(vVisible.begin(), vVisible.end(), [&](size_t A, size_t B) {
			const auto &Left = vWarEntries[A];
			const auto &Right = vWarEntries[B];
			return str_comp_nocase((Left.m_Name.empty() ? Left.m_Clan : Left.m_Name).c_str(),
				       (Right.m_Name.empty() ? Right.m_Clan : Right.m_Name).c_str()) < 0;
		});
		if(Bay && vVisible.empty())
		{
			CUIRect Empty;
			Table.HSplitTop(56.0f, &Empty, &Table);
			Label(Empty, Localize("No results"), 11.0f, ReivStyle::MUTED);
		}
		s_TableScroll.Begin(&Table);
		for(size_t Index : vVisible)
		{
			const auto &Entry = vWarEntries[Index];
			Table.HSplitTop(Bay ? 36.0f : 25.0f, &Row, &Table);
			if(!s_TableScroll.AddRect(Row))
				continue;
			Row.HMargin(2.0f, &Row);
			const bool Selected = s_EditWarEntry == static_cast<int>(Index) && !s_GroupEditor;
			if(Ui()->DoButtonLogic(&s_aWarEntryEdit[Index], Selected, &Row, BUTTONFLAG_LEFT))
			{
				s_GroupEditor = false;
				s_WarTab = 2;
				s_EditWarEntry = static_cast<int>(Index);
				s_SelectedWarGroup = Entry.m_Group;
				s_WarName.Set(Entry.m_Name.c_str());
				s_WarClan.Set(Entry.m_Clan.c_str());
				s_WarReason.Set(Entry.m_Reason.c_str());
			}
			ReivStyle::Bay::Face(Ui(), Graphics(), &s_aWarEntryEdit[Index], Row, Selected ? ReivStyle::Bay::ERole::Selected : ReivStyle::Bay::ERole::Navigation);
			Row.VMargin(6.0f, &Row);
			Columns(Row, Name, Clan, Group, Reason);
			Label(Name, Entry.m_Name.empty() ? "—" : Entry.m_Name.c_str());
			Label(Clan, Entry.m_Clan.empty() ? "—" : Entry.m_Clan.c_str(), 10.0f, ReivStyle::MUTED);
			Label(Group, Entry.m_Group.c_str(), 10.0f, GroupColor(Entry.m_Group));
			Label(Reason, Entry.m_Reason.empty() ? "—" : Entry.m_Reason.c_str(), 10.0f, ReivStyle::MUTED);
		}
		s_TableScroll.End();
		char aCount[64];
		str_format(aCount, sizeof(aCount), "%s: %u / %u", Localize("Shown"), static_cast<unsigned>(vVisible.size()), static_cast<unsigned>(vWarEntries.size()));
		Label(CountRow, aCount, 8.0f, ReivStyle::MUTED);
		if(Bay)
			return;
	}

	Editor.HSplitTop(Bay ? 36.0f : 22.0f, &Row, &Editor);
	Label(Row, Localize(s_GroupEditor ? (s_NewGroup ? "Create group" : "Edit group") : (s_EditWarEntry >= 0 ? "Editing entry" : "Adding entry")), 12.0f);
	CUIRect Import, ImportLabel;
	Editor.HSplitBottom(40.0f, &Editor, &Import);
	Import.HSplitTop(15.0f, &ImportLabel, &Import);
	Label(ImportLabel, Localize("Import"), 9.0f, ReivStyle::MUTED);
	s_WarImport.SetEmptyText(Localize("Optional TClient config path (auto-detected if empty)"));
	Ui()->DoEditBox(&s_WarImport, &Import, 11.0f);
	if(s_WarImport.IsActive() && Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) && g_Config.m_ClReivWarImport[0])
	{
		const auto Imported = ReivWar::Read(Storage(), g_Config.m_ClReivWarImport, IStorage::TYPE_ALL_OR_ABSOLUTE);
		std::istringstream Lines(Imported);
		std::string Line;
		bool Changed = false;
		while(std::getline(Lines, Line))
		{
			std::istringstream Fields(Line);
			std::string Command;
			Fields >> Command;
			if(Command == "update_war_group")
			{
				SWarGroup Group;
				if((Fields >> Group.m_Index >> std::quoted(Group.m_Name) >> Group.m_Color) &&
					std::none_of(vWarGroups.begin(), vWarGroups.end(), [&](const auto &Existing) { return Existing.m_Name == Group.m_Name; }))
				{
					vWarGroups.push_back(std::move(Group));
					Changed = true;
				}
			}
			else if(Command == "add_war_entry")
			{
				SWarEntry Entry;
				if((Fields >> std::quoted(Entry.m_Group) >> std::quoted(Entry.m_Name) >> std::quoted(Entry.m_Clan) >> std::quoted(Entry.m_Reason)) &&
					std::none_of(vWarEntries.begin(), vWarEntries.end(), [&](const auto &Existing) { return Existing.m_Name == Entry.m_Name && Existing.m_Clan == Entry.m_Clan; }))
				{
					vWarEntries.push_back(std::move(Entry));
					Changed = true;
				}
			}
		}
		if(Changed)
			SaveWarList();
		return;
	}
	Editor.HSplitBottom(4.0f, &Editor, nullptr);
	s_EditorScroll.Begin(&Editor);
	const auto Field = [&](CLineInput &Input, const char *pCaption) {
		Editor.HSplitTop(Bay ? 22.0f : 15.0f, &Row, &Editor);
		if(s_EditorScroll.AddRect(Row))
			Label(Row, pCaption, 9.0f, ReivStyle::MUTED);
		Editor.HSplitTop(Bay ? 28.0f : 22.0f, &Row, &Editor);
		if(s_EditorScroll.AddRect(Row))
			Ui()->DoEditBox(&Input, &Row, 11.0f);
		Editor.HSplitTop(4.0f, nullptr, &Editor);
	};
	const auto Action = [&](CButtonContainer &Id, const char *pText) {
		Editor.HSplitTop(Bay ? 36.0f : 26.0f, &Row, &Editor);
		Row.HMargin(2.0f, &Row);
		return s_EditorScroll.AddRect(Row) && DoButton_Menu(&Id, pText, 0, &Row);
	};
	auto GroupIt = std::find_if(vWarGroups.begin(), vWarGroups.end(), [&](const SWarGroup &Item) { return Item.m_Name == s_SelectedWarGroup; });
	if(GroupIt == vWarGroups.end())
		GroupIt = vWarGroups.begin();
	if(s_GroupEditor)
	{
		Field(s_WarType, Localize("Group name"));
		if(!s_NewGroup)
		{
			static CButtonContainer s_Color;
			Editor.HSplitTop(25.0f, &Row, &Editor);
			unsigned Color = static_cast<unsigned>(GroupIt->m_Color);
			if(s_EditorScroll.AddRect(Row))
				DoLine_ColorPicker(&s_Color, 25.0f, 10.0f, 0.0f, &Row, Localize("Group color"), &Color, ReivStyle::VIOLET, false);
			if(Color != static_cast<unsigned>(GroupIt->m_Color))
			{
				GroupIt->m_Color = static_cast<int>(Color);
				SaveWarList();
			}
		}
		if(Action(s_AddWarType, Localize("Save")) && !s_WarType.IsEmpty())
		{
			const std::string NewName = s_WarType.GetString();
			const bool Duplicate = std::any_of(vWarGroups.begin(), vWarGroups.end(), [&](const SWarGroup &Item) {
				return (s_NewGroup || &Item != &*GroupIt) && str_comp_nocase(Item.m_Name.c_str(), NewName.c_str()) == 0;
			});
			if(!Duplicate)
			{
				if(s_NewGroup)
				{
					const float Hue = std::fmod(vWarGroups.size() * 0.17f, 1.0f);
					vWarGroups.push_back({static_cast<int>(vWarGroups.size()), NewName, static_cast<int>(ColorHSLA(Hue, 0.8f, 0.55f).Pack())});
				}
				else
				{
					const std::string OldName = GroupIt->m_Name;
					for(auto &Entry : vWarEntries)
						if(Entry.m_Group == OldName)
							Entry.m_Group = NewName;
					if(s_FilterGroup == OldName)
						s_FilterGroup = NewName;
					GroupIt->m_Name = NewName;
				}
				s_SelectedWarGroup = NewName;
				s_GroupEditor = false;
				s_WarTab = 1;
				SaveWarList();
			}
		}
		if(s_GroupEditor && !s_NewGroup && vWarGroups.size() > 1 && Action(s_RemoveGroup, Localize("Remove group")))
		{
			const std::string Removed = GroupIt->m_Name;
			vWarGroups.erase(GroupIt);
			std::erase_if(vWarEntries, [&](const SWarEntry &Entry) { return Entry.m_Group == Removed; });
			s_FilterGroup.clear();
			s_SelectedWarGroup = vWarGroups.front().m_Name;
			s_GroupEditor = false;
			ClearEntry();
			s_WarTab = 0;
			SaveWarList();
		}
		if(Action(s_CancelWarEntry, Localize("Cancel")))
			s_GroupEditor = false;
	}
	else
	{
		Field(s_WarName, Localize("Nickname"));
		Field(s_WarClan, Localize("Clan"));
		Editor.HSplitTop(Bay ? 22.0f : 15.0f, &Row, &Editor);
		if(s_EditorScroll.AddRect(Row))
			Label(Row, Localize("Group"), 9.0f, ReivStyle::MUTED);
		Editor.HSplitTop(Bay ? 28.0f : 22.0f, &Row, &Editor);
		if(s_EditorScroll.AddRect(Row))
		{
			CUIRect Previous, Next;
			const float Side = Row.h;
			Row.VSplitLeft(Side, &Previous, &Row);
			Row.VSplitRight(Side, &Row, &Next);
			const auto Arrow = [&](CButtonContainer &Id, const CUIRect &Box, const char *pGlyph) {
				ReivStyle::DrawProfileButton(Box, false, Ui()->ButtonHover(&Id), 3.0f);
				Ui()->DoLabel(&Box, pGlyph, 14.0f, TEXTALIGN_MC);
				return Ui()->DoButtonLogic(&Id, 0, &Box, BUTTONFLAG_LEFT);
			};
			const int Delta = (Arrow(s_NextGroup, Next, "›") ? 1 : 0) - (Arrow(s_PreviousGroup, Previous, "‹") ? 1 : 0);
			Row.VMargin(5.0f, &Row);
			const int Count = static_cast<int>(vWarGroups.size());
			GroupIt = vWarGroups.begin() + ((static_cast<int>(GroupIt - vWarGroups.begin()) + Delta + Count) % Count);
			s_SelectedWarGroup = GroupIt->m_Name;
			Label(Row, GroupIt->m_Name.c_str(), 11.0f, GroupColor(GroupIt->m_Name));
		}
		Editor.HSplitTop(4.0f, nullptr, &Editor);
		Field(s_WarReason, Localize("Reason"));
		const bool Editing = s_EditWarEntry >= 0 && static_cast<size_t>(s_EditWarEntry) < vWarEntries.size();
		if(Action(s_AddWarEntry, Localize(Editing ? "Save" : "Add")) && (!s_WarName.IsEmpty() || !s_WarClan.IsEmpty()))
		{
			SWarEntry Entry{s_SelectedWarGroup, s_WarName.GetString(), s_WarClan.GetString(), s_WarReason.GetString()};
			if(Editing)
				vWarEntries[s_EditWarEntry] = std::move(Entry);
			else
			{
				const auto Existing = std::find_if(vWarEntries.begin(), vWarEntries.end(), [&](const auto &Current) {
					return Current.m_Name == Entry.m_Name && Current.m_Clan == Entry.m_Clan;
				});
				if(Existing != vWarEntries.end())
					*Existing = std::move(Entry);
				else
					vWarEntries.push_back(std::move(Entry));
				s_Search.Clear();
				s_FilterGroup.clear();
			}
			ClearEntry();
			s_WarTab = 0;
			SaveWarList();
		}
		if(Editing && s_EditWarEntry >= 0 && Action(s_RemoveEntry, Localize("Remove")))
		{
			vWarEntries.erase(vWarEntries.begin() + s_EditWarEntry);
			ClearEntry();
			s_WarTab = 0;
			SaveWarList();
		}
		if(Editing && s_EditWarEntry >= 0 && Action(s_CancelWarEntry, Localize("Cancel")))
			ClearEntry();
		if(Client()->State() == IClient::STATE_ONLINE)
		{
			static bool s_ShowPlayers = false;
			static CButtonContainer s_Players, s_aPlayer[MAX_CLIENTS];
			if(Action(s_Players, Localize("Players on server")))
				s_ShowPlayers = !s_ShowPlayers;
			if(s_ShowPlayers)
				for(int Id = 0; Id < MAX_CLIENTS; ++Id)
					if(GameClient()->m_Snap.m_apPlayerInfos[Id] && Action(s_aPlayer[Id], GameClient()->m_aClients[Id].m_aName))
					{
						ClearEntry();
						s_WarName.Set(GameClient()->m_aClients[Id].m_aName);
						s_ShowPlayers = false;
						break;
					}
		}
	}
	s_EditorScroll.End();
}

static SPopupMenuId s_PetSkinPopupId;
static CLineInputBuffered<64> s_PetSkinSearch;

CUi::EPopupMenuFunctionResult CMenus::PopupPetSkinPicker(void *pContext, CUIRect View, bool Active)
{
	CMenus *pMenus = static_cast<CMenus *>(pContext);
	CUIRect Header, CloseBtn, SearchRow, ClearBtn;
	View.HSplitTop(26.0f, &Header, &View);
	Header.VSplitRight(26.0f, &Header, &CloseBtn);
	pMenus->Ui()->DoLabel(&Header, Localize("Choose a pet skin"), 15.0f, TEXTALIGN_ML);
	static CButtonContainer s_Close, s_ClearSearch;
	if(pMenus->DoButton_Menu(&s_Close, "×", 0, &CloseBtn))
		return CUi::POPUP_CLOSE_CURRENT;

	View.HSplitTop(6.0f, nullptr, &View);
	View.HSplitTop(24.0f, &SearchRow, &View);
	if(!s_PetSkinSearch.IsEmpty())
	{
		SearchRow.VSplitRight(24.0f, &SearchRow, &ClearBtn);
		SearchRow.VSplitRight(4.0f, &SearchRow, nullptr);
		if(pMenus->DoButton_Menu(&s_ClearSearch, "×", 0, &ClearBtn))
			s_PetSkinSearch.Clear();
	}
	s_PetSkinSearch.SetEmptyText(Localize("Search skins"));
	pMenus->Ui()->DoEditBox(&s_PetSkinSearch, &SearchRow, 11.0f);
	View.HSplitTop(8.0f, nullptr, &View);

	auto &vSkins = pMenus->GameClient()->m_Skins.SkinList().Skins();
	const char *pFilter = s_PetSkinSearch.GetString();
	std::vector<size_t> vFiltered;
	vFiltered.reserve(vSkins.size());
	int SelectedIndex = -1;
	for(size_t i = 0; i < vSkins.size(); ++i)
	{
		const char *pName = vSkins[i].SkinContainer()->Name();
		if(pFilter[0] && !str_utf8_find_nocase(pName, pFilter))
			continue;
		if(str_comp(pName, g_Config.m_ClReivPetSkin) == 0)
			SelectedIndex = static_cast<int>(vFiltered.size());
		vFiltered.push_back(i);
	}

	static CListBox s_PetSkins;
	const int Columns = std::max(2, static_cast<int>(View.w / 82.0f));
	s_PetSkins.DoStart(50.0f, vFiltered.size(), Columns, 2, SelectedIndex, &View, false);
	for(size_t k = 0; k < vFiltered.size(); ++k)
	{
		auto &Entry = vSkins[vFiltered[k]];
		const bool Selected = static_cast<int>(k) == SelectedIndex;
		const auto Item = s_PetSkins.DoNextItem(Entry.ListItemId(), Selected);
		if(!Item.m_Visible)
			continue;
		Entry.RequestLoad();
		const auto *pContainer = Entry.SkinContainer();
		const auto *pSkin = pContainer->State() == CSkins::CSkinContainer::EState::LOADED ?
					    pContainer->Skin().get() :
					    pMenus->GameClient()->m_Skins.Find("default");
		const bool Hovered = pMenus->Ui()->MouseInside(&Item.m_Rect);
		ReivStyle::DrawProfileButton(Item.m_Rect, Selected, Hovered, 5.0f, 0.72f);
		CTeeRenderInfo Tee;
		Tee.Apply(pSkin);
		Tee.m_Size = 34.0f;
		CUIRect Avatar, Caption;
		Item.m_Rect.HSplitBottom(13.0f, &Avatar, &Caption);
		pMenus->RenderTools()->RenderIdleTeeAtCenter(&Tee, Avatar.Center(), EMOTE_NORMAL);
		pMenus->Ui()->DoLabel(&Caption, pContainer->Name(), 8.5f, TEXTALIGN_MC, {.m_MaxWidth = Caption.w - 4.0f, .m_EllipsisAtEnd = true});
	}
	const int Picked = s_PetSkins.DoEnd();
	if(Picked >= 0 && Picked < static_cast<int>(vFiltered.size()))
	{
		str_copy(g_Config.m_ClReivPetSkin, vSkins[vFiltered[Picked]].SkinContainer()->Name(), sizeof(g_Config.m_ClReivPetSkin));
	}
	return CUi::POPUP_KEEP_OPEN;
}

void CMenus::RenderReivKeyBind(CUIRect &Column, CButtonContainer &Button, CButtonContainer &Clear, const char *pLabel, int &KeyCode, int &Modifiers)
{
	CUIRect Row;
	CUIRect Key;
	const bool FullRow = g_Config.m_ClReivMenus && g_Config.m_UiSettingsPage != SETTINGS_INTEGRATIONS;
	if(FullRow)
		Row = ReivStyle::Bay::ControlRow(Column);
	else
		Column.HSplitTop(25.0f, &Row, &Column);
	Row.VSplitRight(FullRow ? Row.w * 0.49f : std::min(100.0f, Row.w * 0.36f), &Row, &Key);
	Ui()->DoLabel(&Row, pLabel, FullRow ? 14.0f : 11.0f, TEXTALIGN_ML);
	const auto Result = GameClient()->m_KeyBinder.DoKeyReader(&Button, &Clear, &Key, CBindSlot(KeyCode, Modifiers), false);
	if(!Result.m_Aborted)
	{
		KeyCode = Result.m_Bind.m_Key;
		Modifiers = Result.m_Bind.m_ModifierMask;
	}
}

void CMenus::RenderPetSettings(CUIRect View)
{
	View.Margin(10.0f, &View);
	CUIRect Row, PetControls, PetPreview;
	View.VSplitLeft(View.w * 0.57f, &PetControls, &PetPreview);
	PetPreview.VSplitLeft(12.0f, nullptr, &PetPreview);

	ReivStyle::DrawProfilePanel(PetControls, 0.85f);
	PetControls.Margin(12.0f, &PetControls);
	static CScrollRegion s_PetScroll;
	s_PetScroll.Begin(&PetControls);
	const auto Title = [&](CUIRect &Column, const char *pTitle) {
		Column.HSplitTop(26.0f, &Row, &Column);
		Ui()->DoLabel(&Row, pTitle, 15.0f, TEXTALIGN_ML);
	};
	const auto Check = [&](CUIRect &Column, int &Value, const char *pLabel) {
		DoButton_CheckBoxAutoVMarginAndSet(&Value, pLabel, &Value, &Column, 20.0f);
	};
	const auto Slider = [&](CUIRect &Column, int &Value, const char *pLabel, int Min, int Max) {
		Column.HSplitTop(36.0f, &Row, &Column);
		Ui()->DoScrollbarOption(&Value, &Value, &Row, pLabel, Min, Max, &CUi::ms_LinearScrollbarScale, CUi::SCROLLBAR_OPTION_MULTILINE);
	};

	auto &PetSync = GameClient()->m_LocalProfile.Sync();
	const auto &PetProgress = PetSync.PetProfile();
	if(PetProgress.m_Level > 0)
	{
		PetControls.HSplitTop(20.0f, &Row, &PetControls);
		char aProgress[96];
		str_format(aProgress, sizeof(aProgress), Localize("Level %d · %lld XP"), PetProgress.m_Level, static_cast<long long>(PetProgress.m_Xp));
		Ui()->DoLabel(&Row, aProgress, 11.0f, TEXTALIGN_ML);
		PetControls.HSplitTop(5.0f, &Row, &PetControls);
		Row.Draw(ReivStyle::SURFACE, IGraphics::CORNER_ALL, 2.5f);
		const int64_t Span = std::max<int64_t>(1, PetProgress.m_NextLevel - PetProgress.m_LevelStart);
		const float Fraction = std::clamp((PetProgress.m_Xp - PetProgress.m_LevelStart) / static_cast<float>(Span), 0.0f, 1.0f);
		Row.w *= Fraction;
		if(Row.w > 0.0f)
			ReivStyle::DrawGradient(Graphics(), Row, 1.0f, std::min(2.5f, Row.w * 0.5f));
		PetControls.HSplitTop(5.0f, nullptr, &PetControls);
		PetControls.HSplitTop(22.0f, &Row, &PetControls);
		CUIRect Save;
		Row.VSplitRight(std::min(70.0f, Row.w * 0.32f), &Row, &Save);
		Row.VSplitRight(5.0f, &Row, nullptr);
		static CLineInputBuffered<25> s_PetName;
		static CButtonContainer s_SavePet;
		static std::string s_LastPetAccount, s_LastPetName;
		if(s_LastPetAccount != PetSync.PublicId() || s_LastPetName != PetProgress.m_Name)
		{
			s_LastPetAccount = PetSync.PublicId();
			s_LastPetName = PetProgress.m_Name;
			s_PetName.Set(PetProgress.m_Name.c_str());
		}
		s_PetName.SetEmptyText(Localize("Pet name"));
		Ui()->DoEditBox(&s_PetName, &Row, 11.0f);
		if(DoButton_Menu(&s_SavePet, PetSync.PetSavePending() ? Localize("Saving…") : Localize("Save pet"), 0, &Save))
		{
			char aName[25];
			str_copy(aName, str_utf8_skip_whitespaces(s_PetName.GetString()));
			str_utf8_trim_right(aName);
			PetSync.SavePetName(aName);
		}
	}
	else
	{
		PetControls.HSplitTop(24.0f, &Row, &PetControls);
		Ui()->DoLabel(&Row, Localize("Pet progress unavailable"), 11.0f, TEXTALIGN_ML);
	}
	Title(PetControls, Localize("Basic"));
	Check(PetControls, g_Config.m_ClReivPetShow, Localize("Show pet"));
	Check(PetControls, g_Config.m_ClReivPetShowOthers, Localize("Show pets of other Reiv players"));
	Slider(PetControls, g_Config.m_ClReivPetSize, Localize("Pet size (%)"), 10, 200);
	Slider(PetControls, g_Config.m_ClReivPetAlpha, Localize("Pet opacity (%)"), 10, 100);
	Slider(PetControls, g_Config.m_ClReivPetDistance, Localize("Pet distance"), 16, 256);

	PetControls.HSplitTop(8.0f, nullptr, &PetControls);
	Title(PetControls, Localize("Other players"));
	Check(PetControls, g_Config.m_ClReivPetPreserveOthersSize, Localize("Preserve other players' pet sizes"));

	PetControls.HSplitTop(8.0f, nullptr, &PetControls);
	Title(PetControls, Localize("Appearance"));
	PetControls.HSplitTop(30.0f, &Row, &PetControls);
	CUIRect SkinNameRect, ChooseSkinBtn;
	Row.VSplitRight(124.0f, &SkinNameRect, &ChooseSkinBtn);
	SkinNameRect.VSplitRight(6.0f, &SkinNameRect, nullptr);
	static CLineInputBuffered<sizeof(g_Config.m_ClReivPetSkin)> s_PetSkinName;
	static std::string s_PetSkinNameLoaded;
	s_PetSkinName.SetEmptyText(Localize("Pet skin name"));
	if(!s_PetSkinName.IsActive() && s_PetSkinNameLoaded != g_Config.m_ClReivPetSkin)
	{
		s_PetSkinNameLoaded = g_Config.m_ClReivPetSkin;
		s_PetSkinName.Set(s_PetSkinNameLoaded.c_str());
	}
	if(Ui()->DoEditBox(&s_PetSkinName, &SkinNameRect, 11.0f))
	{
		char aTrimmed[sizeof(g_Config.m_ClReivPetSkin)];
		str_copy(aTrimmed, str_utf8_skip_whitespaces(s_PetSkinName.GetString()));
		str_utf8_trim_right(aTrimmed);
		str_copy(g_Config.m_ClReivPetSkin, aTrimmed);
		s_PetSkinNameLoaded = g_Config.m_ClReivPetSkin;
	}
	static CButtonContainer s_ChooseSkinBtn, s_PreviewSkinBtn;
	const auto OpenSkinPicker = [&]() {
		const CUIRect Screen = *Ui()->Screen();
		const float PopupW = std::min(Screen.w * 0.78f, 760.0f);
		const float PopupH = std::min(Screen.h * 0.80f, 520.0f);
		SPopupMenuProperties Props;
		Props.m_BackgroundColor = ReivStyle::SURFACE.WithAlpha(0.96f);
		Props.m_BorderColor = ReivStyle::TEXT.WithAlpha(0.14f);
		s_PetSkinSearch.Clear();
		Ui()->DoPopupMenu(&s_PetSkinPopupId, Screen.Center().x - PopupW * 0.5f, Screen.Center().y - PopupH * 0.5f, PopupW, PopupH, this, PopupPetSkinPicker, Props);
	};
	if(DoButton_Menu(&s_ChooseSkinBtn, Localize("Choose skin"), 0, &ChooseSkinBtn))
		OpenSkinPicker();

	PetControls.HSplitTop(4.0f, nullptr, &PetControls);
	Check(PetControls, g_Config.m_ClReivPetCustomColor, Localize("Custom pet colors"));
	if(g_Config.m_ClReivPetCustomColor)
	{
		static CButtonContainer s_PetBody, s_PetFeet;
		DoLine_ColorPicker(&s_PetBody, 22.0f, 11.0f, 0.0f, &PetControls, Localize("Body"), &g_Config.m_ClReivPetBodyColor, ReivStyle::BLUE, false);
		DoLine_ColorPicker(&s_PetFeet, 22.0f, 11.0f, 0.0f, &PetControls, Localize("Feet"), &g_Config.m_ClReivPetFeetColor, ReivStyle::MINT, false);
	}
	static CButtonContainer s_PetWheelKey, s_ClearPetWheelKey;
	RenderReivKeyBind(PetControls, s_PetWheelKey, s_ClearPetWheelKey, Localize("Pet actions wheel"), g_Config.m_ClReivPetWheelKey, g_Config.m_ClReivPetWheelMods);
	static CButtonContainer s_ResetPet;
	PetControls.HSplitTop(8.0f, nullptr, &PetControls);
	PetControls.HSplitTop(23.0f, &Row, &PetControls);
	if(DoButton_Menu(&s_ResetPet, Localize("Reset to defaults"), 0, &Row))
	{
		g_Config.m_ClReivPetWheelKey = DefaultConfig::ClReivPetWheelKey;
		g_Config.m_ClReivPetWheelMods = DefaultConfig::ClReivPetWheelMods;
		g_Config.m_ClReivPetShow = DefaultConfig::ClReivPetShow;
		g_Config.m_ClReivPetShowOthers = DefaultConfig::ClReivPetShowOthers;
		g_Config.m_ClReivPetSize = DefaultConfig::ClReivPetSize;
		g_Config.m_ClReivPetDistance = DefaultConfig::ClReivPetDistance;
		g_Config.m_ClReivPetAlpha = DefaultConfig::ClReivPetAlpha;
		str_copy(g_Config.m_ClReivPetSkin, DefaultConfig::ClReivPetSkin);
		g_Config.m_ClReivPetCustomColor = DefaultConfig::ClReivPetCustomColor;
		g_Config.m_ClReivPetBodyColor = DefaultConfig::ClReivPetBodyColor;
		g_Config.m_ClReivPetFeetColor = DefaultConfig::ClReivPetFeetColor;
		g_Config.m_ClReivPetPreserveOthersSize = DefaultConfig::ClReivPetPreserveOthersSize;
	}
	s_PetScroll.AddRect(Row);
	s_PetScroll.End();

	ReivStyle::DrawProfilePanel(PetPreview, 0.85f);
	PetPreview.Margin(10.0f, &PetPreview);
	CUIRect PreviewCanvas, InfoBar, InfoTop, InfoBottom, ChangeBtn;
	PetPreview.HSplitBottom(52.0f, &PreviewCanvas, &InfoBar);
	PreviewCanvas.HSplitBottom(8.0f, &PreviewCanvas, nullptr);
	InfoBar.HSplitTop(26.0f, &InfoTop, &InfoBottom);
	InfoTop.VSplitRight(116.0f, &InfoTop, &ChangeBtn);
	InfoTop.VSplitRight(6.0f, &InfoTop, nullptr);
	Ui()->DoLabel(&InfoTop, g_Config.m_ClReivPetSkin[0] ? g_Config.m_ClReivPetSkin : "twinbop", 13.0f, TEXTALIGN_ML, {.m_MaxWidth = InfoTop.w, .m_EllipsisAtEnd = true});
	if(DoButton_Menu(&s_PreviewSkinBtn, Localize("Change skin"), 0, &ChangeBtn))
		OpenSkinPicker();
	char aInfoSummary[128];
	str_format(aInfoSummary, sizeof(aInfoSummary), "%s: %d%% · %s: %d%% · %s: %d",
		Localize("Size"), std::clamp(g_Config.m_ClReivPetSize, 10, 200),
		Localize("Opacity"), g_Config.m_ClReivPetAlpha,
		Localize("Distance"), g_Config.m_ClReivPetDistance);
	SLabelProperties InfoProps;
	InfoProps.SetColor(ReivStyle::MUTED);
	InfoProps.m_MaxWidth = InfoBottom.w;
	InfoProps.m_EllipsisAtEnd = true;
	Ui()->DoLabel(&InfoBottom, aInfoSummary, 10.5f, TEXTALIGN_ML, InfoProps);

	CTeeRenderInfo Player, Pet;
	Player.Apply(GameClient()->m_Skins.Find(g_Config.m_ClPlayerSkin));
	Player.ApplyColors(g_Config.m_ClPlayerUseCustomColor, g_Config.m_ClPlayerColorBody, g_Config.m_ClPlayerColorFeet);
	Pet.Apply(GameClient()->m_Skins.Find(g_Config.m_ClReivPetSkin));
	Pet.ApplyColors(g_Config.m_ClReivPetCustomColor, g_Config.m_ClReivPetBodyColor, g_Config.m_ClReivPetFeetColor);
	const int ClampedSize = std::clamp(g_Config.m_ClReivPetSize, 10, 200);
	const float Ratio = ClampedSize / 100.0f;
	const float Side = std::min(PreviewCanvas.w, PreviewCanvas.h);
	const vec2 PetOffset = CPet::Offset(Ratio, 1.0f);
	const float Ground = PreviewCanvas.y + PreviewCanvas.h * 0.72f;
	const float WorldScale = g_Config.m_ClReivPetShow ?
					 std::min({Side / 240.0f, Side * 0.45f / (PetOffset.x + 32.0f * Ratio),
						 Side * 0.64f / (-PetOffset.y + 32.0f * Ratio + 3.0f)}) :
					 Side / 240.0f;
	static const auto s_MapPreview = Graphics()->LoadTexture("menuimages/tutorial-profile.png", IStorage::TYPE_ALL);
	Ui()->ClipEnable(&PreviewCanvas);
	if(s_MapPreview.IsValid())
	{
		const float Zoom = std::clamp(WorldScale / (Side / 240.0f), 0.10f, 1.0f);
		const float Radius = std::min(8.0f, Side * 0.5f);
		const auto U = [&](float X) { return 0.5f + (X / PreviewCanvas.w - 0.5f) / Zoom; };
		const auto V = [&](float Y) { return 246.0f / 340.0f + (Y / PreviewCanvas.h - 0.72f) / Zoom; };
		Graphics()->TextureSet(s_MapPreview);
		Graphics()->WrapClamp();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1, 1, 1, 1);
		const auto Strip = [&](float Top, float Bottom, float InsetTop, float InsetBottom) {
			Graphics()->QuadsSetSubsetFree(U(InsetTop), V(Top), U(PreviewCanvas.w - InsetTop), V(Top),
				U(InsetBottom), V(Bottom), U(PreviewCanvas.w - InsetBottom), V(Bottom));
			const IGraphics::CFreeformItem Quad(vec2(PreviewCanvas.x + InsetTop, PreviewCanvas.y + Top), vec2(PreviewCanvas.x + PreviewCanvas.w - InsetTop, PreviewCanvas.y + Top),
				vec2(PreviewCanvas.x + InsetBottom, PreviewCanvas.y + Bottom), vec2(PreviewCanvas.x + PreviewCanvas.w - InsetBottom, PreviewCanvas.y + Bottom));
			Graphics()->QuadsDrawFreeform(&Quad, 1);
		};
		constexpr int Segments = 16;
		for(int Index = 0; Index < Segments; ++Index)
		{
			const float A = Index * (pi * 0.5f) / Segments;
			const float B = (Index + 1) * (pi * 0.5f) / Segments;
			const float Top = Radius * (1.0f - std::cos(A));
			const float Bottom = Radius * (1.0f - std::cos(B));
			const float InsetA = Radius * (1.0f - std::sin(A));
			const float InsetB = Radius * (1.0f - std::sin(B));
			Strip(Top, Bottom, InsetA, InsetB);
			Strip(PreviewCanvas.h - Bottom, PreviewCanvas.h - Top, InsetB, InsetA);
		}
		Strip(Radius, PreviewCanvas.h - Radius, 0.0f, 0.0f);
		Graphics()->QuadsEnd();
		Graphics()->WrapNormal();
	}
	Player.m_Size = 64.0f * WorldScale;
	Pet.m_Size = 64.0f * Ratio * WorldScale;
	vec2 FeetOffset;
	float FeetWidth, FeetHeight;
	const auto *pIdle = CAnimState::GetIdle();
	CRenderTools::GetRenderTeeFeetSize(pIdle, &Player, FeetOffset, FeetWidth, FeetHeight);
	const float Bottom = (-16.0f + std::max(pIdle->GetFrontFoot()->m_Y, pIdle->GetBackFoot()->m_Y)) * WorldScale + FeetOffset.y + FeetHeight;
	const vec2 Position(PreviewCanvas.Center().x - (g_Config.m_ClReivPetShow ? 14.0f * WorldScale : 0.0f), Ground - Bottom);
	const vec2 Cursor = Ui()->MousePos();
	RenderTools()->RenderTee(pIdle, &Player, EMOTE_NORMAL, CPet::LookAt(Cursor - Position), Position);
	if(g_Config.m_ClReivPetShow)
	{
		const vec2 PetPosition = Position + (PetOffset + CPet::Hover(time_get() / static_cast<double>(time_freq()))) * WorldScale;
		RenderTools()->RenderTee(pIdle, &Pet, EMOTE_NORMAL, CPet::LookAt(Cursor - PetPosition),
			PetPosition, g_Config.m_ClReivPetAlpha / 100.0f);
	}
	Ui()->ClipDisable();
}

void CMenus::RenderIslandSettings(CUIRect View)
{
	static CScrollRegion s_Scroll;
	CScrollRegionParams Params;
	s_Scroll.Begin(&View, &Params);
	View.Margin(10.0f, &View);
	CUIRect Left, Side, Row;
	CUIRect &Right = g_Config.m_ClReivMenus ? Left : Side;
	const auto Title = [&](CUIRect &Column, const char *pTitle) {
		if(g_Config.m_ClReivMenus)
			return ReivStyle::Bay::Heading(Ui(), Column, pTitle);
		Column.HSplitTop(28.0f, &Row, &Column);
		Ui()->DoLabel(&Row, pTitle, 18.0f, TEXTALIGN_ML);
	};
	const auto Check = [&](CUIRect &Column, int &Value, const char *pLabel) {
		DoButton_CheckBoxAutoVMarginAndSet(&Value, pLabel, &Value, &Column, g_Config.m_ClReivMenus ? 42.0f : 20.0f);
	};
	const auto Slider = [&](CUIRect &Column, int &Value, const char *pLabel, int Min, int Max) {
		if(g_Config.m_ClReivMenus)
			Row = ReivStyle::Bay::ControlRow(Column, 20.0f);
		else
			Column.HSplitTop(34.0f, &Row, &Column);
		Ui()->DoScrollbarOption(&Value, &Value, &Row, pLabel, Min, Max, &CUi::ms_LinearScrollbarScale, g_Config.m_ClReivMenus ? 0u : CUi::SCROLLBAR_OPTION_MULTILINE);
	};
	static int s_Sample = 0, s_Vote = 0, s_Fps = 512, s_Ping = 34, s_Animate = 0;
	static int64_t s_Started = 0;
	static CButtonContainer s_SampleButton, s_aColors[10], s_VoteColor;
	const char *apSamples[] = {Localize("Idle"), Localize("Kill notification"), Localize("Friend joined"), Localize("Race time"),
		Localize("Map finished"), Localize("Connection lost"), Localize("Reiv update available"), Localize("Global notification"),
		Localize("Friend request"), Localize("Pet level")};
	char aPetLevel[64], aFinish[64];
	str_format(aPetLevel, sizeof(aPetLevel), Localize("Pet reached level %d"), 5);
	str_format(aFinish, sizeof(aFinish), "%s · 01:23.45", Localize("Map finished"));
	const char *apValues[] = {"", "x3 Tee +2", Localize("Friend joined"), "01:23.45", aFinish, Localize("Connection lost"),
		Localize("Reiv update available"), Localize("Global notification"), Localize("Friend request"), aPetLevel};
	const char *apIcons[] = {"\uF017", "\uF54C", "\uF234", "\uF017", "\uF091", "\uF127", "\uF019", "\uF0E5", "\uF0E0", "\uF005"};
	unsigned *apColors[] = {nullptr, &g_Config.m_ClIslandKillColor, &g_Config.m_ClIslandFriendColor, &g_Config.m_ClIslandRaceColor,
		&g_Config.m_ClIslandFinishColor, &g_Config.m_ClIslandConnectionColor, nullptr, nullptr, &g_Config.m_ClIslandFriendRequestColor, nullptr};
	const unsigned aDefaults[] = {0, DefaultConfig::ClIslandKillColor, DefaultConfig::ClIslandFriendColor, DefaultConfig::ClIslandRaceColor,
		DefaultConfig::ClIslandFinishColor, DefaultConfig::ClIslandConnectionColor, 0, 0, DefaultConfig::ClIslandFriendRequestColor, 0};
	const ColorRGBA aFallbacks[] = {ReivStyle::VIOLET, ReivStyle::ISLAND_KILL_COLOR, ReivStyle::ISLAND_FRIEND_COLOR, ReivStyle::ISLAND_RACE_COLOR,
		ReivStyle::ISLAND_FINISH_COLOR, ReivStyle::ISLAND_CONNECTION_COLOR, ReivStyle::VIOLET, ReivStyle::VIOLET, ReivStyle::MINT, ReivStyle::ISLAND_FRIEND_COLOR};
	View.HSplitTop(112.0f, &Row, &View);
	ReivStyle::DrawProfilePanel(Row, 0.8f);
	const float Frame = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f);
	const float Blend = UiAnimation::Approach(Frame, 14.0f);
	static float s_Scale = g_Config.m_ClIslandSize / 100.0f;
	s_Scale = mix(s_Scale, g_Config.m_ClIslandSize / 100.0f, Blend);
	const float Scale = Ui()->Screen()->h / ReivStyle::ISLAND_REFERENCE_HEIGHT * s_Scale;
	const float Font = ReivStyle::ISLAND_FONT * Scale;
	const float BaseHeight = ReivStyle::ISLAND_HEIGHT * Scale;
	const bool Idle = s_Sample == 0;
	const bool RaceSample = s_Sample == 3;
	const bool ReplacesMain = !Idle && !RaceSample;
	const bool Vote = s_Vote && g_Config.m_ClIslandVote;
	const bool ShowClock = g_Config.m_ClIslandClock;
	const float Elapsed = (time_get() - s_Started) / static_cast<float>(time_freq());
	const int Fps = s_Animate ? 1 + static_cast<int>(Elapsed * 25.0f) % s_Fps : s_Fps;
	const int Ping = s_Animate ? static_cast<int>(Elapsed) % (s_Ping + 1) : s_Ping;
	char aFps[24]{}, aPing[24]{}, aClock[24]{};
	if(g_Config.m_ClShowfps)
		str_format(aFps, sizeof(aFps), "%d FPS", Fps);
	if(g_Config.m_ClIslandPing)
		str_format(aPing, sizeof(aPing), "%d ms", Ping);
	if(ShowClock)
		str_timestamp_format(aClock, sizeof(aClock), g_Config.m_ClIslandSeconds ? "%H:%M:%S" : "%H:%M");
	const ReivStyle::SIslandSegment aSegments[] = {
		{aClock, ReivStyle::TEXT, false},
		{ReplacesMain ? apValues[s_Sample] : "", ReivStyle::TEXT, false},
		{aPing, CRenderTools::GetPingTextColor(Ping), false},
		{aFps, ReivStyle::IslandFpsColor(Fps), false},
		{"", ReivStyle::TEXT, false},
		{"", ReivStyle::TEXT, false},
	};
	const float Telemetry = ReplacesMain ? 0.0f : 1.0f;
	const float aReveal[] = {Telemetry, 1.0f, Telemetry, Telemetry, 0, 0};
	float aWidths[6]{};
	float Needed = 30.0f * Scale;
	for(int Index = 0; Index < 6; ++Index)
	{
		const auto &Segment = aSegments[Index];
		if(!*Segment.m_pText || aReveal[Index] <= 0.01f)
			continue;
		aWidths[Index] = TextRender()->TextWidth(Font, Segment.m_pText) + (Segment.m_Record ? 8.0f * Scale : 0.0f);
		if(Index == 0)
			aWidths[Index] = TextRender()->TextWidth(Font, g_Config.m_ClIslandSeconds ? "88:88:88" : "88:88");
		Needed += (aWidths[Index] + 7.0f * Scale) * aReveal[Index];
	}
	const float TargetWidth = std::min(Row.w - 10.0f, std::max(Needed, Vote ? 155.0f * Scale : 0.0f));
	static UiAnimation::CFloat s_PreviewWidth;
	static float s_VoteHeight = Vote ? 1.0f : 0.0f;
	const float s_Width = s_PreviewWidth.Update(time_get_nanoseconds(), TargetWidth, UiAnimation::TAB);
	s_VoteHeight = UiAnimation::Visibility(s_VoteHeight, Vote, Frame);
	const char *pRaceTime = "01:23.45";
	const char *pSplit = RaceSample ? "-0.98" : "";
	static float s_TimerReveal = 0.0f, s_TimerSplitReveal = 0.0f;
	s_TimerReveal = UiAnimation::Visibility(s_TimerReveal, RaceSample, Frame);
	s_TimerSplitReveal = UiAnimation::Visibility(s_TimerSplitReveal, *pSplit, Frame);
	const float TimerBaseWidth = 55.0f * Scale;
	const float TimerWidth = TimerBaseWidth + 27.0f * Scale * s_TimerSplitReveal;
	const float TimerExtension = (TimerWidth + 7.0f * Scale) * s_TimerReveal;
	const float Width = std::min(std::max(0.0f, Row.w - 10.0f - TimerExtension), s_Width);
	const float Height = BaseHeight + ReivStyle::ISLAND_VOTE_HEIGHT * Scale * s_VoteHeight;
	const float Top = Row.y + 6.0f + g_Config.m_ClIslandTopOffset * 0.82f;
	const CUIRect Preview{Row.Center().x - (Width + TimerExtension) * 0.5f, Top, Width, Height};
	const bool Colored = !Idle || Vote;
	const ColorRGBA Base = apColors[s_Sample]             ? ReivStyle::IslandColor(*apColors[s_Sample], aDefaults[s_Sample], aFallbacks[s_Sample]) :
			       Vote                           ? ReivStyle::IslandColor(g_Config.m_ClIslandVoteColor, DefaultConfig::ClIslandVoteColor, ReivStyle::ISLAND_VOTE_COLOR) :
			       s_Sample == 6 || s_Sample == 7 ? ReivStyle::BLUE :
								aFallbacks[s_Sample];
	static ColorRGBA s_Start = ReivStyle::VIOLET, s_Middle = ReivStyle::BLUE, s_End = ReivStyle::MINT;
	s_Start = ReivStyle::MixColor(s_Start, Base, Blend);
	s_Middle = ReivStyle::MixColor(s_Middle, Colored ? ColorRGBA(Base.r * 0.32f, Base.g * 0.32f, Base.b * 0.32f) : ReivStyle::BLUE, Blend);
	s_End = ReivStyle::MixColor(s_End, Colored ? Base : ReivStyle::MINT, Blend);
	if(g_Config.m_ClStatusIsland)
	{
		const auto Atlas = g_Config.m_ClIslandSnow && !Graphics()->IsConfigModernAPI() ? GameClient()->m_Effects.WeatherSprite(1) : IGraphics::CTextureHandle{};
		const auto DrawPill = [&](const CUIRect &Body, int SnowSeed, float Reveal = 1.0f) {
			const float Radius = ReivStyle::Bay::IslandRadius(Body);
			const float Opacity = g_Config.m_ClIslandOpacity / 100.0f * Reveal;
			ReivStyle::Bay::Island(Graphics(), Body, Radius, Opacity, g_Config.m_ClReivIslandMinimal, s_Start, s_Middle, s_End);
			if(g_Config.m_ClIslandSnow)
				ReivStyle::DrawIslandSnow(Graphics(), Body, Radius, Scale, Opacity, time_get(), Atlas, SnowSeed);
		};
		if(TimerExtension > 0.1f)
		{
			const float Edge = Preview.x + Preview.w;
			const CUIRect Timer{Edge + TimerExtension - TimerWidth, Preview.y, TimerWidth, BaseHeight};
			const float Visible = std::clamp((s_TimerReveal - 0.28f) / 0.72f, 0.0f, 1.0f);
			const float Fade = Visible * Visible * (3.0f - 2.0f * Visible);
			const CUIRect Clip{Edge, Row.y, std::max(0.0f, Row.x + Row.w - Edge - 3.0f), Row.h};
			Ui()->ClipEnable(&Clip);
			DrawPill(Timer, 1, Fade);
			CUIRect Time, Split;
			Timer.VSplitLeft(TimerBaseWidth, &Time, &Split);
			SLabelProperties TimeProps;
			TimeProps.SetColor(ReivStyle::TEXT.WithMultipliedAlpha(Fade));
			Ui()->DoLabel(&Time, RaceSample ? pRaceTime : "01:23.45", Font, TEXTALIGN_MC, TimeProps);
			if(*pSplit)
			{
				SLabelProperties Prop;
				Prop.SetColor(ReivStyle::MINT.WithMultipliedAlpha(Fade * s_TimerSplitReveal));
				Ui()->DoLabel(&Split, pSplit, Font * 0.94f, TEXTALIGN_ML, Prop);
			}
			Ui()->ClipDisable();
		}
		DrawPill(Preview, 0);
		Ui()->ClipEnable(&Preview);
		CUIRect Text = Preview;
		Text.h = BaseHeight;
		if(ReplacesMain)
			ReivIsland::Notice(TextRender(), Text, Font, Scale, apIcons[s_Sample], apValues[s_Sample], Base, g_Config.m_ClIslandOpacity / 100.0f);
		else
			ReivStyle::DrawIslandLabels(Graphics(), TextRender(), {Preview.x, Preview.y + (BaseHeight - Font) * 0.5f},
				Font, Scale, apIcons[0], aSegments, aWidths, aReveal, time_get(), Preview.w, s_VoteHeight);
		if(s_VoteHeight > 0.01f)
		{
			char aVote[128]{};
			if(g_Config.m_ClIslandVoteCaller)
				str_append(aVote, "Tee  ");
			if(g_Config.m_ClIslandVoteAction)
				str_append(aVote, Localize("Call vote"));
			if(g_Config.m_ClIslandVoteReason)
				str_append(aVote, "  ·  AFK");
			ReivStyle::DrawIslandVote(Graphics(), TextRender(), Text.x, Preview.y + BaseHeight + 0.5f * Scale, Text.w,
				Scale, s_VoteHeight, 0.65f, 0.25f, aVote, g_Config.m_ClIslandVotePercent);
		}
		Ui()->ClipDisable();
	}
	if(g_Config.m_ClReivMenus)
		Left = View;
	else
	{
		View.VSplitLeft(View.w * 0.63f, &Left, &Right);
		Right.VSplitLeft(16.0f, nullptr, &Right);
	}
	if(g_Config.m_ClReivMenus)
		Row = ReivStyle::Bay::ControlRow(Left);
	else
		Left.HSplitTop(24.0f, &Row, &Left);
	if(DoButton_Menu(&s_SampleButton, apSamples[s_Sample], 0, &Row))
		s_Sample = (s_Sample + 1) % std::size(apSamples);
	Check(Left, s_Vote, Localize("Simulate a vote"));
	Left.HSplitTop(21.0f, &Row, &Left);
	Ui()->DoLabel(&Row, Localize("Hold TAB to see more island details"), 11.0f, TEXTALIGN_ML);
	if(apColors[s_Sample] && !g_Config.m_ClReivIslandMinimal)
		DoLine_ColorPicker(&s_aColors[s_Sample], 25.0f, 11.0f, 0.0f, &Left, Localize("Notification color"), apColors[s_Sample], aFallbacks[s_Sample], false);
	if(Idle)
	{
		Slider(Left, s_Fps, Localize("Preview FPS"), 1, 5000);
		Slider(Left, s_Ping, Localize("Preview ping (ms)"), 0, 999);
		const int WasAnimated = s_Animate;
		Check(Left, s_Animate, Localize("Animate preview metrics"));
		if(s_Animate && !WasAnimated)
			s_Started = time_get();
	}
	Title(Right, Localize("Status island"));
	Check(Right, g_Config.m_ClStatusIsland, Localize("Show status island"));
	if(g_Config.m_ClStatusIsland)
	{
		if(g_Config.m_ClReivMenus)
			Row = ReivStyle::Bay::SettingRow(Right);
		else
			Right.HSplitTop(20.0f, &Row, &Right);
		if(DoButton_CheckBox(&g_Config.m_ClReivIslandMinimal, Localize("Status island gradient"), !g_Config.m_ClReivIslandMinimal, &Row))
			g_Config.m_ClReivIslandMinimal ^= 1;
		Slider(Right, g_Config.m_ClIslandSize, Localize("Island size"), 75, 125);
		Slider(Right, g_Config.m_ClIslandOpacity, Localize("Island opacity"), 0, 100);
		Slider(Right, g_Config.m_ClIslandRadius, Localize("Island corner radius"), 0, 16);
		Slider(Right, g_Config.m_ClIslandTopOffset, Localize("Island distance from top"), 0, 40);
		Slider(Right, g_Config.m_ClIslandDuration, Localize("Island notification duration"), 2, 10);
		Check(Right, g_Config.m_ClIslandAlways, Localize("Always show idle island"));
		Check(Right, g_Config.m_ClIslandClock, Localize("Show local time"));
		Check(Right, g_Config.m_ClIslandSeconds, Localize("Show clock seconds"));
		Check(Right, g_Config.m_ClIslandSnow, Localize("Snow on the status island"));
		Check(Right, g_Config.m_ClIslandPing, Localize("Show ping"));
		Check(Right, g_Config.m_ClShowfps, Localize("Show FPS"));
		Check(Right, g_Config.m_ClIslandAuto, Localize("Show automatic demo recording"));
		Check(Right, g_Config.m_ClIslandManual, Localize("Show manual demo recording"));
		Title(Left, Localize("Vote display"));
		Check(Left, g_Config.m_ClIslandVote, Localize("Show votes in island"));
		if(g_Config.m_ClIslandVote)
		{
			if(!g_Config.m_ClReivIslandMinimal)
				DoLine_ColorPicker(&s_VoteColor, 25.0f, 11.0f, 0.0f, &Left, Localize("Notification color"), &g_Config.m_ClIslandVoteColor, ReivStyle::ISLAND_VOTE_COLOR, false);
			Check(Left, g_Config.m_ClIslandVoteReason, Localize("Show vote reason"));
			Check(Left, g_Config.m_ClIslandVoteCaller, Localize("Show vote caller"));
			Check(Left, g_Config.m_ClIslandVoteAction, Localize("Show vote action"));
			Check(Left, g_Config.m_ClIslandVotePercent, Localize("Show vote percentages"));
			Check(Left, g_Config.m_ClIslandVoteAfter, Localize("Show vote after voting"));
		}
	}

	s_Scroll.AddRect(CUIRect{View.x, View.y, View.w, std::max(Left.y, Right.y) - View.y});
	s_Scroll.End();
}

void CMenus::RenderQuickMessageSettings(CUIRect View)
{
	static CScrollRegion s_Scroll;
	CScrollRegionParams Params;
	s_Scroll.Begin(&View, &Params);
	View.Margin(10.0f, &View);
	CUIRect Row, Key;
	const bool Bay = g_Config.m_ClReivMenus;
	const auto Next = [&](float Size) {
		if(Bay)
			Row = ReivStyle::Bay::ControlRow(View, 24.0f);
		else
			View.HSplitTop(Size, &Row, &View);
	};
	Next(26.0f);
	Row.VSplitRight(110.0f, &Row, &Key);
	Ui()->DoLabel(&Row, Localize("Hold key to open the message wheel"), 13.0f, TEXTALIGN_ML);
	static CButtonContainer s_Key, s_Clear, s_Set;
	const auto KeyResult = GameClient()->m_KeyBinder.DoKeyReader(&s_Key, &s_Clear, &Key,
		CBindSlot(g_Config.m_ClReivQuickKey, g_Config.m_ClReivQuickMods), false);
	if(!KeyResult.m_Aborted)
	{
		g_Config.m_ClReivQuickKey = KeyResult.m_Bind.m_Key;
		g_Config.m_ClReivQuickMods = KeyResult.m_Bind.m_ModifierMask;
	}
	Next(25.0f);
	char aSet[64];
	str_format(aSet, sizeof(aSet), Localize("Message set %d"), g_Config.m_ClReivQuickSet + 1);
	if(Bay)
	{
		CUIRect Caption;
		Row.VSplitMid(&Caption, &Row, 12.0f);
		Ui()->DoLabel(&Caption, Localize("Messages"), 14.0f, TEXTALIGN_ML);
	}
	if(DoButton_Menu(&s_Set, aSet, 0, &Row))
		g_Config.m_ClReivQuickSet = (g_Config.m_ClReivQuickSet + 1) % 3;

	auto &Team = CGameClient::QuickMessageTeam();
	DoButton_CheckBoxAutoVMarginAndSet(&Team, Localize("Send to team chat"), &Team, &View, Bay ? 42.0f : 22.0f);
	auto &Count = CGameClient::QuickMessageCount();
	Next(34.0f);
	Ui()->DoScrollbarOption(&Count, &Count, &Row, Localize("Number of sectors"), 2, 8, &CUi::ms_LinearScrollbarScale, Bay ? 0u : CUi::SCROLLBAR_OPTION_MULTILINE);
	static CLineInput s_aaText[3][8];
	static CButtonContainer s_aaIcon[3][8], s_aaColor[3][8];
	const int Set = g_Config.m_ClReivQuickSet;
	const char *apIcons[] = {"?", "!", "+", "?", "?"};
	for(int Index = 0; Index < Count; ++Index)
	{
		const auto Entry = CGameClient::QuickMessage(Index);
		auto &Input = s_aaText[Set][Index];
		Input.SetBuffer(Entry.m_pText, 96);
		Next(25.0f);
		CUIRect Icon, Edit;
		Row.VSplitLeft(31.0f, &Icon, &Edit);
		if(DoButton_Menu(&s_aaIcon[Set][Index], apIcons[*Entry.m_pIcon], 0, &Icon))
			*Entry.m_pIcon = (*Entry.m_pIcon + 1) % std::size(apIcons);
		Edit.VSplitLeft(6.0f, nullptr, &Edit);
		Ui()->DoEditBox(&Input, &Edit, 12.0f);
		DoLine_ColorPicker(&s_aaColor[Set][Index], 24.0f, 12.0f, 6.0f, &View, Localize("Message color"),
			Entry.m_pColor, ReivStyle::VIOLET, false);
	}
	ReivStyle::Bay::Heading(Ui(), View, Localize("Bind wheels"));
	static int s_Wheel = 0;
	static CButtonContainer s_WheelChoice, s_AddBindSlot, s_KeyButtons[CGameClient::NUM_BIND_WHEELS][2];
	Next(25.0f);
	char aWheelTitle[64];
	str_format(aWheelTitle, sizeof(aWheelTitle), Localize("Bind wheel %d"), s_Wheel + 1);
	if(DoButton_Menu(&s_WheelChoice, aWheelTitle, 0, &Row))
		s_Wheel = (s_Wheel + 1) % CGameClient::NUM_BIND_WHEELS;
	const auto Settings = CGameClient::BindWheelSettings(s_Wheel);
	Next(24.0f);
	Row.VSplitRight(110.0f, &Row, &Key);
	Ui()->DoLabel(&Row, Localize("Hold key to open the bind wheel"), 12.0f, TEXTALIGN_ML);
	const CBindSlot Current(*Settings.m_pKey, *Settings.m_pMods);
	const auto Result = GameClient()->m_KeyBinder.DoKeyReader(&s_KeyButtons[s_Wheel][0], &s_KeyButtons[s_Wheel][1], &Key, Current, false);
	if(!Result.m_Aborted && Result.m_Bind != Current)
	{
		*Settings.m_pKey = Result.m_Bind == EMPTY_BIND_SLOT ? 0 : Result.m_Bind.m_Key;
		*Settings.m_pMods = Result.m_Bind == EMPTY_BIND_SLOT ? 0 : Result.m_Bind.m_ModifierMask;
	}
	bool Conflict = *Settings.m_pKey > 0 &&
			((*Settings.m_pKey == g_Config.m_ClReivQuickKey && *Settings.m_pMods == g_Config.m_ClReivQuickMods) ||
				(*Settings.m_pKey == g_Config.m_ClReivPetWheelKey && *Settings.m_pMods == g_Config.m_ClReivPetWheelMods) ||
				(*Settings.m_pKey == g_Config.m_ClWeaponWheelKey && *Settings.m_pMods == g_Config.m_ClWeaponWheelMods));
	for(int Wheel = 0; Wheel < CGameClient::NUM_BIND_WHEELS; ++Wheel)
	{
		const auto Other = CGameClient::BindWheelSettings(Wheel);
		if(Wheel != s_Wheel && *Settings.m_pKey && *Settings.m_pKey == *Other.m_pKey && *Settings.m_pMods == *Other.m_pMods)
			Conflict = true;
	}
	const int BindKey = *Settings.m_pKey;
	const int BindMods = *Settings.m_pMods;
	const auto &Binds = GameClient()->m_Binds;
	const bool HasBind = BindKey >= KEY_FIRST && BindKey < KEY_LAST &&
			     (Binds.Get(BindKey, BindMods)[0] || Binds.Get(BindKey, KeyModifier::NONE)[0]);
	if(Conflict || HasBind)
	{
		View.HSplitTop(18.0f, &Row, &View);
		Ui()->DoLabel(&Row, Conflict ? Localize("This shortcut is assigned to another wheel") : Localize("This key already has a bind"), 11.0f, TEXTALIGN_ML);
	}
	View.HSplitTop(198.0f, &Row, &View);
	ReivStyle::Bay::Panel(Row, Ui()->m_DrawOpacity);
	GameClient()->RenderBindWheelPreview(s_Wheel, Row);
	if(*Settings.m_pCount < CGameClient::NUM_BIND_WHEEL_SLOTS)
	{
		Next(24.0f);
		if(DoButton_Menu(&s_AddBindSlot, Localize("Add sector"), 0, &Row))
			++*Settings.m_pCount;
	}
	struct CSlotEditor
	{
		CLineInput m_Name, m_Command;
		CButtonContainer m_Icon, m_Color, m_Up, m_Down, m_Remove;
	};
	static CSlotEditor s_aaSlots[CGameClient::NUM_BIND_WHEELS][CGameClient::NUM_BIND_WHEEL_SLOTS];
	const auto SwapSlots = [](CGameClient::CBindWheelSlot A, CGameClient::CBindWheelSlot B) {
		char aName[64], aCmd[256];
		str_copy(aName, A.m_pName);
		str_copy(aCmd, A.m_pCommand);
		str_copy(A.m_pName, B.m_pName, sizeof(aName));
		str_copy(A.m_pCommand, B.m_pCommand, sizeof(aCmd));
		str_copy(B.m_pName, aName, sizeof(aName));
		str_copy(B.m_pCommand, aCmd, sizeof(aCmd));
		std::swap(*A.m_pIcon, *B.m_pIcon);
		std::swap(*A.m_pColor, *B.m_pColor);
	};
	for(int Index = 0; Index < *Settings.m_pCount; ++Index)
	{
		const auto Slot = CGameClient::BindWheelSlot(s_Wheel, Index);
		auto &Editor = s_aaSlots[s_Wheel][Index];
		CUIRect Icon, Remove, Up, Down;
		Next(25.0f);
		Row.VSplitLeft(32.0f, &Icon, &Row);
		Row.VSplitRight(32.0f, &Row, &Remove);
		Row.VSplitRight(32.0f, &Row, &Down);
		Row.VSplitRight(32.0f, &Row, &Up);
		if(DoButton_Menu(&Editor.m_Icon, CGameClient::BindWheelIcon(*Slot.m_pIcon), 0, &Icon))
			*Slot.m_pIcon = (*Slot.m_pIcon + 1) % 6;
		Editor.m_Name.SetBuffer(Slot.m_pName, 64);
		Editor.m_Name.SetEmptyText(Localize("Action name"));
		Ui()->DoEditBox(&Editor.m_Name, &Row, 12.0f);
		if(Index > 0 && DoButton_Menu(&Editor.m_Up, "↑", 0, &Up))
			SwapSlots(Slot, CGameClient::BindWheelSlot(s_Wheel, Index - 1));
		if(Index + 1 < *Settings.m_pCount && DoButton_Menu(&Editor.m_Down, "↓", 0, &Down))
			SwapSlots(Slot, CGameClient::BindWheelSlot(s_Wheel, Index + 1));
		if(DoButton_Menu(&Editor.m_Remove, "×", 0, &Remove))
		{
			for(int Move = Index; Move + 1 < *Settings.m_pCount; ++Move)
				SwapSlots(CGameClient::BindWheelSlot(s_Wheel, Move), CGameClient::BindWheelSlot(s_Wheel, Move + 1));
			const auto Last = CGameClient::BindWheelSlot(s_Wheel, --*Settings.m_pCount);
			Last.m_pName[0] = Last.m_pCommand[0] = 0;
			*Last.m_pIcon = 0;
			*Last.m_pColor = DefaultConfig::ClBindWheel1Slot1Color;
			break;
		}
		Next(25.0f);
		Editor.m_Command.SetBuffer(Slot.m_pCommand, 256);
		Editor.m_Command.SetEmptyText(Localize("Local console command"));
		Ui()->DoEditBox(&Editor.m_Command, &Row, 12.0f);
		DoLine_ColorPicker(&Editor.m_Color, 24.0f, 12.0f, 6.0f, &View, Localize("Action color"),
			Slot.m_pColor, ReivStyle::VIOLET, false);
	}
	s_Scroll.AddRect({View.x, View.y, View.w, 1.0f});
	s_Scroll.End();
}

void CMenus::RenderReivSettings(CUIRect View)
{
	const auto SearchingFor = [&](const char *pLabel) {
		return Ui()->IsSettingsSearchTarget(pLabel);
	};
	static CScrollRegion s_aScrollRegions[SETTINGS_LENGTH];
	CScrollRegion &s_ScrollRegion = s_aScrollRegions[g_Config.m_UiSettingsPage];
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 48.0f;
	s_ScrollRegion.Begin(&View, &ScrollParams);
	View.VMargin(4.0f, &View);

	const bool SingleList = g_Config.m_ClReivMenus;
	CUIRect Left = View, Side, Row;
	// Legacy pages advance two independent cursors. REIV stacks sections
	// in declaration order and measures the actual height of visible rows.
	CUIRect &Right = SingleList ? Left : Side;
	if(!SingleList)
		View.VSplitMid(&Left, &Right, 20.0f);
	const auto Next = [&](CUIRect &Column, CUIRect &Line, float Height) {
		if(SingleList)
			Line = ReivStyle::Bay::ControlRow(Column, std::min(Height, 24.0f));
		else
			Column.HSplitTop(Height, &Line, &Column);
	};
	const auto Title = [&](CUIRect &Column, const char *pTitle) {
		if(SingleList)
			return ReivStyle::Bay::Heading(Ui(), Column, pTitle);
		Column.HSplitTop(30.0f, &Row, &Column);
		Ui()->DoLabel(&Row, pTitle, 19.0f, TEXTALIGN_ML);
	};
	const auto Check = [&](CUIRect &Column, int &Value, const char *pLabel) {
		if(g_Config.m_ClReivMenus)
		{
			const CUIRect Line = ReivStyle::Bay::SettingRow(Column, 42.0f);
			if(DoButton_CheckBox(&Value, pLabel, Value, &Line))
				Value ^= 1;
		}
		else
			DoButton_CheckBoxAutoVMarginAndSet(&Value, pLabel, &Value, &Column, 20.0f);
	};
	const auto Slider = [&](CUIRect &Column, int &Value, const char *pLabel, int Min, int Max) {
		Next(Column, Row, SingleList ? 21.0f : 36.0f);
		Ui()->DoScrollbarOption(&Value, &Value, &Row, pLabel, Min, Max, &CUi::ms_LinearScrollbarScale, SingleList ? 0u : CUi::SCROLLBAR_OPTION_MULTILINE);
	};
	const auto ColorRow = [&](CUIRect &Column, CButtonContainer *pId, const char *pLabel, unsigned *pValue, ColorRGBA Default) {
		CUIRect Line;
		Next(Column, Line, 25.0f);
		DoLine_ColorPicker(pId, 25.0f, SingleList ? 14.0f : 13.0f, 0.0f, &Line, pLabel, pValue, Default, false);
	};
	const auto Cycle = [&](CUIRect &Column, CButtonContainer &Id, int &Value, const char *pLabel, const char *const *ppLabels, int Count) {
		Next(Column, Row, 23.0f);
		if(SingleList)
		{
			CUIRect Caption;
			Row.VSplitMid(&Caption, &Row, 12.0f);
			Ui()->DoLabel(&Caption, pLabel, 14.0f, TEXTALIGN_ML);
			if(ReivStyle::Bay::Button(Ui(), Graphics(), &Id, Row, ppLabels[Value], ReivStyle::Bay::ERole::Segment))
				Value = (Value + 1) % Count;
			return;
		}
		char aLabel[128];
		str_format(aLabel, sizeof(aLabel), "%s: %s", pLabel, ppLabels[Value]);
		if(DoButton_Menu(&Id, aLabel, 0, &Row))
			Value = (Value + 1) % Count;
		Column.HSplitTop(5.0f, nullptr, &Column);
	};

	auto &Binds = GameClient()->m_Binds;

	static CButtonContainer s_aReset[SETTINGS_LENGTH];
	const auto ResetPage = [&]() {
		CUIRect Reset{View.x, std::max(Left.y, Right.y) + 12.0f, Left.w, 24.0f};
		s_ScrollRegion.AddRect(Reset);
		if(g_Config.m_ClReivMenus)
			return int(ReivStyle::Bay::Button(Ui(), Graphics(), &s_aReset[g_Config.m_UiSettingsPage], Reset, Localize("Reset to defaults"), ReivStyle::Bay::ERole::Navigation, "\uF2EA"));
		return DoButton_Menu(&s_aReset[g_Config.m_UiSettingsPage], Localize("Reset to defaults"), 0, &Reset);
	};
	switch(g_Config.m_UiSettingsPage)
	{
	case SETTINGS_INTEGRATIONS:
	{
		if(!SingleList)
			Title(Left, Localize("Integrations"));
		Check(Left, g_Config.m_ClReivDiscordPresence, Localize("Show Reiv activity in Discord"));
		if(ResetPage())
		{
			g_Config.m_ClReivDiscordPresence = DefaultConfig::ClReivDiscordPresence;
		}
		s_ScrollRegion.End();
		break;
	}
	case SETTINGS_REIV_SOUND:
	{
		if(!SingleList)
			Title(Left, Localize("Sounds"));
		Check(Left, g_Config.m_SndReivMenuHover, Localize("Play sound on button hover"));
		Check(Left, g_Config.m_SndReivMenuClick, Localize("Play sound on button click"));
		if(SingleList)
			Row = ReivStyle::Bay::SettingRow(Left);
		else
			Next(Left, Row, 23.0f);
		CUIRect Label, Selector;
		Row.VSplitMid(&Label, &Selector, 8.0f);
		Ui()->DoLabel(&Label, Localize("Menu sound style"), 12.0f, TEXTALIGN_ML);
		static CUi::SDropDownState s_Style;
		static CScrollRegion s_StyleScroll;
		s_Style.m_SelectionPopupContext.m_pScrollRegion = &s_StyleScroll;
		const char *apStyles[] = {Localize("Original Reiv"), Localize("Soft wood"), Localize("Glass")};
		g_Config.m_SndReivMenuStyle = Ui()->DoDropDown(&Selector, g_Config.m_SndReivMenuStyle, apStyles, std::size(apStyles), s_Style);
		if(ResetPage())
		{
			g_Config.m_SndReivMenuClick = DefaultConfig::SndReivMenuClick;
			g_Config.m_SndReivMenuHover = DefaultConfig::SndReivMenuHover;
			g_Config.m_SndReivMenuStyle = DefaultConfig::SndReivMenuStyle;
		}
		s_ScrollRegion.End();
		break;
	}
	case SETTINGS_REIV_CHAT:
	{
		Title(Left, Localize("Chat bubbles"));
		Check(Left, g_Config.m_ClChatBubbles, Localize("Show chat bubbles"));
		Check(Left, g_Config.m_ClShowOwnChatBubble, Localize("Show my own chat bubble"));
		if(g_Config.m_ClChatBubbles)
		{
			Check(Left, g_Config.m_ClReivBubbleMinimal, Localize("Minimal chat bubbles"));
			Slider(Left, g_Config.m_ClBubbleRadius, Localize("Corner radius"), 0, 16);
			Slider(Left, g_Config.m_ClBubbleOpacity, Localize("Background opacity"), 0, 100);
			Check(Left, g_Config.m_ClBubbleGradient, Localize("Chat bubble gradient"));
			Check(Left, g_Config.m_ClBubbleOutline, Localize("Chat bubble text glow"));
			Slider(Left, g_Config.m_ClBubbleDuration, Localize("Duration in seconds"), 1, 15);
		}
		static CButtonContainer s_TypingAnimation;
		const char *apTyping[] = {Localize("Slide in"), Localize("Fade in")};
		Cycle(Left, s_TypingAnimation, g_Config.m_ClTypingAnimation, Localize("Typing animation"), apTyping, std::size(apTyping));
		Title(Right, Localize("Chat translation"));
		Check(Right, g_Config.m_ClReivChatTranslate, Localize("Translate public chat through Reiv"));
		Check(Right, g_Config.m_ClReivChatTranslateOutgoing, Localize("Translate my chat messages before sending"));
		const auto TranslationBind = [&](CButtonContainer &KeyButton, CButtonContainer &ClearButton, const char *pLabel, const char *pCommand) {
			CUIRect Key;
			Right.HSplitTop(4.0f, nullptr, &Right);
			Next(Right, Row, 23.0f);
			Row.VSplitRight(std::min(100.0f, Row.w * 0.36f), &Row, &Key);
			Ui()->DoLabel(&Row, pLabel, 11.0f, TEXTALIGN_ML);
			CBindSlot Current = EMPTY_BIND_SLOT;
			for(int Mask = 0; Mask < KeyModifier::COMBINATION_COUNT && Current == EMPTY_BIND_SLOT; ++Mask)
				for(int Id = KEY_FIRST; Id < KEY_LAST; ++Id)
					if(str_comp(Binds.Get(Id, Mask), pCommand) == 0)
					{
						Current = CBindSlot(Id, Mask);
						break;
					}
			const auto Changed = GameClient()->m_KeyBinder.DoKeyReader(&KeyButton, &ClearButton, &Key, Current, false);
			if(Changed.m_Aborted || Changed.m_Bind == Current)
				return;
			if(Current != EMPTY_BIND_SLOT)
				Binds.Bind(Current.m_Key, "", false, Current.m_ModifierMask);
			if(Changed.m_Bind != EMPTY_BIND_SLOT)
				Binds.Bind(Changed.m_Bind.m_Key, pCommand, false, Changed.m_Bind.m_ModifierMask);
		};
		static CButtonContainer s_IncomingKey, s_ClearIncomingKey, s_OutgoingKey, s_ClearOutgoingKey;
		constexpr const char *pIncomingCommand = "toggle cl_reiv_chat_translate 0 1";
		constexpr const char *pOutgoingCommand = "toggle cl_reiv_chat_translate_outgoing 0 1";
		TranslationBind(s_IncomingKey, s_ClearIncomingKey, Localize("Toggle incoming chat translation"), pIncomingCommand);
		TranslationBind(s_OutgoingKey, s_ClearOutgoingKey, Localize("Toggle outgoing chat translation"), pOutgoingCommand);

		const char *apLanguages[] = {
			Localize("English"), Localize("Russian"), Localize("Ukrainian"), Localize("German"), Localize("French"),
			Localize("Spanish"), Localize("Polish"), Localize("Portuguese"), Localize("Turkish"), Localize("Chinese")};
		const auto LanguageButton = [&](CButtonContainer &Button, int &Language, const char *pLabel) {
			char aLabel[128];
			str_format(aLabel, sizeof(aLabel), "%s: %s", pLabel, apLanguages[Language]);
			Next(Right, Row, 24.0f);
			if(DoButton_Menu(&Button, aLabel, 0, &Row))
				Language = (Language + 1) % std::size(apLanguages);
		};
		static CButtonContainer s_IncomingLanguage, s_OutgoingLanguage;
		if(g_Config.m_ClReivChatTranslate)
			LanguageButton(s_IncomingLanguage, g_Config.m_ClReivChatLanguage, Localize("Received chat language"));
		if(g_Config.m_ClReivChatTranslateOutgoing)
			LanguageButton(s_OutgoingLanguage, g_Config.m_ClReivChatOutgoingLanguage, Localize("My message language"));
		if(ResetPage())
		{
			g_Config.m_ClChatBubbles = DefaultConfig::ClChatBubbles;
			g_Config.m_ClShowOwnChatBubble = DefaultConfig::ClShowOwnChatBubble;
			g_Config.m_ClReivBubbleMinimal = DefaultConfig::ClReivBubbleMinimal;
			g_Config.m_ClBubbleRadius = DefaultConfig::ClBubbleRadius;
			g_Config.m_ClBubbleOpacity = DefaultConfig::ClBubbleOpacity;
			g_Config.m_ClBubbleGradient = DefaultConfig::ClBubbleGradient;
			g_Config.m_ClBubbleOutline = DefaultConfig::ClBubbleOutline;
			g_Config.m_ClBubbleDuration = DefaultConfig::ClBubbleDuration;
			g_Config.m_ClTypingAnimation = DefaultConfig::ClTypingAnimation;
			g_Config.m_ClReivChatTranslate = DefaultConfig::ClReivChatTranslate;
			g_Config.m_ClReivChatTranslateSystem = DefaultConfig::ClReivChatTranslateSystem;
			g_Config.m_ClReivChatTranslateOutgoing = DefaultConfig::ClReivChatTranslateOutgoing;
			g_Config.m_ClReivChatLanguage = DefaultConfig::ClReivChatLanguage;
			g_Config.m_ClReivChatOutgoingLanguage = DefaultConfig::ClReivChatOutgoingLanguage;
			g_Config.m_ClBubbleColor = DefaultConfig::ClBubbleColor;
			for(int Mask = 0; Mask < KeyModifier::COMBINATION_COUNT; ++Mask)
				for(int Id = KEY_FIRST; Id < KEY_LAST; ++Id)
				{
					const char *pBind = Binds.Get(Id, Mask);
					if(str_comp(pBind, pIncomingCommand) == 0 || str_comp(pBind, pOutgoingCommand) == 0)
						Binds.Bind(Id, "", false, Mask);
				}
		}
		s_ScrollRegion.End();
		break;
	}
	case SETTINGS_INTERFACE:
	{
		Title(Left, Localize("AFK indicator"));
		Check(Left, g_Config.m_ClAfkIndicator, Localize("Show AFK by name"));
		Check(Left, g_Config.m_ClAfkScoreboard, Localize("Show AFK on scoreboard"));
		if(g_Config.m_ClAfkIndicator || g_Config.m_ClAfkScoreboard)
		{
			static CButtonContainer s_AfkColor;
			Slider(Left, g_Config.m_ClAfkDelay, Localize("Estimated AFK delay (seconds)"), 5, 300);
			Check(Left, g_Config.m_ClAfkShowTime, Localize("Show observed idle time"));
			Check(Left, g_Config.m_ClAfkHideSelf, Localize("Hide AFK for own players"));
			Check(Left, g_Config.m_ClAfkHideFriends, Localize("Hide AFK for friends"));
			Check(Left, g_Config.m_ClAfkHideOthers, Localize("Hide AFK for other players"));
			Check(Left, g_Config.m_ClAfkHideSpectators, Localize("Hide AFK for spectators"));
			ColorRow(Left, &s_AfkColor, Localize("AFK indicator color"),
				&g_Config.m_ClAfkIndicatorColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClAfkIndicatorColor)));
		}

		Title(Right, Localize("Frozen Tees HUD"));
		static CButtonContainer s_FrozenLastColor;
		Check(Right, g_Config.m_ClFrozenTeesHud, Localize("Show last unfrozen player label"));
		static CLineInput s_LastText;
		s_LastText.SetBuffer(g_Config.m_ClFrozenLastText, sizeof(g_Config.m_ClFrozenLastText));
		s_LastText.SetEmptyText("LAST");
		Next(Right, Row, 24.0f);
		if(SingleList)
		{
			CUIRect Caption;
			Row.VSplitMid(&Caption, &Row, 12.0f);
			Ui()->DoLabel(&Caption, Localize("Panel text"), 14.0f, TEXTALIGN_ML);
		}
		Ui()->DoEditBox(&s_LastText, &Row, 12.0f);
		ColorRow(Right, &s_FrozenLastColor, Localize("Text color"),
			&g_Config.m_ClFrozenLastColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClFrozenLastColor)));
		Title(Right, Localize("Death recap"));
		Check(Right, g_Config.m_ClDeathRecap, Localize("Show death recap in TAB"));
		Slider(Right, g_Config.m_ClDeathRecapSeconds, Localize("Death recap duration"), 1, 12);
		Slider(Right, g_Config.m_ClDeathRecapSize, Localize("Size"), 60, 160);
		static CButtonContainer s_RecapColor;
		ColorRow(Right, &s_RecapColor, Localize("Death recap accent"),
			&g_Config.m_ClDeathRecapColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClDeathRecapColor)));
		Title(Right, Localize("Nemesis"));
		Slider(Right, g_Config.m_ClNemesisThreshold, Localize("Nemesis threshold (0 off)"), 0, 10);
		if(g_Config.m_ClNemesisThreshold)
		{
			static CButtonContainer s_NemesisIcon;
			const char *apNemesisIcons[] = {Localize("Star"), Localize("Diamond"), Localize("Cross")};
			Cycle(Right, s_NemesisIcon, g_Config.m_ClNemesisIcon, Localize("Nemesis icon"), apNemesisIcons, std::size(apNemesisIcons));
		}
		Title(Right, Localize("Combat counter"));
		Next(Right, Row, 24.0f);
		static CButtonContainer s_CombatScope;
		const char *apCombatScopes[] = {Localize("Off"), Localize("Current map"), Localize("Current session"), Localize("Lifetime")};
		if(DoButton_Menu(&s_CombatScope, apCombatScopes[g_Config.m_ClCombatCounter], 0, &Row))
			g_Config.m_ClCombatCounter = (g_Config.m_ClCombatCounter + 1) % std::size(apCombatScopes);
		Check(Right, g_Config.m_ClCombatCounterSuicides, Localize("Include suicides"));
		Next(Right, Row, 24.0f);
		static CButtonContainer s_ResetMapCombat;
		if(DoButton_Menu(&s_ResetMapCombat, Localize("Reset map counters"), 0, &Row))
			Console()->ExecuteLine("reiv_combat_reset", IConsole::CLIENT_ID_GAME);
		Right.HSplitTop(4.0f, nullptr, &Right);
		Next(Right, Row, 24.0f);
		static CButtonContainer s_ResetCombat;
		if(DoButton_Menu(&s_ResetCombat, Localize("Reset map and session counters"), 0, &Row))
			Console()->ExecuteLine("reiv_combat_reset 1", IConsole::CLIENT_ID_GAME);

		static CButtonContainer s_Aspect;
		const char *apAspects[] = {Localize("Native"), "4:3", "5:4", "16:9", "16:10", "21:9"};
		Title(Left, Localize("Display"));
		Check(Left, g_Config.m_ClReivMenus, Localize("Use REIV menus"));
		Cycle(Left, s_Aspect, g_Config.m_UiStretch, Localize("Stretched aspect ratio"), apAspects, std::size(apAspects));
		static CButtonContainer s_InterfaceFont;
		static CButtonContainer s_aFontButtons[std::size(CGameClient::AP_INTERFACE_FONTS)];
		static bool s_FontList = false;
		Title(Left, Localize("Interface"));

		static CButtonContainer s_NameplatePing;
		const char *apPingModes[] = {Localize("Off"), Localize("Dot"), Localize("Number")};
		Cycle(Left, s_NameplatePing, g_Config.m_ClNamePlatesPing, Localize("Ping beside player names"), apPingModes, std::size(apPingModes));
		Check(Left, g_Config.m_ClReivAnimations, Localize("Enable interface animations"));
		Left.HSplitTop(3.0f, nullptr, &Left);
		Next(Left, Row, 24.0f);
		char aFontLabel[128];
		str_format(aFontLabel, sizeof(aFontLabel), "%s: %s", Localize("Interface font"), CGameClient::AP_INTERFACE_FONTS[g_Config.m_ClInterfaceFont]);
		if(SingleList)
		{
			CUIRect Caption;
			Row.VSplitMid(&Caption, &Row, 12.0f);
			Ui()->DoLabel(&Caption, Localize("Interface font"), 14.0f, TEXTALIGN_ML);
		}
		if(DoButton_Menu(&s_InterfaceFont, SingleList ? CGameClient::AP_INTERFACE_FONTS[g_Config.m_ClInterfaceFont] : aFontLabel, s_FontList, &Row))
			s_FontList = !s_FontList;
		static CScrollRegion s_FontScroll;
		bool FontHovered = false;
		if(s_FontList)
		{
			CUIRect FontViewport;
			Left.HSplitTop(5 * 25.0f, &FontViewport, &Left);
			FontHovered = Ui()->MouseHovered(&FontViewport);
			CScrollRegionParams FontParams;
			FontParams.m_ScrollUnit = 25.0f;
			s_FontScroll.Begin(&FontViewport, &FontParams);
			for(size_t Index = 0; Index < std::size(CGameClient::AP_INTERFACE_FONTS); ++Index)
			{
				FontViewport.HSplitTop(25.0f, &Row, &FontViewport);
				if(!s_FontScroll.AddRect(Row))
					continue;
				TextRender()->SetFontPreview(CGameClient::AP_INTERFACE_FONTS[Index]);
				const bool Selected = DoButton_Menu(&s_aFontButtons[Index], CGameClient::AP_INTERFACE_FONTS[Index], g_Config.m_ClInterfaceFont == static_cast<int>(Index), &Row);
				TextRender()->SetFontPreview(nullptr);
				if(Selected)
				{
					g_Config.m_ClInterfaceFont = static_cast<int>(Index);
					s_FontList = false;
				}
			}
			s_FontScroll.End();
		}

		Check(Right, g_Config.m_ClReivUpdateNotify, Localize("Show Reiv update notifications"));
		static CButtonContainer s_Scroll4, s_ClearScroll4, s_Scroll8, s_ClearScroll8;
		RenderReivKeyBind(Right, s_Scroll4, s_ClearScroll4, Localize("Fast scrolling ×4"), g_Config.m_ClReivScroll4Key, g_Config.m_ClReivScroll4Mods);
		RenderReivKeyBind(Right, s_Scroll8, s_ClearScroll8, Localize("Fast scrolling ×8"), g_Config.m_ClReivScroll8Key, g_Config.m_ClReivScroll8Mods);
		Check(Right, g_Config.m_ClClientBadges, Localize("Show client identifiers (self-reported)"));
		if(g_Config.m_ClClientBadges)
			Check(Right, g_Config.m_ClUnknownClientBadges, Localize("Mark unknown clients"));
		if(ResetPage())
		{
			g_Config.m_ClReivScroll4Key = DefaultConfig::ClReivScroll4Key;
			g_Config.m_ClReivScroll4Mods = DefaultConfig::ClReivScroll4Mods;
			g_Config.m_ClReivScroll8Key = DefaultConfig::ClReivScroll8Key;
			g_Config.m_ClReivScroll8Mods = DefaultConfig::ClReivScroll8Mods;
			g_Config.m_ClReivMenus = DefaultConfig::ClReivMenus;
			g_Config.m_UiStretch = DefaultConfig::UiStretch;
			g_Config.m_ClReivAnimations = DefaultConfig::ClReivAnimations;
			g_Config.m_ClInterfaceFont = DefaultConfig::ClInterfaceFont;
			g_Config.m_ClNamePlatesPing = DefaultConfig::ClNamePlatesPing;
			g_Config.m_ClReivUpdateNotify = DefaultConfig::ClReivUpdateNotify;
			g_Config.m_ClClientBadges = DefaultConfig::ClClientBadges;
			g_Config.m_ClUnknownClientBadges = DefaultConfig::ClUnknownClientBadges;
		}
		s_ScrollRegion.End();
		if(FontHovered && s_FontList)
			Ui()->SetHotScrollRegion(&s_FontScroll);
		break;
	}
	case SETTINGS_EFFECTS:
	{
		Title(Right, Localize("Freeze colors"));
		Check(Right, g_Config.m_ClFreezeColorSelf, Localize("Customize frozen Tees"));
		if(g_Config.m_ClFreezeColorSelf)
		{
			static CLineInput s_FreezeSkin;
			static CButtonContainer s_TrashBag, s_ClearFreezeSkin, s_aFreezeColors[3];
			Next(Right, Row, 20.0f);
			Ui()->DoLabel(&Row, Localize("Frozen skin name"), 12.0f, TEXTALIGN_ML);
			Next(Right, Row, 24.0f);
			s_FreezeSkin.SetBuffer(g_Config.m_ClFreezeSkin, sizeof(g_Config.m_ClFreezeSkin));
			s_FreezeSkin.SetEmptyText(Localize("Keep original skin"));
			Ui()->DoEditBox(&s_FreezeSkin, &Row, 12.0f);
			Next(Right, Row, 24.0f);
			CUIRect Trash, Clear;
			Row.VSplitMid(&Trash, &Clear, 4.0f);
			if(DoButton_Menu(&s_TrashBag, Localize("Trash bag"), 0, &Trash))
				s_FreezeSkin.Set("reiv_trash_bag");
			if(DoButton_Menu(&s_ClearFreezeSkin, Localize("Reset"), 0, &Clear))
				s_FreezeSkin.Clear();
			const char *apLabels[] = {Localize("Body color"), Localize("Feet color"), Localize("Outline color")};
			unsigned *apColors[] = {&g_Config.m_ClFreezeColorSelfBody, &g_Config.m_ClFreezeColorSelfFeet, &g_Config.m_ClFreezeColorSelfOutline};
			const unsigned aDefaults[] = {DefaultConfig::ClFreezeColorSelfBody, DefaultConfig::ClFreezeColorSelfFeet, DefaultConfig::ClFreezeColorSelfOutline};
			for(int Index = 0; Index < 3; ++Index)
				ColorRow(Right, &s_aFreezeColors[Index], apLabels[Index],
					apColors[Index], color_cast<ColorRGBA>(ColorHSLA(aDefaults[Index])));
			Slider(Right, g_Config.m_ClFreezeColorSelfShade, Localize("Darkening"), 0, 100);
			Slider(Right, g_Config.m_ClFreezeColorSelfOpacity, Localize("Opacity"), 0, 100);
			Slider(Right, g_Config.m_ClFreezeOutlineOpacity, Localize("Outline opacity"), 0, 100);
		}

		Title(Left, Localize("Effects"));
		Check(Left, g_Config.m_ClReivJumpEffects, Localize("Use Reiv double jump effects"));
		Check(Left, g_Config.m_ClReivSpawnEffects, Localize("Use Reiv spawn effects"));
		Title(Left, Localize("Motion blur"));
		Check(Left, g_Config.m_ClReivMotionBlur, Localize("Enable motion blur"));
		if(g_Config.m_ClReivMotionBlur || SearchingFor(Localize("Motion blur strength (%)")))
			Slider(Left, g_Config.m_ClReivMotionBlurStrength, Localize("Motion blur strength (%)"), 1, 300);
		Check(Left, g_Config.m_ClReivLaserEffects, Localize("Enhanced laser effects"));
		Check(Left, g_Config.m_ClReivLaserPulse, Localize("Traveling laser pulse"));
		if(g_Config.m_ClReivLaserPulse || SearchingFor(Localize("Laser pulse length (%)")))
			Slider(Left, g_Config.m_ClReivLaserPulseLength, Localize("Laser pulse length (%)"), 10, 95);
		static int s_LaserType = 0;
		static CButtonContainer s_LaserTypeButton, s_aLaserColor[2], s_JumpColor;
		const char *apLaserTypes[] = {Localize("Laser"), Localize("Shotgun")};
		Cycle(Left, s_LaserTypeButton, s_LaserType, Localize("Beam type"), apLaserTypes, std::size(apLaserTypes));
		const bool Shotgun = s_LaserType == 1;
		int &Width = Shotgun ? g_Config.m_ClReivShotgunWidth : g_Config.m_ClReivLaserWidth;
		int &Opacity = Shotgun ? g_Config.m_ClReivShotgunOpacity : g_Config.m_ClReivLaserOpacity;
		int &Custom = Shotgun ? g_Config.m_ClReivShotgunCustom : g_Config.m_ClReivLaserCustom;
		auto &Color = Shotgun ? g_Config.m_ClReivShotgunColor : g_Config.m_ClReivLaserColor;
		Slider(Left, Width, Localize("Laser width (%)"), 25, 200);
		Slider(Left, Opacity, Localize("Laser opacity (%)"), 0, 100);
		Check(Left, Custom, Localize("Custom laser color"));
		if(Custom || SearchingFor(Localize("Laser color")))
			ColorRow(Left, &s_aLaserColor[s_LaserType], Localize("Laser color"),
				&Color, color_cast<ColorRGBA>(ColorHSLA(Shotgun ? DefaultConfig::ClReivShotgunColor : DefaultConfig::ClReivLaserColor)));
		Slider(Right, g_Config.m_ClReivJumpOpacity, Localize("Double jump opacity (%)"), 0, 100);
		Check(Right, g_Config.m_ClReivJumpCustom, Localize("Custom double jump color"));
		if(g_Config.m_ClReivJumpCustom)
			ColorRow(Right, &s_JumpColor, Localize("Double jump color"), &g_Config.m_ClReivJumpColor, ReivStyle::VIOLET);
		Check(Right, g_Config.m_ClReivDeathParticles, Localize("Death particles"));
		if(g_Config.m_ClReivDeathParticles)
		{
			Slider(Right, g_Config.m_ClReivDeathSize, Localize("Death particle size (%)"), 25, 300);
			Slider(Right, g_Config.m_ClReivDeathOpacity, Localize("Death particle opacity (%)"), 0, 100);
			Slider(Right, g_Config.m_ClReivDeathCount, Localize("Death particle count"), 1, 128);
		}
		Title(Left, Localize("Idle animations"));
		Check(Left, g_Config.m_ClReivIdle, Localize("Enable Idle animations"));
		Title(Right, Localize("Weather effects"));
		Check(Right, g_Config.m_ClReivWeather, Localize("Enable Weather effects"));
		const bool SearchWeather = SearchingFor(Localize("Weather style")) || SearchingFor(Localize("Weather particle count")) ||
					   SearchingFor(Localize("Weather speed")) || SearchingFor(Localize("Weather opacity")) ||
					   SearchingFor(Localize("Weather direction")) || SearchingFor(Localize("Weather ground lifetime (ms)")) ||
					   SearchingFor(Localize("Weather intensity"));
		if(g_Config.m_ClReivWeather || SearchWeather)
		{
			static CButtonContainer s_WeatherStyle;
			const char *apWeatherStyle[] = {Localize("Rain"), Localize("Snow"), Localize("Fog"), Localize("Wind"), Localize("Leaves"), Localize("Thunderstorm"), Localize("Sand"), Localize("Meteor shower")};
			if(g_Config.m_ClReivWeatherStyle == 2)
				g_Config.m_ClReivWeatherStyle = 0;
			Cycle(Right, s_WeatherStyle, g_Config.m_ClReivWeatherStyle, Localize("Weather style"), apWeatherStyle, std::size(apWeatherStyle));
			if(g_Config.m_ClReivWeatherStyle == 2)
				g_Config.m_ClReivWeatherStyle = 3;
			Slider(Right, g_Config.m_ClReivWeatherCount, Localize("Weather particle count"), 8, 1000);
			Slider(Right, g_Config.m_ClReivWeatherSpeed, Localize("Weather speed"), 10, 500);
			Slider(Right, g_Config.m_ClReivWeatherAlpha, Localize("Weather opacity"), 5, 100);
			Slider(Right, g_Config.m_ClReivWeatherWind, Localize("Weather direction"), -100, 100);
			if((g_Config.m_ClReivWeatherStyle != 0 && g_Config.m_ClReivWeatherStyle != 5) || SearchingFor(Localize("Weather ground lifetime (ms)")))
				Slider(Right, g_Config.m_ClReivWeatherGroundTime, Localize("Weather ground lifetime (ms)"), 1, 10000);
			Slider(Right, g_Config.m_ClReivWeatherIntensity, Localize("Weather intensity"), 10, 100);
		}
		static CButtonContainer s_LeafColor;
		if((g_Config.m_ClReivWeather && g_Config.m_ClReivWeatherStyle == 4) || SearchingFor(Localize("Leaf color")))
			ColorRow(Right, &s_LeafColor, Localize("Leaf color"), &g_Config.m_ClReivWeatherLeafColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClReivWeatherLeafColor)));
		Title(Left, Localize("Winter"));
		Check(Left, g_Config.m_ClReivHatLocal, Localize("Christmas hat for my Tee"));
		Check(Left, g_Config.m_ClReivHatOthers, Localize("Christmas hats for other Tees"));
		if(g_Config.m_ClReivHatLocal || g_Config.m_ClReivHatOthers)
		{
			static CButtonContainer s_HatDirection;
			const char *apHatDirections[] = {Localize("Follow Tee direction"), Localize("Right"), Localize("Left")};
			Cycle(Left, s_HatDirection, g_Config.m_ClReivHatDirection, Localize("Christmas hat direction"), apHatDirections, std::size(apHatDirections));
		}
		Title(Left, Localize("Custom hook"));
		static CButtonContainer s_HookStyle, s_HookColor;
		const char *apHookStyles[] = {Localize("Off"), Localize("Wind stream"), Localize("Energy"), Localize("Aurora"), Localize("Plasma"), Localize("Lightning"), Localize("Starlight")};
		Cycle(Left, s_HookStyle, g_Config.m_ClReivHookStyle, Localize("Hook style"), apHookStyles, std::size(apHookStyles));
		if(g_Config.m_ClReivHookStyle)
		{
			Slider(Left, g_Config.m_ClReivHookWidth, Localize("Hook width"), 4, 30);
			Slider(Left, g_Config.m_ClReivHookSpeed, Localize("Hook animation speed"), 10, 300);
			ColorRow(Left, &s_HookColor, Localize("Hook color"), &g_Config.m_ClReivHookColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClReivHookColor)));
		}
		Title(Left, Localize("Fluid effects"));
		Check(Left, g_Config.m_ClReivFluid, Localize("Enable Fluid effects"));
		if(g_Config.m_ClReivFluid)
		{
			static CButtonContainer s_FluidStyle;
			const char *apFluidStyle[] = {Localize("Wave"), Localize("Heat"), Localize("Refraction"), Localize("Energy")};
			Cycle(Left, s_FluidStyle, g_Config.m_ClReivFluidStyle, Localize("Fluid style"), apFluidStyle, std::size(apFluidStyle));
			Slider(Left, g_Config.m_ClReivFluidRadius, Localize("Fluid radius"), 24, 140);
			Slider(Left, g_Config.m_ClReivFluidStrength, Localize("Fluid strength"), 5, 80);
			Slider(Left, g_Config.m_ClReivFluidSpeed, Localize("Fluid speed"), 25, 200);
			Slider(Left, g_Config.m_ClReivFluidTime, Localize("Fluid duration in milliseconds"), 100, 1000);
		}
		Title(Right, Localize("Tee trails"));
		Check(Right, g_Config.m_ClReivTrails, Localize("Enable Tee trails"));
		if(g_Config.m_ClReivTrails)
		{
			static CButtonContainer s_TrailsStyle;
			const char *apTrailsStyle[] = {Localize("Neon"), Localize("Smoke"), Localize("Stars"), Localize("Pixel")};
			static constexpr int aStyleIds[] = {0, 1, 3, 4};
			const int SavedStyle = g_Config.m_ClReivTrailsStyle;
			int TrailStyle = SavedStyle == 3 ? 2 : SavedStyle == 4 ? 3 :
						       SavedStyle == 1         ? 1 :
										 0;
			Cycle(Right, s_TrailsStyle, TrailStyle, Localize("Trail style"), apTrailsStyle, std::size(apTrailsStyle));
			g_Config.m_ClReivTrailsStyle = aStyleIds[TrailStyle];
			Slider(Right, g_Config.m_ClReivTrailsLength, Localize("Trail length"), 3, 192);
			Slider(Right, g_Config.m_ClReivTrailsWidth, Localize("Trail width"), 1, 14);
			Slider(Right, g_Config.m_ClReivTrailsAlpha, Localize("Trail opacity"), 5, 100);
			Slider(Right, g_Config.m_ClReivTrailsGlow, Localize("Trail glow"), 0, 100);
			Slider(Right, g_Config.m_ClReivTrailsTime, Localize("Trail fade in milliseconds"), 80, 5000);
			static CButtonContainer s_TrailColor;
			ColorRow(Right, &s_TrailColor, Localize("Trail color"), &g_Config.m_ClReivTrailColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClReivTrailColor)));
			static CButtonContainer s_TrailEndColor;
			ColorRow(Right, &s_TrailEndColor, Localize("Trail end color"), &g_Config.m_ClReivTrailEndColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClReivTrailEndColor)));
		}
		Title(Left, Localize("Elastic Tee"));
		Check(Left, g_Config.m_ClReivElastic, Localize("Enable Elastic Tee"));
		if(g_Config.m_ClReivElastic)
		{
			Slider(Left, g_Config.m_ClReivElasticStrength, Localize("Elastic Tee strength"), 5, 80);
		}
		if(ResetPage())
		{
			g_Config.m_ClReivJumpEffects = DefaultConfig::ClReivJumpEffects;
			g_Config.m_ClReivSpawnEffects = DefaultConfig::ClReivSpawnEffects;
			g_Config.m_ClReivIdle = DefaultConfig::ClReivIdle;
			g_Config.m_ClReivWeather = DefaultConfig::ClReivWeather;
			g_Config.m_ClReivWeatherStyle = DefaultConfig::ClReivWeatherStyle;
			g_Config.m_ClReivWeatherCount = DefaultConfig::ClReivWeatherCount;
			g_Config.m_ClReivWeatherSpeed = DefaultConfig::ClReivWeatherSpeed;
			g_Config.m_ClReivWeatherAlpha = DefaultConfig::ClReivWeatherAlpha;
			g_Config.m_ClReivWeatherWind = DefaultConfig::ClReivWeatherWind;
			g_Config.m_ClReivWeatherLeafColor = DefaultConfig::ClReivWeatherLeafColor;
			g_Config.m_ClReivHatLocal = DefaultConfig::ClReivHatLocal;
			g_Config.m_ClReivHatDirection = DefaultConfig::ClReivHatDirection;
			g_Config.m_ClReivHatOthers = DefaultConfig::ClReivHatOthers;
			g_Config.m_ClReivHookStyle = DefaultConfig::ClReivHookStyle;
			g_Config.m_ClReivHookWidth = DefaultConfig::ClReivHookWidth;
			g_Config.m_ClReivHookSpeed = DefaultConfig::ClReivHookSpeed;
			g_Config.m_ClReivHookColor = DefaultConfig::ClReivHookColor;
			g_Config.m_ClReivWeatherIntensity = DefaultConfig::ClReivWeatherIntensity;
			g_Config.m_ClReivWeatherGroundTime = DefaultConfig::ClReivWeatherGroundTime;
			g_Config.m_ClReivFluid = DefaultConfig::ClReivFluid;
			g_Config.m_ClReivFluidStyle = DefaultConfig::ClReivFluidStyle;
			g_Config.m_ClReivFluidRadius = DefaultConfig::ClReivFluidRadius;
			g_Config.m_ClReivFluidStrength = DefaultConfig::ClReivFluidStrength;
			g_Config.m_ClReivFluidSpeed = DefaultConfig::ClReivFluidSpeed;
			g_Config.m_ClReivFluidTime = DefaultConfig::ClReivFluidTime;
			g_Config.m_ClReivTrails = DefaultConfig::ClReivTrails;
			g_Config.m_ClReivTrailsStyle = DefaultConfig::ClReivTrailsStyle;
			g_Config.m_ClReivTrailsLength = DefaultConfig::ClReivTrailsLength;
			g_Config.m_ClReivTrailsWidth = DefaultConfig::ClReivTrailsWidth;
			g_Config.m_ClReivTrailsAlpha = DefaultConfig::ClReivTrailsAlpha;
			g_Config.m_ClReivTrailsGlow = DefaultConfig::ClReivTrailsGlow;
			g_Config.m_ClReivTrailsTime = DefaultConfig::ClReivTrailsTime;
			g_Config.m_ClReivElastic = DefaultConfig::ClReivElastic;
			g_Config.m_ClReivElasticStrength = DefaultConfig::ClReivElasticStrength;
			g_Config.m_ClReivTrailColor = DefaultConfig::ClReivTrailColor;
			g_Config.m_ClReivTrailEndColor = DefaultConfig::ClReivTrailEndColor;
			g_Config.m_ClReivMotionBlur = DefaultConfig::ClReivMotionBlur;
			g_Config.m_ClReivMotionBlurStrength = DefaultConfig::ClReivMotionBlurStrength;
			g_Config.m_ClReivLaserEffects = DefaultConfig::ClReivLaserEffects;
			g_Config.m_ClReivLaserPulse = DefaultConfig::ClReivLaserPulse;
			g_Config.m_ClReivLaserPulseLength = DefaultConfig::ClReivLaserPulseLength;
			g_Config.m_ClReivLaserWidth = DefaultConfig::ClReivLaserWidth;
			g_Config.m_ClReivLaserOpacity = DefaultConfig::ClReivLaserOpacity;
			g_Config.m_ClReivLaserCustom = DefaultConfig::ClReivLaserCustom;
			g_Config.m_ClReivLaserColor = DefaultConfig::ClReivLaserColor;
			g_Config.m_ClReivShotgunWidth = DefaultConfig::ClReivShotgunWidth;
			g_Config.m_ClReivShotgunOpacity = DefaultConfig::ClReivShotgunOpacity;
			g_Config.m_ClReivShotgunCustom = DefaultConfig::ClReivShotgunCustom;
			g_Config.m_ClReivShotgunColor = DefaultConfig::ClReivShotgunColor;
			g_Config.m_ClReivJumpOpacity = DefaultConfig::ClReivJumpOpacity;
			g_Config.m_ClReivJumpCustom = DefaultConfig::ClReivJumpCustom;
			g_Config.m_ClReivJumpColor = DefaultConfig::ClReivJumpColor;
			g_Config.m_ClReivDeathParticles = DefaultConfig::ClReivDeathParticles;
			g_Config.m_ClReivDeathSize = DefaultConfig::ClReivDeathSize;
			g_Config.m_ClReivDeathOpacity = DefaultConfig::ClReivDeathOpacity;
			g_Config.m_ClReivDeathCount = DefaultConfig::ClReivDeathCount;
		}
		s_ScrollRegion.End();
		break;
	}
	case SETTINGS_GAME:
	{
		Title(Left, Localize("Freeze timer"));
		Check(Left, g_Config.m_ClVanillaTimerBars, Localize("Vanilla timer bars"));
		static CButtonContainer s_FreezeMode, s_FreezeStart, s_FreezeEnd;
		const char *apFreezeModes[] = {Localize("Off"), Localize("Ring"), Localize("Bar"), Localize("Number"), Localize("Ring and number")};
		const int PreviousFreezeMode = g_Config.m_ClFreezeTimer;
		Cycle(Left, s_FreezeMode, g_Config.m_ClFreezeTimer, Localize("Timer style"), apFreezeModes, std::size(apFreezeModes));
		if(PreviousFreezeMode != g_Config.m_ClFreezeTimer)
		{
			g_Config.m_ClVanillaTimerBars = 0;
			if(g_Config.m_ClFreezeTimer)
				g_Config.m_ClShowFreezeBars = 1;
		}
		if(g_Config.m_ClFreezeTimer)
		{
			Check(Left, g_Config.m_ClFreezeTimerSelf, Localize("Show for own Tee"));
			Check(Left, g_Config.m_ClFreezeTimerOthers, Localize("Show for other Tees"));
			Check(Left, g_Config.m_ClFreezeTimerTeam, Localize("Only teammates"));
			Check(Left, g_Config.m_ClFreezeTimerTenths, Localize("Show tenths of a second"));
			Check(Left, g_Config.m_ClFreezeTimerGradient, Localize("Interpolate colors"));
			Check(Left, g_Config.m_ClFreezeTimerWarning, Localize("Warn before unfreezing"));
			Slider(Left, g_Config.m_ClFreezeTimerSize, Localize("Size"), 50, 200);
			Slider(Left, g_Config.m_ClFreezeTimerLength, Localize("Bar length"), 24, 120);
			Slider(Left, g_Config.m_ClFreezeTimerFont, Localize("Timer font size"), 5, 24);
			Slider(Left, g_Config.m_ClFreezeTimerThickness, Localize("Thickness"), 1, 8);
			Slider(Left, g_Config.m_ClFreezeTimerOffset, Localize("Vertical offset"), -50, 50);
			Slider(Left, g_Config.m_ClFreezeTimerOpacity, Localize("Opacity"), 0, 100);
			ColorRow(Left, &s_FreezeStart, Localize("Start color"),
				&g_Config.m_ClFreezeTimerStart, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClFreezeTimerStart)));
			ColorRow(Left, &s_FreezeEnd, Localize("End color"),
				&g_Config.m_ClFreezeTimerEnd, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClFreezeTimerEnd)));
		}

		Title(Right, Localize("Hook timer"));
		Next(Right, Row, 24.0f);
		static CButtonContainer s_HookMode, s_HookColor, s_HookWarning;
		const char *apHookModes[] = {Localize("Off"), Localize("Ring"), Localize("Number"), Localize("Bar")};
		if(DoButton_Menu(&s_HookMode, apHookModes[g_Config.m_ClHookTimer], 0, &Row))
			g_Config.m_ClHookTimer = (g_Config.m_ClHookTimer + 1) % std::size(apHookModes);
		if(g_Config.m_ClHookTimer)
		{
			Check(Right, g_Config.m_ClHookTimerAtTarget, Localize("Show at hook target"));
			Check(Right, g_Config.m_ClHookTimerWarning, Localize("Warn before hook release"));
			Slider(Right, g_Config.m_ClHookTimerLength, Localize("Bar length"), 24, 120);
			Slider(Right, g_Config.m_ClHookTimerThickness, Localize("Thickness"), 1, 10);
			Slider(Right, g_Config.m_ClHookTimerFont, Localize("Timer font size"), 5, 24);
			Slider(Right, g_Config.m_ClHookTimerSize, Localize("Size"), 50, 200);
			ColorRow(Right, &s_HookColor, Localize("Hook timer color"),
				&g_Config.m_ClHookTimerColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClHookTimerColor)));
			ColorRow(Right, &s_HookWarning, Localize("Warning color"),
				&g_Config.m_ClHookTimerWarningColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClHookTimerWarningColor)));
		}

		Title(Left, Localize("Weapon wheel"));
		Next(Left, Row, 24.0f);
		static CButtonContainer s_WeaponKey, s_ClearWeaponKey, s_WeaponWheelColor;
		const CBindSlot WeaponSlot(g_Config.m_ClWeaponWheelKey, g_Config.m_ClWeaponWheelMods);
		const auto WeaponKey = GameClient()->m_KeyBinder.DoKeyReader(&s_WeaponKey, &s_ClearWeaponKey, &Row, WeaponSlot, false);
		if(!WeaponKey.m_Aborted && WeaponKey.m_Bind != WeaponSlot)
		{
			g_Config.m_ClWeaponWheelKey = WeaponKey.m_Bind == EMPTY_BIND_SLOT ? 0 : WeaponKey.m_Bind.m_Key;
			g_Config.m_ClWeaponWheelMods = WeaponKey.m_Bind == EMPTY_BIND_SLOT ? 0 : WeaponKey.m_Bind.m_ModifierMask;
		}
		if(g_Config.m_ClWeaponWheelKey >= KEY_FIRST && g_Config.m_ClWeaponWheelKey < KEY_LAST &&
			GameClient()->m_Binds.Get(g_Config.m_ClWeaponWheelKey, g_Config.m_ClWeaponWheelMods)[0])
		{
			Next(Left, Row, 20.0f);
			Ui()->DoLabel(&Row, Localize("This key already has a bind"), 10.0f, TEXTALIGN_ML);
		}
		Slider(Left, g_Config.m_ClWeaponWheelSize, Localize("Size"), 40, 120);
		Slider(Left, g_Config.m_ClWeaponWheelX, Localize("Horizontal position"), 0, 100);
		Slider(Left, g_Config.m_ClWeaponWheelY, Localize("Vertical position"), 0, 100);
		Slider(Left, g_Config.m_ClWeaponWheelSensitivity, Localize("Sensitivity"), 25, 250);
		ColorRow(Left, &s_WeaponWheelColor, Localize("Selected sector color"),
			&g_Config.m_ClWeaponWheelColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::ClWeaponWheelColor)));
		static CLineInput s_WeaponOrderInput;
		s_WeaponOrderInput.SetBuffer(g_Config.m_ClWeaponWheelOrder, sizeof(g_Config.m_ClWeaponWheelOrder));
		Next(Left, Row, 20.0f);
		Ui()->DoLabel(&Row, Localize("Weapon order (0–5, each once)"), 11.0f, TEXTALIGN_ML);
		Next(Left, Row, 24.0f);
		Ui()->DoEditBox(&s_WeaponOrderInput, &Row, 12.0f);

		static CButtonContainer s_Reset, s_Freeze;
		const char *apReset[] = {Localize("Off"), Localize("Double press"), Localize("Hold 2 seconds")};
		const char *apFreeze[] = {Localize("Off"), Localize("Frozen"), Localize("Inside freeze tiles")};
		Title(Left, Localize("Game"));
		Check(Left, g_Config.m_ClReivHammerAim, Localize("Aim hammer toward cursor"));
		Slider(Left, g_Config.m_ClReivHammerSize, Localize("Hammer size (%)"), 5, 400);
		Slider(Left, g_Config.m_ClReivHammerOffset, Localize("Hammer forward offset"), 0, 24);
		Check(Left, g_Config.m_ClEmoteWheelRepeat, Localize("Hold E to repeat reactions"));
		if(g_Config.m_ClEmoteWheelRepeat)
			Slider(Left, g_Config.m_ClEmoteWheelRate, Localize("Reactions per second"), 1, 60);
		Title(Left, Localize("Reset"));
		Cycle(Left, s_Reset, g_Config.m_ClResetGuard, Localize("Reset protection"), apReset, std::size(apReset));
		Cycle(Left, s_Freeze, g_Config.m_ClFreezeReset, Localize("Reset in freeze"), apFreeze, std::size(apFreeze));
		if(g_Config.m_ClFreezeReset)
		{
			Check(Left, g_Config.m_ClFreezeResetDelay, Localize("Wait before resetting"));
			if(g_Config.m_ClFreezeResetDelay)
				Slider(Left, g_Config.m_ClFreezeResetSeconds, Localize("Delay in seconds"), 1, 60);
		}
		Title(Right, Localize("Player radar"));
		Check(Right, g_Config.m_ClTeeRadar, Localize("Show radar"));
		if(g_Config.m_ClTeeRadar)
		{
			Check(Right, g_Config.m_ClTeeRadarIcons, Localize("Show tee icons"));
			Check(Right, g_Config.m_ClTeeRadarDistance, Localize("Show distance in tiles"));
			Slider(Right, g_Config.m_ClTeeRadarOffset, Localize("Distance from tee"), 40, 500);
			Slider(Right, g_Config.m_ClTeeRadarOpacity, Localize("Opacity"), 5, 100);
			Slider(Right, g_Config.m_ClTeeRadarSize, Localize("Icon size"), 8, 48);
		}
		Title(Left, Localize("Automatic vote"));
		Check(Left, g_Config.m_ClAutoVote, Localize("Enable automatic vote"));
		if(g_Config.m_ClAutoVote)
		{
			Check(Left, g_Config.m_ClAutoVoteMap, Localize("Vote against map changes during a race"));
			if(g_Config.m_ClAutoVoteMap)
				Slider(Left, g_Config.m_ClAutoVoteMinutes, Localize("Minutes since race start"), 0, 60);
			Check(Left, g_Config.m_ClAutoVoteFriends, Localize("Vote against removing friends"));
			if(g_Config.m_ClAutoVoteFriends)
			{
				static CButtonContainer s_Mode;
				const char *apModes[] = {Localize("All friends"), Localize("Except selected"), Localize("Only selected")};
				Cycle(Left, s_Mode, g_Config.m_ClAutoVoteFriendMode, Localize("Friends filter"), apModes, std::size(apModes));
				if(g_Config.m_ClAutoVoteFriendMode)
				{
					static CButtonContainer s_aFriendButtons[IFriends::MAX_FRIENDS];
					for(int Index = 0; Index < GameClient()->Friends()->NumFriends(); ++Index)
					{
						const auto *pFriend = GameClient()->Friends()->GetFriend(Index);
						if(!pFriend->m_aName[0])
							continue;
						Next(Left, Row, 21.0f);
						if(s_ScrollRegion.AddRect(Row) && DoButton_CheckBox(&s_aFriendButtons[Index], pFriend->m_aName,
											  GameClient()->m_Voting.IsAutoVoteFriendSelected(pFriend->m_NameHash, pFriend->m_ClanHash), &Row))
							GameClient()->m_Voting.ToggleAutoVoteFriend(pFriend->m_NameHash, pFriend->m_ClanHash);
					}
				}
			}
		}
		static CButtonContainer s_FocusKey, s_ClearFocusKey;
		Title(Right, Localize("Focus Mode"));
		RenderReivKeyBind(Right, s_FocusKey, s_ClearFocusKey, Localize("Toggle Focus Mode"), g_Config.m_ClReivFocusKey, g_Config.m_ClReivFocusMods);
		Check(Right, g_Config.m_ClReivFocus, Localize("Enable Focus Mode"));
		{
			Check(Right, g_Config.m_ClReivFocusChat, Localize("Hide chat in Focus Mode"));
			Check(Right, g_Config.m_ClReivFocusNotice, Localize("Hide cosmetic notices in Focus Mode"));
			Check(Right, g_Config.m_ClReivFocusPet, Localize("Hide pet in Focus Mode"));
			Check(Right, g_Config.m_ClReivFocusTrails, Localize("Hide trails in Focus Mode"));
			Check(Right, g_Config.m_ClReivFocusWeather, Localize("Hide weather in Focus Mode"));
			Check(Right, g_Config.m_ClReivFocusEffects, Localize("Hide decorative effects in Focus Mode"));
		}
		if(ResetPage())
		{
			g_Config.m_ClReivFocusKey = DefaultConfig::ClReivFocusKey;
			g_Config.m_ClReivFocusMods = DefaultConfig::ClReivFocusMods;
			g_Config.m_ClReivFocus = DefaultConfig::ClReivFocus;
			g_Config.m_ClReivFocusChat = DefaultConfig::ClReivFocusChat;
			g_Config.m_ClReivFocusNotice = DefaultConfig::ClReivFocusNotice;
			g_Config.m_ClReivFocusPet = DefaultConfig::ClReivFocusPet;
			g_Config.m_ClReivFocusTrails = DefaultConfig::ClReivFocusTrails;
			g_Config.m_ClReivFocusWeather = DefaultConfig::ClReivFocusWeather;
			g_Config.m_ClReivFocusEffects = DefaultConfig::ClReivFocusEffects;
			g_Config.m_ClReivHammerAim = DefaultConfig::ClReivHammerAim;
			g_Config.m_ClReivHammerSize = DefaultConfig::ClReivHammerSize;
			g_Config.m_ClReivHammerOffset = DefaultConfig::ClReivHammerOffset;
			g_Config.m_ClEmoteWheelRepeat = DefaultConfig::ClEmoteWheelRepeat;
			g_Config.m_ClEmoteWheelRate = DefaultConfig::ClEmoteWheelRate;
			g_Config.m_ClResetGuard = DefaultConfig::ClResetGuard;
			g_Config.m_ClFreezeReset = DefaultConfig::ClFreezeReset;
			g_Config.m_ClFreezeResetDelay = DefaultConfig::ClFreezeResetDelay;
			g_Config.m_ClFreezeResetSeconds = DefaultConfig::ClFreezeResetSeconds;
			g_Config.m_ClTeeRadar = DefaultConfig::ClTeeRadar;
			g_Config.m_ClTeeRadarIcons = DefaultConfig::ClTeeRadarIcons;
			g_Config.m_ClTeeRadarDistance = DefaultConfig::ClTeeRadarDistance;
			g_Config.m_ClTeeRadarOffset = DefaultConfig::ClTeeRadarOffset;
			g_Config.m_ClTeeRadarOpacity = DefaultConfig::ClTeeRadarOpacity;
			g_Config.m_ClTeeRadarSize = DefaultConfig::ClTeeRadarSize;
			g_Config.m_ClAutoVote = DefaultConfig::ClAutoVote;
			g_Config.m_ClAutoVoteMap = DefaultConfig::ClAutoVoteMap;
			g_Config.m_ClAutoVoteMinutes = DefaultConfig::ClAutoVoteMinutes;
			g_Config.m_ClAutoVoteFriends = DefaultConfig::ClAutoVoteFriends;
			g_Config.m_ClAutoVoteFriendMode = DefaultConfig::ClAutoVoteFriendMode;
		}
		s_ScrollRegion.End();
		break;
	}
	case SETTINGS_CAMERA:
	{
		Title(Left, Localize("Camera movement"));
		Check(Left, g_Config.m_ClSmoothSpectatorReturn, Localize("Smooth camera return from spectator mode"));
		Slider(Left, g_Config.m_ClDyncamSmoothness, Localize("Dynamic camera smoothness"), 0, 100);
		Next(Left, Row, 23.0f);
		CUIRect CameraLabel, CameraKey;
		Row.VSplitMid(&CameraLabel, &CameraKey);
		Ui()->DoLabel(&CameraLabel, Localize("Toggle dyncam"), 11.0f, TEXTALIGN_ML);
		static CButtonContainer s_CameraKey, s_ClearCameraKey;
		static constexpr const char *pCameraCommand = "toggle cl_dyncam 0 1";
		CBindSlot Slot = EMPTY_BIND_SLOT;
		for(int Mask = 0; Mask < KeyModifier::COMBINATION_COUNT && Slot == EMPTY_BIND_SLOT; ++Mask)
			for(int Key = KEY_FIRST; Key < KEY_LAST; ++Key)
				if(str_comp(Binds.Get(Key, Mask), pCameraCommand) == 0)
				{
					Slot = CBindSlot(Key, Mask);
					break;
				}
		const auto Result = GameClient()->m_KeyBinder.DoKeyReader(&s_CameraKey, &s_ClearCameraKey, &CameraKey, Slot, false);
		if(!Result.m_Aborted && Result.m_Bind != Slot)
		{
			if(Slot != EMPTY_BIND_SLOT)
				Binds.Bind(Slot.m_Key, "", false, Slot.m_ModifierMask);
			if(Result.m_Bind != EMPTY_BIND_SLOT)
				Binds.Bind(Result.m_Bind.m_Key, pCameraCommand, false, Result.m_Bind.m_ModifierMask);
		}
		Title(Right, Localize("Cursor"));
		Slider(Right, g_Config.m_ClMouseMaxDistance, Localize("Cursor range"), 50, 800);
		Slider(Right, g_Config.m_ClDyncamMaxDistance, Localize("Dynamic camera cursor range"), 50, 1000);
		if(ResetPage())
		{
			g_Config.m_ClSmoothSpectatorReturn = DefaultConfig::ClSmoothSpectatorReturn;
			g_Config.m_ClDyncamSmoothness = DefaultConfig::ClDyncamSmoothness;
			g_Config.m_ClMouseMaxDistance = DefaultConfig::ClMouseMaxDistance;
			g_Config.m_ClDyncamMaxDistance = DefaultConfig::ClDyncamMaxDistance;
			for(int Mask = 0; Mask < KeyModifier::COMBINATION_COUNT; ++Mask)
				for(int Id = KEY_FIRST; Id < KEY_LAST; ++Id)
				{
					const char *pBind = Binds.Get(Id, Mask);
					if(str_comp(pBind, pCameraCommand) == 0)
						Binds.Bind(Id, "", false, Mask);
				}
		}
		s_ScrollRegion.End();
		break;
	}
	default:
		s_ScrollRegion.End();
		break;
	}
}

void CMenus::OpenScoreboardDDNetProfile(int ClientId)
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS || !GameClient()->m_aClients[ClientId].m_Active)
		return;
	const auto &Player = GameClient()->m_aClients[ClientId];
	m_DDStatsClientId = ClientId;
	m_DDStatsSkin = Player.m_aSkinName;
	m_DDStatsCustomColors = Player.m_UseCustomColor != 0;
	m_DDStatsBody = Player.m_ColorBody;
	m_DDStatsFeet = Player.m_ColorFeet;
	m_FriendProfileId = DDSTATS_PROFILE;
	m_FriendProfileFallbackName = Player.m_aName;
	m_FriendProfileShowReiv = false;
	m_ProfileReturnToMessenger = false;
	GameClient()->m_LocalProfile.Sync().ViewFriendProfile("");
	m_GamePage = PAGE_PROFILE;
	SetActive(true);
}

void CMenus::RenderProfileSourceSwitch(CUIRect View, bool *pShowReiv)
{
	if(m_FriendProfileId == DDSTATS_PROFILE)
	{
		ReivStyle::DrawProfileButton(View, true, 0.0f);
		Ui()->DoLabel(&View, "DDStats", 11.0f, TEXTALIGN_MC);
		return;
	}
	bool &ShowReiv = pShowReiv ? *pShowReiv : m_ProfileShowReiv;
	static CButtonContainer s_aSources[2];
	constexpr const char *apSources[] = {"DDNet", "Reiv"};
	CUIRect aSegments[2];
	View.VSplitMid(&aSegments[0], &aSegments[1]);
	for(int Index = 0; Index < 2; ++Index)
	{
		if(Ui()->DoButtonLogic(&s_aSources[Index], 0, &aSegments[Index], BUTTONFLAG_LEFT))
			ShowReiv = Index == 1;
	}

	ReivStyle::DrawShadow(View, ReivStyle::RADIUS);
	View.Draw(ReivStyle::SURFACE.WithAlpha(0.86f), IGraphics::CORNER_ALL, ReivStyle::RADIUS);
	static UiAnimation::CFloat s_SourcePosition;
	const float Position = s_SourcePosition.Update(time_get_nanoseconds(), ShowReiv ? 1.0f : 0.0f, UiAnimation::TAB);
	CUIRect Active = aSegments[0];
	Active.x = mix(aSegments[0].x, aSegments[1].x, Position);
	Active.Draw(ReivStyle::SELECTION, IGraphics::CORNER_ALL, ReivStyle::RADIUS);
	for(int Index = 0; Index < 2; ++Index)
	{
		const int Corners = Index == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R;
		const float Hover = Ui()->ButtonHover(&s_aSources[Index]);
		const float Press = 1.0f - Ui()->ButtonPressScale(&s_aSources[Index]);
		aSegments[Index].Draw(ReivStyle::TEXT.WithAlpha(0.09f * Hover + Press), Corners, ReivStyle::RADIUS);
		SLabelProperties Label;
		Label.SetColor(Index == static_cast<int>(ShowReiv) ? ReivStyle::TEXT : ReivStyle::MUTED);
		Ui()->DoLabel(&aSegments[Index], apSources[Index], 11.0f, TEXTALIGN_MC, Label);
	}
}

// Компоновка собственного и чужого профиля, выбор источника статистики.
void CMenus::RenderLocalProfile(CUIRect View, const char *pFriendId)
{
	static CLineInputBuffered<256> s_Password;
	static CButtonContainer s_Export, s_Import, s_Copy, s_aTabs[4];
	static int s_OwnPage = 0, s_FriendPage = 0;
	static const char *s_pStatus = "";
	static bool s_ConfirmImport = false;

	auto &Sync = GameClient()->m_LocalProfile.Sync();
	CReivSync::SSocialPlayer PendingFriend;
	const CReivSync::SSocialPlayer *pFriend = nullptr;
	const bool DDStatsOnly = pFriendId && str_comp(pFriendId, DDSTATS_PROFILE) == 0;
	if(DDStatsOnly)
	{
		PendingFriend.m_Name = m_FriendProfileFallbackName;
		PendingFriend.m_Skin = m_DDStatsSkin;
		PendingFriend.m_CustomSkinColors = m_DDStatsCustomColors;
		PendingFriend.m_SkinBody = m_DDStatsBody;
		PendingFriend.m_SkinFeet = m_DDStatsFeet;
		pFriend = &PendingFriend;
	}
	else if(pFriendId)
	{
		for(const auto *pPlayers : {&Sync.SocialPlayers(), &Sync.DirectoryPlayers()})
		{
			const auto Match = std::find_if(pPlayers->begin(), pPlayers->end(), [pFriendId](const auto &Player) { return Player.m_Id == pFriendId; });
			if(Match != pPlayers->end())
			{
				pFriend = &*Match;
				break;
			}
		}
		if(!pFriend)
		{
			PendingFriend.m_Id = pFriendId;
			PendingFriend.m_Name = !m_FriendProfileFallbackName.empty() ? m_FriendProfileFallbackName : pFriendId;
			pFriend = &PendingFriend;
		}
	}
	int &s_Page = pFriend ? s_FriendPage : s_OwnPage;
	if(!pFriend && m_OpenPetTab)
	{
		m_ProfileShowReiv = true;
		s_Page = 3;
		m_OpenPetTab = false;
	}
	namespace Bay = ReivStyle::Bay;
	static int s_Report = 0;
	const bool Modern = g_Config.m_ClReivMenus && !pFriend;
	if(!Modern && s_Page >= 4)
		s_Page = 0;
	bool ShowReiv = !DDStatsOnly && (pFriend ? m_FriendProfileShowReiv : m_ProfileShowReiv);
	const bool FriendStatsReady = pFriend && !DDStatsOnly && Sync.HaveFriendStats(pFriend->m_Id.c_str());
	const auto FinishedReiv = [&](const auto &Map) {
		return pFriend ? FriendStatsReady && Sync.FriendFinished(Map.m_Name.Name()) :
				 GameClient()->m_LocalProfile.HasCreditedMap(Map.m_Hash) || Sync.HasImportedMap(Map.m_Name.Name());
	};

	const char *pId = GameClient()->m_LocalProfile.Id();
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_SETTINGS_PLAYER);
	const float ProfileOpacity = Ui()->m_DrawOpacity;
	const auto ProfileSurface = [&](const CUIRect &Rect, float Alpha = 0.78f, float Radius = ReivStyle::PANEL_RADIUS) {
		ReivStyle::DrawProfilePanel(Rect, Alpha, Radius, ProfileOpacity);
	};
	const float LayoutScale = std::min(View.w / 1536.0f, View.h / 764.0f);
	const float Gap = Modern ? ReivStyle::Bay::Medium : 14.0f * LayoutScale;
	if(!Modern)
	{
		ProfileSurface(View, 0.88f);
		View.Margin(Gap, &View);
	}
	CUIRect Identity, Details, Row, Preview;
	if(!g_Config.m_ClReivMenus)
	{
		View.HSplitTop(32.0f, &Row, &View);
		CUIRect Source;
		Row.VSplitRight(148.0f, &Row, &Source);
		Source.VSplitRight(24.0f, &Source, nullptr);
		Source.HMargin(4.0f, &Source);
		RenderProfileSourceSwitch(Source);
		CUIRect Accent;
		Row.VSplitLeft(3.0f, &Accent, &Row);
		Accent.HMargin(8.5f, &Accent);
		ReivStyle::DrawVerticalGradient(Graphics(), Accent, 0.95f, 1.0f);
		Row.VSplitLeft(10.0f, nullptr, &Row);
		Ui()->DoLabel(&Row, Localize("Profile"), 17.0f, TEXTALIGN_ML);
	}
	constexpr float CardPadding = 8.0f;
	CUIRect Header, Body;
	const float SidebarWidth = Modern ? ReivStyle::Bay::RailWidth(View.w) : std::clamp(View.w * 0.208f, 264.0f * LayoutScale, 322.0f * LayoutScale);
	View.VSplitLeft(SidebarWidth, &Header, &Body);
	Body.VSplitLeft(Gap, nullptr, &Body);
	if(!Modern)
	{
		ProfileSurface(Header, 0.78f);
		Header.Margin(16.0f * LayoutScale, &Header);
	}
	if(pFriend && !DDStatsOnly)
	{
		CUIRect Source;
		Header.HSplitBottom(30.0f * LayoutScale, &Header, &Source);
		Source.HMargin(2.0f, &Source);
		RenderProfileSourceSwitch(Source, &m_FriendProfileShowReiv);
	}
	const int TabCount = pFriend ? 2 : 4;
	const float TabHeight = 36.0f * LayoutScale;
	const float TabGap = 6.0f * LayoutScale;
	CUIRect SidebarTabs;
	if(!Modern)
	{
		Header.HSplitBottom(TabCount * TabHeight + (TabCount - 1) * TabGap, &Header, &SidebarTabs);
		Header.HSplitBottom(Gap, &Header, nullptr);
		const float PortraitSize = std::min(Header.w, Header.h * 0.52f);
		Header.HSplitTop(PortraitSize, &Identity, &Details);
		Identity.VMargin((Identity.w - PortraitSize) * 0.5f, &Identity);
		Details.HSplitTop(Gap, nullptr, &Details);
		ReivStyle::DrawShadow(Identity, 10.0f);
		Identity.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.22f), IGraphics::CORNER_ALL, 10.0f);
		static IGraphics::CTextureHandle s_TutorialPreview;
		if(!s_TutorialPreview.IsValid())
			s_TutorialPreview = Graphics()->LoadTexture("menuimages/tutorial-profile.png", IStorage::TYPE_ALL);
		if(s_TutorialPreview.IsValid())
		{
			Graphics()->TextureSet(s_TutorialPreview);
			Graphics()->WrapClamp();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1, 1, 1, ProfileOpacity);
			constexpr int Segments = 24;
			const float Radius = std::min(9.0f, Identity.h * 0.5f);
			const auto Strip = [&](float Top, float Bottom, float TopInset, float BottomInset) {
				const float UTop = 0.74f * TopInset / Identity.w;
				const float UBottom = 0.74f * BottomInset / Identity.w;
				Graphics()->QuadsSetSubsetFree(0.13f + UTop, Top / Identity.h, 0.87f - UTop, Top / Identity.h,
					0.13f + UBottom, Bottom / Identity.h, 0.87f - UBottom, Bottom / Identity.h);
				const IGraphics::CFreeformItem Quad(
					vec2(Identity.x + TopInset, Identity.y + Top), vec2(Identity.x + Identity.w - TopInset, Identity.y + Top),
					vec2(Identity.x + BottomInset, Identity.y + Bottom), vec2(Identity.x + Identity.w - BottomInset, Identity.y + Bottom));
				Graphics()->QuadsDrawFreeform(&Quad, 1);
			};
			for(int Index = 0; Index < Segments; ++Index)
			{
				const float A = Index * (pi / 2.0f) / Segments;
				const float B = (Index + 1) * (pi / 2.0f) / Segments;
				const float Top = Radius * (1.0f - std::cos(A));
				const float Bottom = Radius * (1.0f - std::cos(B));
				const float TopInset = Radius * (1.0f - std::sin(A));
				const float BottomInset = Radius * (1.0f - std::sin(B));
				Strip(Top, Bottom, TopInset, BottomInset);
				Strip(Identity.h - Bottom, Identity.h - Top, BottomInset, TopInset);
			}
			Strip(Radius, Identity.h - Radius, 0.0f, 0.0f);
			Graphics()->QuadsEnd();
			Graphics()->WrapNormal();
		}
	}
	CUIRect PetCard{}, Banner{};
	const char *apPages[] = {Localize("Profile"), Localize("Statistics"), Localize("Account"), Localize("Pet"), Localize("Maps"), Localize("Achievements")};
	if(Modern)
	{
		using Bay::ERole;
		Bay::Panel(Header, ProfileOpacity);
		Bay::Panel(Body, ProfileOpacity);
		Header.Margin(11.0f, &Header);
		Body.Margin(16.0f, &Body);
		static CButtonContainer s_aSource[2], s_aNav[6], s_Back, s_Edit;
		CUIRect Source, Back, Title;
		Header.HSplitTop(28.0f, &Source, &Header);
		CUIRect aSource[2];
		Source.VSplitMid(&aSource[0], &aSource[1], 4.0f);
		for(int i = 0; i < 2; ++i)
		{
			if(Bay::Button(Ui(), Graphics(), &s_aSource[i], aSource[i], i ? "REIV" : "DDStats", ShowReiv == (i != 0) ? ERole::Selected : ERole::Segment))
			{
				ShowReiv = m_ProfileShowReiv = i != 0;
				if(s_Page != 1 && s_Page != 4)
					s_Page = 0;
				s_Password.Clear();
				s_ConfirmImport = false;
			}
		}
		Header.HSplitBottom(36.0f, &Header, &Back);
		if(Bay::Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Navigation, "\uF060"))
		{
			if(Client()->State() == IClient::STATE_ONLINE)
				m_GamePage = PAGE_GAME;
			else
				SetShowStart(true);
		}
		Header.HSplitBottom(76.0f, &Header, &PetCard);
		Header.HSplitTop(12.0f, nullptr, &Header);
		const char *apIcons[] = {"\uF007", "\uF201", "\uF3ED", "\uF1B0", "\uF279", "\uF091"};
		for(int Page : {0, 1, 4, 5, 3, 2})
		{
			if(!ShowReiv && (Page == 5 || Page == 3 || Page == 2))
				continue;
			if(Page == 2)
			{
				Header.HSplitTop(12.0f, nullptr, &Header);
				Header.HSplitTop(1.0f, &Row, &Header);
				Row.Draw(ColorRGBA(1, 1, 1, 0.07f), 0, 0.0f);
				Header.HSplitTop(10.0f, nullptr, &Header);
			}
			Header.HSplitTop(36.0f, &Row, &Header);
			if(Bay::Button(Ui(), Graphics(), &s_aNav[Page], Row, apPages[Page], s_Page == Page ? ERole::Selected : ERole::Navigation, apIcons[Page]))
			{
				s_Page = Page;
				s_Password.Clear();
				s_ConfirmImport = false;
			}
			Header.HSplitTop(3.0f, nullptr, &Header);
		}
		Body.HSplitTop(32.0f, &Title, &Body);
		if(ShowReiv && s_Page == 0)
		{
			CUIRect Edit;
			Title.VSplitRight(184.0f, &Title, &Edit);
			if(Bay::Button(Ui(), Graphics(), &s_Edit, Edit, Localize("Edit profile"), ERole::Segment, "\uF303"))
				s_Page = 2;
		}
		if(s_Page == 1)
		{
			static CUi::SDropDownState s_ModeMenu;
			static CScrollRegion s_ModeList;
			s_ModeMenu.m_SelectionPopupContext.m_pScrollRegion = &s_ModeList;
			const char *apChoices[] = {Localize("Stats overview"), "DDRace", "Gores", "FNG", "Block", "PvP", Localize("Other game modes")};
			CUIRect Select;
			Title.VSplitRight(184, &Title, &Select);
			const int Next = Ui()->DoDropDown(&Select, s_Report, apChoices, (int)std::size(apChoices), s_ModeMenu);
			if(Next >= 0 && Next < (int)std::size(apChoices))
				s_Report = Next;
		}
		Ui()->DoLabel(&Title, apPages[s_Page], 20.0f, TEXTALIGN_ML);
		Body.HSplitTop(12.0f, nullptr, &Body);
		Details = Body;
		Identity = Body;
		if(s_Page == 0)
		{
			Body.HSplitTop(Body.h * 0.29f, &Banner, &Body);
			static const auto s_Cover = Graphics()->LoadTexture("menuimages/reiv-profile.png", IStorage::TYPE_ALL);
			Graphics()->TextureSet(s_Cover);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1, 1, 1, ProfileOpacity);
			IGraphics::CQuadItem Quad(Banner.x, Banner.y, Banner.w, Banner.h);
			Graphics()->QuadsDrawTL(&Quad, 1);
			Graphics()->QuadsEnd();
			Banner.VSplitLeft(Banner.h, &Identity, &Details);
			Details.HMargin((Details.h - 92.0f) * 0.5f, &Details);
		}
	}
	const bool ShowIdentity = !Modern || Banner.w > 0;
	const float GroundY = Identity.y + Identity.h * (Modern ? 0.77f : 246.0f / 340.0f);
	Identity.Margin(10.0f, &Identity);
	Preview = Identity;
	const char *pName = DDStatsOnly ? PendingFriend.m_Name.c_str() :
			    pFriend     ? Sync.FriendDisplayName(pFriend->m_Id.c_str(), pFriend->m_Name.c_str()) :
					  Client()->PlayerName();
	CTeeRenderInfo Tee;
	Tee.Apply(GameClient()->m_Skins.Find(pFriend ? (pFriend->m_Skin.empty() ? "default" : pFriend->m_Skin.c_str()) : g_Config.m_ClPlayerSkin));
	if(pFriend)
		Tee.ApplyColors(pFriend->m_CustomSkinColors, pFriend->m_SkinBody, pFriend->m_SkinFeet);
	else
		Tee.ApplyColors(g_Config.m_ClPlayerUseCustomColor, g_Config.m_ClPlayerColorBody, g_Config.m_ClPlayerColorFeet);
	if(DDStatsOnly && m_DDStatsClientId >= 0 && m_DDStatsClientId < MAX_CLIENTS)
	{
		const auto &Player = GameClient()->m_aClients[m_DDStatsClientId];
		if(Player.m_Active && str_comp(Player.m_aName, pName) == 0)
			Tee = Player.m_RenderInfo;
	}
	Tee.m_Size = Identity.w * (Modern ? 0.82f : 0.56f);
	vec2 FeetOffset;
	float FeetWidth, FeetHeight;
	CRenderTools::GetRenderTeeFeetSize(CAnimState::GetIdle(), &Tee, FeetOffset, FeetWidth, FeetHeight);
	const float Scale = Tee.m_Size / 64.0f;
	const float FeetY = -16.0f * Scale + std::max(CAnimState::GetIdle()->GetFrontFoot()->m_Y, CAnimState::GetIdle()->GetBackFoot()->m_Y) * Scale + FeetOffset.y + FeetHeight;
	const vec2 TeePosition(Preview.Center().x, GroundY - FeetY);
	if(ShowIdentity)
	{
		RenderTools()->RenderTee(CAnimState::GetIdle(), &Tee, EMOTE_NORMAL, ReivStyle::LookAt(TeePosition, Ui()->MousePos()), TeePosition, ProfileOpacity);
	}
	const auto &PetProfile = Sync.PetProfile(pFriend != nullptr);
	CUIRect PetHover{};
	float PetTooltipAlpha = 0.0f;
	static UiAnimation::CFloat s_PetTooltipAlpha;
	if((!Modern || ShowReiv) && !DDStatsOnly && PetProfile.m_Level > 0 && (pFriend ? PetProfile.m_Visible : Modern || g_Config.m_ClReivPetShow != 0))
	{
		CTeeRenderInfo Pet;
		Pet.Apply(GameClient()->m_Skins.Find(pFriend ? PetProfile.m_Skin.c_str() : g_Config.m_ClReivPetSkin));
		Pet.ApplyColors(pFriend ? PetProfile.m_CustomColors : g_Config.m_ClReivPetCustomColor != 0,
			pFriend ? PetProfile.m_Body : g_Config.m_ClReivPetBodyColor,
			pFriend ? PetProfile.m_Feet : g_Config.m_ClReivPetFeetColor);
		Pet.m_Size = Modern ? 29.0f : Tee.m_Size * 0.47f;
		const double Seconds = time_get() / static_cast<double>(time_freq());
		const vec2 At = Modern ? vec2(PetCard.x + 23.0f, PetCard.Center().y) : TeePosition + vec2(Identity.w * 0.31f + 1.5f * std::sin(Seconds * 0.5), -Tee.m_Size * 0.46f + CPet::Hover(Seconds).y * (3.0f / 8.0f));
		if(Modern)
		{
			CUIRect Info, Bar;
			PetCard.VSplitLeft(50.0f, nullptr, &Info);
			Info.HMargin(15.0f, &Info);
			Info.HSplitTop(20.0f, &Row, &Info);
			Ui()->DoLabel(&Row, PetProfile.m_Name.empty() ? Localize("Pet") : PetProfile.m_Name.c_str(), 13.0f, TEXTALIGN_ML, {.m_MaxWidth = Row.w, .m_EllipsisAtEnd = true});
			char aLevel[64];
			str_format(aLevel, sizeof(aLevel), Localize("Level %d"), PetProfile.m_Level);
			Info.HSplitTop(18.0f, &Row, &Info);
			Ui()->DoLabel(&Row, aLevel, 11.0f, TEXTALIGN_ML);
			Info.HSplitTop(4.0f, &Bar, nullptr);
			Bar.Draw(ColorRGBA(1, 1, 1, 0.1f), IGraphics::CORNER_ALL, 2.0f);
			Bar.w *= std::clamp(float(PetProfile.m_Xp - PetProfile.m_LevelStart) / std::max<int64_t>(1, PetProfile.m_NextLevel - PetProfile.m_LevelStart), 0.0f, 1.0f);
			if(Bar.w > 0)
				Bar.Draw(Bay::Accent, IGraphics::CORNER_ALL, 2.0f);
		}
		RenderTools()->RenderTee(CAnimState::GetIdle(), &Pet, EMOTE_HAPPY, CPet::LookAt(Ui()->MousePos() - At), At, ProfileOpacity);
		PetHover = {At.x - Pet.m_Size * 0.5f, At.y - Pet.m_Size * 0.5f, Pet.m_Size, Pet.m_Size};
	}
	PetTooltipAlpha = s_PetTooltipAlpha.Update(time_get_nanoseconds(), PetHover.w > 0.0f && Ui()->MouseHovered(&PetHover) ? 1.0f : 0.0f, std::chrono::milliseconds(160));

	const float IdentityScale = Modern ? 1.0f : LayoutScale;
	CUIRect Heading;
	Details.HSplitTop(32.0f * IdentityScale, &Heading, &Details);
	SLabelProperties SourceStyle;
	SourceStyle.SetColor(Modern ? Bay::Accent : ReivStyle::MUTED);
	if(ShowIdentity && !DDStatsOnly)
	{
		char aPublicId[16] = "-";
		if(pFriend)
			str_copy(aPublicId, pFriend->m_Id.c_str());
		else if(Sync.PublicId()[0])
			str_copy(aPublicId, Sync.PublicId());
		else if(*pId)
			str_format(aPublicId, sizeof(aPublicId), "%08u", GameClient()->m_LocalProfile.PublicNumber());
		CUIRect IdChip, CopyId;
		Details.HSplitTop(24.0f * IdentityScale, &IdChip, &Details);
		IdChip.VSplitLeft(std::min(IdChip.w, (Modern ? 132.0f : 144.0f * LayoutScale)), &IdChip, nullptr);
		IdChip.VSplitRight(IdChip.h, &IdChip, &CopyId);
		char aIdLabel[24];
		str_format(aIdLabel, sizeof(aIdLabel), "ID · %s", aPublicId);
		Ui()->DoLabel(&IdChip, aIdLabel, 13.0f * IdentityScale, TEXTALIGN_ML, SourceStyle);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		ReivStyle::DrawProfileButton(CopyId, false, Ui()->ButtonHover(&s_Copy), 3.0f);
		Ui()->DoLabel(&CopyId, "\uF0C5", CopyId.h * 0.60f, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		if(Ui()->DoButtonLogic(&s_Copy, 0, &CopyId, BUTTONFLAG_LEFT) && (pFriend || *pId))
		{
			Input()->SetClipboardText(aPublicId);
			s_pStatus = Localize("Full public ID copied.");
		}
	}
	const auto &Profile = GameClient()->m_LocalProfile;

	const bool HasBadgeMetrics = (!pFriend || FriendStatsReady) && Sync.HaveBadgeMetrics(pFriend != nullptr);
	const auto &BadgeMetrics = Sync.BadgeMetrics(pFriend != nullptr);
	static const std::vector<std::string> s_vNoBadges;
	const auto &Roles = (!pFriend || FriendStatsReady) ? Sync.Badges(pFriend != nullptr) : s_vNoBadges;
	const int64_t BadgeCreated = HasBadgeMetrics && BadgeMetrics.m_Created > 0 ? BadgeMetrics.m_Created :
				     pFriend                                       ? pFriend->m_Created :
										     Profile.CreatedAt();
	struct SDisplayedBadge
	{
		std::string m_Path;
		std::string m_Label;
		std::string m_Key;
		bool m_Hidden = false;
	};
	std::vector<SDisplayedBadge> vBadges;
	const auto CompletedReiv = [&]() -> size_t {
		const size_t ServerFinishes = HasBadgeMetrics ? std::max<int64_t>(0, BadgeMetrics.m_Finishes) : 0;
		if(pFriend)
			return std::max({ServerFinishes, static_cast<size_t>(std::max<int64_t>(0, pFriend->m_Maps)),
				FriendStatsReady ? Sync.FriendImportedMapCount() : size_t{0}});
		return std::max(ServerFinishes, Sync.CompletedMapCount(Profile.MapFinishCount()));
	};
	if(!DDStatsOnly && (pFriend || Sync.HaveProfile() || Profile.MapFinishCount() > 0 || Profile.Seconds() > 0))
	{
		for(const auto &Role : Roles)
		{
			if(Role == "creator")
				continue;
			if(Role == "founder" || Role == "developer" || Role == "moderator")
				vBadges.push_back({"client-badges/reiv-" + Role + ".png",
					Role == "founder"   ? Localize("Founder · Awarded to the founder of Reiv") :
					Role == "developer" ? Localize("Developer · Awarded to the lead developer of Reiv") :
							      Localize("Moderator · Awarded by the Reiv team to moderators"),
					Role});
			else
				vBadges.push_back({{}, Role, Role});
		}
		if(BadgeCreated > 0)
		{
			using namespace std::chrono;
			const sys_seconds Registered{seconds{BadgeCreated}};
			const sys_seconds Now{seconds{time_timestamp()}};
			const auto Day = floor<days>(Registered);
			const year_month_day Date{Day};
			const year_month_day Today{floor<days>(std::max(Now, Registered))};
			const year_month Start = Date.year() / Date.month();
			const auto Anniversary = [&](int Months) {
				const auto Month = Start + months{Months};
				return sys_days{Month / std::min(Date.day(), (Month / last).day())};
			};
			int Months = ((Today.year() / Today.month()) - Start).count();
			if(Anniversary(Months) > sys_days{Today})
				--Months;
			const int Days = (sys_days{Today} - Anniversary(Months)).count();
			const int Tier = std::min(Months / 12, 5);
			static const char *apRoman[] = {"I", "II", "III", "IV", "V", "VI"};
			char aText[160];
			str_format(aText, sizeof(aText), Localize("Anniversary %s · Account age: %d yr %d mo %d d"), apRoman[Tier], Months / 12, Months % 12, Days);
			vBadges.push_back({"client-badges/reiv-age-" + std::to_string(Tier) + ".png", aText, "age"});
		}
		const auto Milestone = [&](const char *pFamily, const char *pFormat, int64_t Value, const std::array<int, 6> &Thresholds) {
			static const char *apRoman[] = {"I", "II", "III", "IV", "V", "VI"};
			const int Best = static_cast<int>(std::upper_bound(Thresholds.begin(), Thresholds.end(), Value) - Thresholds.begin()) - 1;
			if(Best >= 0)
			{
				char aText[120];
				str_format(aText, sizeof(aText), pFormat, apRoman[Best], Thresholds[Best]);
				vBadges.push_back({std::string("client-badges/reiv-") + pFamily + "-" + std::to_string(Best) + ".png", aText, pFamily});
			}
		};
		const int64_t Finishes = CompletedReiv();
		Milestone("maps", Localize("Finisher %s · Complete %d maps"), Finishes, {10, 50, 150, 300, 750, 1500});
		// Playtime badges follow the authoritative Reiv statistics from the server, not the local profile.
		const bool Friend = pFriend != nullptr;
		const int64_t HoursPlayed = HasBadgeMetrics ? BadgeMetrics.m_Seconds :
							      (Friend ? std::max<int64_t>(0, pFriend->m_Seconds) : Profile.Seconds());
		Milestone("hours", Localize("Playtime %s · Play %d hours in Reiv"), HoursPlayed / 3600, {10, 100, 300, 750, 1500, 3000});
	}
	const std::string_view Layout = (!pFriend || FriendStatsReady) ? Sync.ProfileBadgeLayout(pFriend != nullptr) : std::string_view{};
	const auto PositionFor = [&](const SDisplayedBadge &Badge) {
		const auto Shown = Layout.find("," + Badge.m_Key + ",");
		const auto Hidden = Layout.find(",!" + Badge.m_Key + ",");
		return std::min(Shown, Hidden);
	};
	for(auto &Badge : vBadges)
		Badge.m_Hidden = Layout.find(",!" + Badge.m_Key + ",") != std::string::npos;
	std::stable_sort(vBadges.begin(), vBadges.end(), [&](const auto &A, const auto &B) { return PositionFor(A) < PositionFor(B); });
	const auto vAllBadges = vBadges;
	std::erase_if(vBadges, [](const auto &Badge) { return Badge.m_Hidden; });
	bool EditingName = false;
	if(pFriend && pFriend->m_Relation == "friend")
	{
		static CButtonContainer s_EditNickname;
		CUIRect EditButton;
		Heading.VSplitRight(Heading.h, &Heading, &EditButton);
		Heading.VSplitRight(6.0f * LayoutScale, &Heading, nullptr);
		EditingName = m_EditingAliasId == pFriend->m_Id;
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		const bool Pressed = DoButton_Menu(&s_EditNickname, EditingName ? "\uF00C" : FontIcon::PENCIL, EditingName, &EditButton);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		const bool Save = EditingName && Pressed;
		if(!EditingName && Pressed)
		{
			m_EditingAliasId = pFriend->m_Id;
			m_FriendAliasInput.Set(Sync.FriendDisplayName(pFriend->m_Id.c_str(), ""));
			Ui()->SetActiveItem(&m_FriendAliasInput);
			EditingName = true;
		}
		if(EditingName)
		{
			m_FriendAliasInput.SetEmptyText(pFriend->m_Name.c_str());
			Ui()->DoEditBox(&m_FriendAliasInput, &Heading, 17.0f * LayoutScale);
			if(Save || (m_FriendAliasInput.IsActive() && Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER)))
			{
				std::string Alias = m_FriendAliasInput.GetString();
				std::erase_if(Alias, [](unsigned char Ch) { return Ch < 32 || Ch == 127; });
				if(Sync.SetFriendNickname(pFriend->m_Id.c_str(), Alias.c_str()))
				{
					m_FriendAliasInput.Deactivate();
					m_EditingAliasId.clear();
					EditingName = false;
					pName = Sync.FriendDisplayName(pFriend->m_Id.c_str(), pFriend->m_Name.c_str());
				}
			}
		}
	}
	if(ShowIdentity && !EditingName)
		Ui()->DoLabel(&Heading, pName, 24.0f * IdentityScale, TEXTALIGN_ML, {.m_MaxWidth = Heading.w, .m_EllipsisAtEnd = true});
	Details.HSplitTop(vBadges.empty() ? 0.0f : 36.0f * IdentityScale, &Heading, &Details);
	const size_t Count = std::min<size_t>(vBadges.size(), 6);
	const bool More = Count < vBadges.size();
	const float BadgeGap = 3.0f * IdentityScale;
	const float BadgeSize = std::min(26.0f * IdentityScale, (Heading.w - 7.0f * BadgeGap - (More ? 18.0f : 0.0f)) / 6.0f);
	const float BadgeWidth = Count ? (BadgeSize + BadgeGap) * Count + BadgeGap + (More ? 18.0f : 0.0f) : 0.0f;
	CUIRect Container;
	bool BadgeHovered = false;
	static CUIRect s_BadgeHover;
	static std::string s_BadgeTooltip;
	static UiAnimation::CFloat s_BadgeTooltipAlpha;
	const auto DrawBadge = [&](const SDisplayedBadge &Badge, CUIRect BadgeRect) {
		static std::unordered_map<std::string, IGraphics::CTextureHandle> s_BadgeTextures;
		if(!Badge.m_Path.empty())
		{
			auto [It, Inserted] = s_BadgeTextures.try_emplace(Badge.m_Path);
			if(Inserted)
				It->second = Graphics()->LoadTexture(Badge.m_Path.c_str(), IStorage::TYPE_ALL);
			if(It->second.IsValid())
			{
				const float Size = BadgeRect.w;
				const vec2 Center = BadgeRect.Center();
				Graphics()->TextureSet(It->second);
				Graphics()->QuadsBegin();
				Graphics()->SetColor(1, 1, 1, ProfileOpacity);
				const IGraphics::CQuadItem Item(Center.x - Size * 0.5f, Center.y - Size * 0.5f, Size, Size);
				Graphics()->QuadsDrawTL(&Item, 1);
				Graphics()->QuadsEnd();
			}
		}
		else
		{
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Ui()->DoLabel(&BadgeRect, "\uF521", 10.0f, TEXTALIGN_MC);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}
	};
	if(ShowIdentity && Count)
	{
		Heading.VSplitLeft(BadgeWidth, &Container, nullptr);
		Container.HMargin(std::max(0.0f, (Container.h - BadgeSize - 2.0f * BadgeGap) * 0.5f), &Container);
		if(!Modern)
			ProfileSurface(Container, 0.62f, 4.0f);
		Container.Margin(BadgeGap, &Container);
		for(size_t Index = 0; Index < Count; ++Index)
		{
			const auto &Badge = vBadges[Index];
			CUIRect BadgeRect;
			Container.VSplitLeft(BadgeSize, &BadgeRect, &Container);
			if(Index + 1 < Count || More)
				Container.VSplitLeft(BadgeGap, nullptr, &Container);
			DrawBadge(Badge, BadgeRect);
			if(Ui()->MouseHovered(&BadgeRect))
			{
				BadgeHovered = true;
				s_BadgeHover = BadgeRect;
				s_BadgeTooltip = Badge.m_Label;
			}
		}
		if(More)
		{
			char aExtra[16];
			str_format(aExtra, sizeof(aExtra), "+%d", static_cast<int>(vBadges.size() - Count));
			Ui()->DoLabel(&Container, aExtra, 8.0f, TEXTALIGN_MC);
			if(Ui()->MouseHovered(&Container))
			{
				BadgeHovered = true;
				s_BadgeHover = Container;
				s_BadgeTooltip.clear();
				for(size_t Index = Count; Index < vBadges.size(); ++Index)
				{
					if(Index != Count)
						s_BadgeTooltip += "\n";
					s_BadgeTooltip += vBadges[Index].m_Label;
				}
			}
		}
	}
	const float BadgeTooltipAlpha = s_BadgeTooltipAlpha.Update(time_get_nanoseconds(), BadgeHovered ? 1.0f : 0.0f, std::chrono::milliseconds(160));
	const auto DrawOverlays = [&]() {
		const bool ShowPetTooltip = PetHover.w > 0.0f && PetTooltipAlpha > 0.01f;
		const bool ShowBadgeTooltip = BadgeTooltipAlpha > 0.01f && !s_BadgeTooltip.empty();
		if(!ShowPetTooltip && !ShowBadgeTooltip)
			return;
		// Temporarily remove the caller's clips so tooltips can extend beyond the profile.
		std::vector<CUIRect> vClips;
		while(Ui()->IsClipped())
		{
			vClips.push_back(*Ui()->ClipArea());
			Ui()->ClipDisable();
		}
		if(ShowPetTooltip)
		{
			const float TooltipWidth = 150.0f;
			constexpr float TooltipHeight = 48.0f;
			const auto *pScreen = Ui()->Screen();
			CUIRect Tooltip = {PetHover.Center().x - TooltipWidth * 0.5f,
				PetHover.y - TooltipHeight - 8.0f,
				TooltipWidth, TooltipHeight};
			Tooltip.x = std::clamp(Tooltip.x, pScreen->x + 2.0f, pScreen->x + pScreen->w - Tooltip.w - 2.0f);
			Tooltip.y = std::clamp(Tooltip.y, pScreen->y + 2.0f, pScreen->y + pScreen->h - Tooltip.h - 2.0f);
			ReivStyle::DrawProfilePanel(Tooltip, 0.96f, 6.0f, ProfileOpacity * PetTooltipAlpha);
			CUIRect Content, Name, Level, Track;
			Tooltip.Margin(7.0f, &Content);
			Content.HSplitTop(11.0f, &Name, &Content);
			const char *pPetName = PetProfile.m_Name.empty() ? Localize("Pet") : PetProfile.m_Name.c_str();
			SLabelProperties NameStyle;
			NameStyle.m_MaxWidth = Name.w;
			NameStyle.m_EllipsisAtEnd = true;
			NameStyle.SetColor(ReivStyle::VIOLET.WithMultipliedAlpha(PetTooltipAlpha));
			Ui()->DoLabel(&Name, pPetName, 9.0f, TEXTALIGN_ML, NameStyle);
			Content.HSplitTop(10.0f, &Level, &Content);
			char aLevel[32], aXp[48];
			str_format(aLevel, sizeof(aLevel), Localize("Level %d"), PetProfile.m_Level);
			const int64_t Span = std::max<int64_t>(1, PetProfile.m_NextLevel - PetProfile.m_LevelStart);
			const int64_t Current = std::clamp(PetProfile.m_Xp - PetProfile.m_LevelStart, int64_t{0}, Span);
			const float Fraction = std::clamp(Current / static_cast<float>(Span), 0.0f, 1.0f);
			str_format(aXp, sizeof(aXp), Localize("%lld / %lld XP"),
				static_cast<long long>(Current), static_cast<long long>(Span));
			SLabelProperties Muted;
			Muted.SetColor(ReivStyle::VIOLET.WithMultipliedAlpha(PetTooltipAlpha));
			Ui()->DoLabel(&Level, aLevel, 8.0f, TEXTALIGN_ML, Muted);
			Ui()->DoLabel(&Level, aXp, 7.0f, TEXTALIGN_MR, Muted);
			Content.HSplitTop(4.0f, nullptr, &Content);
			Content.HSplitTop(5.0f, &Track, nullptr);
			Track.Draw(ReivStyle::MUTED.WithAlpha(0.30f * ProfileOpacity * PetTooltipAlpha), IGraphics::CORNER_ALL, 2.5f);
			CUIRect Fill = Track;
			Fill.w *= Fraction;
			Fill.Draw(ReivStyle::VIOLET.WithAlpha(ProfileOpacity * PetTooltipAlpha), IGraphics::CORNER_ALL, 2.5f);
		}
		if(ShowBadgeTooltip)
		{
			constexpr float FontSize = 9.0f;
			float Width = 0.0f;
			int Lines = 0;
			size_t Start = 0;
			do
			{
				const size_t End = s_BadgeTooltip.find('\n', Start);
				const std::string Line = s_BadgeTooltip.substr(Start, End - Start);
				Width = std::max(Width, TextRender()->TextWidth(FontSize, Line.c_str()));
				++Lines;
				if(End == std::string::npos)
					break;
				Start = End + 1;
			} while(true);
			const auto *pScreen = Ui()->Screen();
			Width = std::min(Width + 14.0f, pScreen->w - 4.0f);
			const float Height = std::min(Lines * 12.0f + 14.0f, pScreen->h - 4.0f);
			CUIRect Tooltip = {s_BadgeHover.Center().x - Width * 0.5f, s_BadgeHover.y - Height - 8.0f, Width, Height};
			Tooltip.x = std::clamp(Tooltip.x, pScreen->x + 2.0f, pScreen->x + pScreen->w - Tooltip.w - 2.0f);
			Tooltip.y = std::clamp(Tooltip.y, pScreen->y + 2.0f, pScreen->y + pScreen->h - Tooltip.h - 2.0f);
			ReivStyle::DrawProfilePanel(Tooltip, 0.96f, 6.0f, ProfileOpacity * BadgeTooltipAlpha);
			CUIRect Content;
			Tooltip.Margin(7.0f, &Content);
			Start = 0;
			do
			{
				const size_t End = s_BadgeTooltip.find('\n', Start);
				const std::string Line = s_BadgeTooltip.substr(Start, End - Start);
				CUIRect Label;
				Content.HSplitTop(12.0f, &Label, &Content);
				SLabelProperties Style;
				Style.m_MaxWidth = Label.w;
				Style.m_EllipsisAtEnd = true;
				Style.SetColor(ReivStyle::VIOLET.WithMultipliedAlpha(BadgeTooltipAlpha));
				Ui()->DoLabel(&Label, Line.c_str(), FontSize, TEXTALIGN_ML, Style);
				if(End == std::string::npos)
					break;
				Start = End + 1;
			} while(true);
		}
		for(auto It = vClips.rbegin(); It != vClips.rend(); ++It)
			Ui()->ClipEnable(&*It);
	};

	CUIRect BioContent;
	Details.HSplitTop(DDStatsOnly ? 0.0f : std::max(0.0f, Details.h - 108.0f * LayoutScale), &BioContent, &Details);
	BioContent.HMargin(DDStatsOnly ? 0.0f : 5.0f * LayoutScale, &BioContent);
	static CLineInputBuffered<481> s_Bio;
	static std::string s_BioLoaded, s_BioAccount;
	const bool EditProfile = !pFriend && s_Page == 2 && Sync.PublicId()[0];
	if(EditProfile && (s_BioAccount != Sync.PublicId() || (!s_Bio.IsActive() && s_BioLoaded != Sync.ProfileBio())))
	{
		s_BioAccount = Sync.PublicId();
		s_BioLoaded = Sync.ProfileBio();
		s_Bio.Set(s_BioLoaded.c_str());
	}
	if(!Modern && !DDStatsOnly)
	{
		const std::string Bio = EditProfile ? s_Bio.GetString() : Sync.ProfileBio(pFriend != nullptr);
		if(!Bio.empty())
		{
			Ui()->ClipEnable(&BioContent);
			TextRender()->TextColor(ReivStyle::MUTED);
			TextRender()->Text(BioContent.x, BioContent.y, 14.0f * LayoutScale, Bio.c_str(), BioContent.w);
			TextRender()->TextColor(ReivStyle::TEXT);
			Ui()->ClipDisable();
		}
	}
	const int OwnPoints = Client()->InfoState() == IClient::EInfoState::SUCCESS ? Client()->Points() : -1;
	const auto *pDDNet = ServerBrowser()->Community(IServerBrowser::COMMUNITY_DDNET);

	char aValue[24];
	SLabelProperties Muted;
	Muted.SetColor(ColorRGBA(0.72f, 0.72f, 0.77f, 1.0f));
	char aCreated[24] = "—";
	const auto Created = BadgeMetrics.m_Created > 0 && (!pFriend || FriendStatsReady) ? BadgeMetrics.m_Created : pFriend ? pFriend->m_Created :
															       Profile.CreatedAt();
	if(Created > 0)
		str_timestamp_ex(static_cast<time_t>(Created), aCreated, sizeof(aCreated), "%d.%m.%Y");
	const auto ProfileLabel = [&](const CUIRect &Rect, const char *pText, float Size, bool Secondary = false) {
		SLabelProperties Props;
		Props.m_MaxWidth = Rect.w;
		Props.m_EllipsisAtEnd = true;
		Props.SetColor(Secondary ? ReivStyle::MUTED : ReivStyle::TEXT);
		Ui()->DoLabel(&Rect, pText, Size, TEXTALIGN_ML, Props);
	};
	const auto Hours = [](double Seconds) {
		char aText[32];
		str_format(aText, sizeof(aText), Localize("%.1f h"), Seconds / 3600.0);
		return std::string(aText);
	};
	struct SDDStats
	{
		std::string m_Nickname;
		std::shared_ptr<IHttpRequest> m_pRequest;
		int64_t m_RetryAt = 0;
		unsigned m_Failures = 0;
		int64_t m_Seconds = -1, m_Average = -1;
		int m_Points = -1;
		std::unordered_set<std::string> m_FinishedMaps;
		bool m_HaveFinishes = false;
		std::array<uint64_t, CLocalProfile::NUM_MODES> m_aModes{};
		bool m_HaveModes = false;
		bool m_UseSecureDns = false;
	};
	static std::deque<SDDStats> s_DDStatsCache;
	std::string LookupName = pFriend ? pFriend->m_Name : pName;
	const auto Last = LookupName.find_last_not_of(" \t\r\n");
	LookupName.resize(Last == std::string::npos ? 0 : Last + 1);
	const auto CachedStats = std::find_if(s_DDStatsCache.begin(), s_DDStatsCache.end(),
		[&](const SDDStats &Stats) { return Stats.m_Nickname == LookupName; });
	if(CachedStats != s_DDStatsCache.end())
	{
		std::rotate(s_DDStatsCache.begin(), CachedStats, CachedStats + 1);
	}
	else
	{
		if(s_DDStatsCache.size() >= 8)
		{
			if(s_DDStatsCache.back().m_pRequest)
				s_DDStatsCache.back().m_pRequest->Abort();
			s_DDStatsCache.pop_back();
		}
		s_DDStatsCache.emplace_front().m_Nickname = LookupName;
	}
	auto &s_DDStats = s_DDStatsCache.front();
	const int64_t StatsNow = time_get();
	if(!LookupName.empty())
	{
		if(s_DDStats.m_pRequest && s_DDStats.m_pRequest->Done())
		{
			const auto Request = std::move(s_DDStats.m_pRequest);
			std::unique_ptr<json_value, decltype(&json_value_free)> Root(
				Request->State() == EHttpState::DONE ? Request->ResultJson() : nullptr, json_value_free);
			const unsigned Failures = s_DDStats.m_Failures = std::min(5U, s_DDStats.m_Failures + 1);
			s_DDStats.m_RetryAt = StatsNow + (Failures == 1 ? 0 : time_freq());
			if(Root && (*Root)["profile"]["name"].type == json_string &&
				str_comp((*Root)["profile"]["name"], s_DDStats.m_Nickname.c_str()) == 0)
			{
				const auto Seconds = [](const json_value &Value) -> int64_t {
					return Value.type == json_integer && Value.u.integer >= 0 && Value.u.integer <= 2000000000 ? Value.u.integer : -1;
				};
				const auto &DDPoints = (*Root)["profile"]["points"];
				s_DDStats.m_Points = DDPoints.type == json_integer && DDPoints.u.integer >= 0 && DDPoints.u.integer <= 2000000000 ? DDPoints.u.integer : -1;
				const auto &Finishes = (*Root)["finishes"];
				s_DDStats.m_HaveFinishes = Finishes.type == json_array;
				s_DDStats.m_FinishedMaps.clear();
				if(s_DDStats.m_HaveFinishes)
					for(unsigned Index = 0; Index < Finishes.u.array.length; ++Index)
					{
						const auto &Map = Finishes[Index]["map"]["map"];
						if(Map.type == json_string)
							s_DDStats.m_FinishedMaps.emplace(static_cast<const char *>(Map));
					}
				const auto &Activity = (*Root)["general_activity"];
				s_DDStats.m_Seconds = Seconds(Activity["total_seconds_played"]);
				s_DDStats.m_Average = Seconds(Activity["average_seconds_played"]);
				const auto &Modes = (*Root)["most_played_gametypes"];
				s_DDStats.m_HaveModes = Modes.type == json_array;
				s_DDStats.m_aModes.fill(0);
				if(s_DDStats.m_HaveModes)
					for(unsigned Index = 0; Index < Modes.u.array.length; ++Index)
					{
						const auto &Entry = Modes[Index];
						const int64_t Time = Seconds(Entry["seconds_played"]);
						if(Entry["key"].type != json_string || Time < 0)
							continue;
						const char *pType = Entry["key"];
						const auto Mode = str_startswith_nocase(pType, "ddnet") ? CLocalProfile::DDRACE : CLocalProfile::ClassifyMode(pType, "");
						s_DDStats.m_aModes[Mode] += Time;
					}
				s_DDStats.m_Failures = 0;
				s_DDStats.m_RetryAt = StatsNow + 3600 * time_freq();
			}
			else
				s_DDStats.m_UseSecureDns = !s_DDStats.m_UseSecureDns;
		}
		if(!s_DDStats.m_pRequest && !s_DDStats.m_Nickname.empty() && StatsNow >= s_DDStats.m_RetryAt)
		{
			char aNick[128], aUrl[192];
			EscapeUrl(aNick, s_DDStats.m_Nickname.c_str());
			str_format(aUrl, sizeof(aUrl), "https://ddstats.tw/player/json?player=%s", aNick);
			s_DDStats.m_pRequest = HttpGet(aUrl);
			s_DDStats.m_pRequest->Sensitive();
			if(s_DDStats.m_UseSecureDns)
				s_DDStats.m_pRequest->DnsOverHttps("https://dns.google/dns-query");
			s_DDStats.m_pRequest->MaxResponseSize(32 * 1024 * 1024);
			s_DDStats.m_pRequest->Timeout(CTimeout{1600, 4500, 0, 0});
			Http()->Run(s_DDStats.m_pRequest);
		}
	}
	const int Points = pFriend ? s_DDStats.m_Points : OwnPoints;
	const bool NickStatsAvailable = pFriend ? s_DDStats.m_HaveFinishes : pDDNet && pDDNet->HasRanks();
	const auto FinishedDDNet = [&](const char *pMap) {
		return NickStatsAvailable && (pFriend ? s_DDStats.m_FinishedMaps.contains(pMap) : pDDNet->HasRank(pMap) == CServerInfo::RANK_RANKED);
	};
	const auto Playtime = [&](CLocalProfile::EMode Mode) -> uint64_t {
		if(!ShowReiv)
			return s_DDStats.m_aModes[Mode];
		if(pFriend)
			return FriendStatsReady ? Sync.FriendModeSeconds(Mode) : uint64_t{0};
		return Sync.HaveServerPlaytime() ? Sync.ModeSeconds(Mode) : Profile.ModeSeconds(Mode);
	};
	const auto FormatTime = [&](double Seconds) {
		if(Seconds < 0.0)
			return std::string("—");
		if(Seconds > 0.0 && Seconds < 360.0)
		{
			char aMinutes[32];
			if(Seconds < 60.0)
				str_copy(aMinutes, Localize("< 1 min"));
			else
				str_format(aMinutes, sizeof(aMinutes), Localize("%d min"), static_cast<int>(Seconds / 60.0));
			return std::string(aMinutes);
		}
		return Hours(Seconds);
	};
	const auto ServerName = [](const char *pServer) {
		std::string Name(pServer);
		const size_t Separator = Name.rfind(" — ");
		if(Separator != std::string::npos)
			Name.resize(Separator);
		return Name.empty() ? std::string("—") : Name;
	};
	Details.HSplitBottom(28.0f * LayoutScale, &Details, &Row);
	const CUIRect CreatedRow = Row;
	const auto Metric = [&](CUIRect Card, const char *pTitle, const std::string &Value, ColorRGBA Color, const char *pIcon) {
		ProfileSurface(Card, 0.62f, ReivStyle::RADIUS);
		Card.VMargin(18.0f * LayoutScale, &Card);
		CUIRect Icon, Label;
		Card.VSplitLeft(36.0f * LayoutScale, &Icon, &Card);
		Card.VSplitLeft(12.0f * LayoutScale, nullptr, &Card);
		Icon.HMargin(std::max(0.0f, (Icon.h - Icon.w) * 0.5f), &Icon);
		Icon.Draw(Color.WithAlpha(0.13f), IGraphics::CORNER_ALL, ReivStyle::RADIUS);
		SLabelProperties Props;
		Props.SetColor(Color);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&Icon, pIcon, 17.0f * LayoutScale, TEXTALIGN_MC, Props);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		Card.HMargin(std::max(0.0f, (Card.h - 57.0f * LayoutScale) * 0.5f), &Card);
		Card.HSplitTop(22.0f * LayoutScale, &Label, &Card);
		ProfileLabel(Label, pTitle, 14.0f * LayoutScale, true);
		ProfileLabel(Card, Value.c_str(), 28.0f * LayoutScale);
	};
	double ReivSeconds = pFriend ? (pFriend->m_Seconds >= 0 ? static_cast<double>(pFriend->m_Seconds) : -1.0) : Profile.Seconds();
	if(FriendStatsReady)
	{
		ReivSeconds = 0.0;
		for(int Mode = 0; Mode < CLocalProfile::NUM_MODES; ++Mode)
			ReivSeconds += Sync.FriendModeSeconds(Mode);
	}
	if(!pFriend && Sync.HaveServerPlaytime())
	{
		ReivSeconds = static_cast<double>(Sync.ServerPlaytimeSeconds());
	}
	if(Sync.HaveBadgeMetrics(pFriend != nullptr))
		ReivSeconds = static_cast<double>(BadgeMetrics.m_Seconds);
	if(!Modern)
	{
		Row = CreatedRow;
		if(!ShowReiv && s_DDStats.m_Seconds < 0)
			ProfileLabel(Row, s_DDStats.m_pRequest ? Localize("Loading DDStats…") : Localize("DDStats unavailable. Retrying…"), 12.0f * LayoutScale, true);
		else if(DDStatsOnly)
			ProfileLabel(Row, "DDStats", 14.0f * LayoutScale, true);
		else
		{
			CUIRect DateLabel, DateValue;
			Row.VSplitRight(Row.w * 0.44f, &DateLabel, &DateValue);
			ProfileLabel(DateLabel, Localize("Profile created"), 13.0f * LayoutScale, true);
			Ui()->DoLabel(&DateValue, aCreated, 13.0f * LayoutScale, TEXTALIGN_MR);
		}
	}
	constexpr CLocalProfile::EMode aModes[] = {CLocalProfile::DDRACE, CLocalProfile::GORES, CLocalProfile::FNG,
		CLocalProfile::BLOCK, CLocalProfile::PVP, CLocalProfile::OTHER};
	const char *apModes[] = {"DDRace", "Gores", "FNG", "Block", "PvP", Localize("Other game modes")};
	const ColorRGBA aModeColors[] = {ReivStyle::BLUE, {0.59f, 0.76f, 0.36f}, ReivStyle::VIOLET,
		ReivStyle::MINT, {0.90f, 0.51f, 0.31f}, {0.59f, 0.59f, 0.66f}};
	const auto RemoteServer = [&](const std::string &Value) {
		for(int Index = 0; Index < ServerBrowser()->NumServers(); ++Index)
		{
			const auto *pServer = ServerBrowser()->Get(Index);
			if(pServer && Value == pServer->m_aAddress)
				return ServerName(pServer->m_aName);
		}
		NETADDR Address;
		return net_addr_from_str(&Address, Value.c_str()) == 0 ? std::string("—") : ServerName(Value.c_str());
	};
	const bool HaveModes = ShowReiv ? (!pFriend || FriendStatsReady) : s_DDStats.m_HaveModes;
	uint64_t TotalModeSeconds = 0;
	for(auto Mode : aModes)
		TotalModeSeconds += Playtime(Mode);
	const auto ModeShare = [&](uint64_t Seconds) {
		char aShare[32] = "—";
		if(HaveModes && TotalModeSeconds)
			str_format(aShare, sizeof(aShare), "%.1f%%", Seconds * 100.0 / TotalModeSeconds);
		return std::string(aShare);
	};
	const auto DrawOverview = [&] {
		CUIRect Content = Body, Totals, Play, Daily, Third;
		Content.HSplitTop(Content.h * 0.17f, &Totals, &Content);
		Content.HSplitTop(Gap, nullptr, &Content);
		Totals.VSplitLeft((Totals.w - 2.0f * Gap) / 3.0f, &Play, &Totals);
		Totals.VSplitLeft(Gap, nullptr, &Totals);
		Totals.VSplitMid(&Daily, &Third, Gap);
		const double Average = ShowReiv ? (pFriend                   ? (FriendStatsReady ? Sync.FriendDaily() : -1.0) :
							  Sync.HaveProfile() ? Sync.DailySeconds() :
									       -1.0) :
						  s_DDStats.m_Average;
		Metric(Play, Localize("Total playtime"), FormatTime(ShowReiv ? ReivSeconds : s_DDStats.m_Seconds), ReivStyle::BLUE, "\uF017");
		Metric(Daily, Localize("Average playtime per day"), FormatTime(Average), ReivStyle::MINT, "\uF073");
		if(ShowReiv)
		{
			const auto Messages = pFriend ? (FriendStatsReady ? Sync.FriendMessages() : -1) : static_cast<int64_t>(Profile.ChatMessages());
			Metric(Third, Localize("Chat messages sent"), Messages < 0 ? "—" : std::to_string(Messages), ReivStyle::BLUE, "\uF4AD");
		}
		else
			Metric(Third, Localize("Points"), Points >= 0 ? std::to_string(Points) : "—", ReivStyle::BLUE, "\uF091");

		CUIRect Modes, Activity;
		Content.VSplitLeft((Content.w - Gap) * 0.55f, &Modes, &Activity);
		Activity.VSplitLeft(Gap, nullptr, &Activity);
		const auto PanelHeading = [&](CUIRect &Panel, const char *pTitle) {
			ProfileSurface(Panel, 0.50f);
			Panel.Margin(20.0f * LayoutScale, &Panel);
			CUIRect Caption;
			Panel.HSplitTop(32.0f * LayoutScale, &Caption, &Panel);
			ProfileLabel(Caption, pTitle, 21.0f * LayoutScale);
			Panel.HSplitTop(Gap, nullptr, &Panel);
		};
		PanelHeading(Modes, Localize("Most played game modes"));
		std::array<size_t, std::size(aModes)> aOrder{};
		std::iota(aOrder.begin(), aOrder.end(), size_t{0});
		std::sort(aOrder.begin(), aOrder.end(), [&](size_t Left, size_t Right) {
			const auto L = Playtime(aModes[Left]), R = Playtime(aModes[Right]);
			return L == R ? Left < Right : L > R;
		});
		const float ModeHeight = Modes.h / aOrder.size();
		for(const size_t Index : aOrder)
		{
			const auto Seconds = Playtime(aModes[Index]);
			CUIRect Entry, Caption, Time, Share, Track, Dot;
			Modes.HSplitTop(ModeHeight, &Entry, &Modes);
			Entry.HMargin(ModeHeight * 0.16f, &Entry);
			Entry.HSplitBottom(7.0f * LayoutScale, &Caption, &Track);
			Caption.VSplitLeft(10.0f * LayoutScale, &Dot, &Caption);
			Dot.HMargin(std::max(0.0f, (Dot.h - Dot.w) * 0.5f), &Dot);
			Dot.Draw(aModeColors[Index], IGraphics::CORNER_ALL, 2.0f);
			Caption.VSplitLeft(12.0f * LayoutScale, nullptr, &Caption);
			Caption.VSplitRight(Caption.w * 0.20f, &Caption, &Share);
			Caption.VSplitRight(Caption.w * 0.45f, &Caption, &Time);
			ProfileLabel(Caption, apModes[Index], 18.0f * LayoutScale);
			Ui()->DoLabel(&Time, HaveModes ? FormatTime(Seconds).c_str() : "—", 17.0f * LayoutScale, TEXTALIGN_MR);
			Ui()->DoLabel(&Share, ModeShare(Seconds).c_str(), 15.0f * LayoutScale, TEXTALIGN_MR, Muted);
			Track.Draw(ReivStyle::SURFACE_LIGHT, IGraphics::CORNER_ALL, Track.h * 0.5f);
			if(HaveModes && Seconds && TotalModeSeconds)
			{
				Track.w *= static_cast<float>(static_cast<double>(Seconds) / TotalModeSeconds);
				Track.Draw(aModeColors[Index], IGraphics::CORNER_ALL, std::min(Track.w, Track.h) * 0.5f);
			}
		}
		const auto ActivityRow = [&](CUIRect Entry, const char *pLabel, const std::string &Value, const char *pIcon) {
			Entry.HMargin(4.0f * LayoutScale, &Entry);
			ProfileSurface(Entry, 0.49f, ReivStyle::RADIUS);
			Entry.VMargin(14.0f * LayoutScale, &Entry);
			CUIRect Icon, Caption;
			Entry.VSplitLeft(32.0f * LayoutScale, &Icon, &Entry);
			Entry.VSplitLeft(10.0f * LayoutScale, nullptr, &Entry);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Ui()->DoLabel(&Icon, pIcon, 19.0f * LayoutScale, TEXTALIGN_MC, Muted);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Entry.HMargin(std::max(0.0f, (Entry.h - 52.0f * LayoutScale) * 0.5f), &Entry);
			Entry.HSplitTop(21.0f * LayoutScale, &Caption, &Entry);
			ProfileLabel(Caption, pLabel, 14.0f * LayoutScale, true);
			ProfileLabel(Entry, Value.c_str(), 18.0f * LayoutScale);
		};
		const auto ActivityPanel = [&](CUIRect Panel, const char *pTitle, const char *pFirst, const std::string &First,
						   const char *pSecond, const std::string &Second, const char *pIconA, const char *pIconB) {
			PanelHeading(Panel, pTitle);
			CUIRect Top, Bottom;
			Panel.HSplitMid(&Top, &Bottom);
			ActivityRow(Top, pFirst, First, pIconA);
			ActivityRow(Bottom, pSecond, Second, pIconB);
		};
		CUIRect Top, Bottom;
		Activity.HSplitMid(&Top, &Bottom, Gap);
		if(ShowReiv)
		{
			uint64_t ServerSeconds = 0;
			const bool Available = !pFriend || FriendStatsReady;
			ActivityPanel(Top, Localize("Profile servers"), Localize("Last server"),
				!Available ? "—" : pFriend ? RemoteServer(Sync.FriendLastServer()) :
							     ServerName(g_Config.m_ClReivServerName),
				Localize("Server with most playtime"),
				!Available ? "—" : pFriend ? RemoteServer(Sync.FriendTopServer()) :
							     ServerName(Profile.MostPlayedServer(ServerSeconds)),
				"\uF2F6", "\uF005");
			const auto Streak = [&](int64_t Days) {
				char aText[32] = "—";
				if(Available && Days >= 0)
					str_format(aText, sizeof(aText), Localize("%llu days"), static_cast<unsigned long long>(Days));
				return std::string(aText);
			};
			ActivityPanel(Bottom, Localize("Gaming streaks"), Localize("Current daily streak"),
				Streak(pFriend ? Sync.FriendStreak() : Profile.ActiveStreak()), Localize("Best daily streak"),
				Streak(pFriend ? Sync.FriendBestStreak() : Profile.BestActiveStreak()), "\uF06D", "\uF091");
		}
		else
		{
			ActivityPanel(Top, "DDStats", Localize("Completed maps"),
				NickStatsAvailable ? std::to_string(pFriend ? s_DDStats.m_FinishedMaps.size() : pDDNet->FinishedMapCount()) : "—",
				Localize("Most played mode"), HaveModes && TotalModeSeconds ? apModes[aOrder[0]] : "—", "\uF11E", "\uF11B");
			const auto ActiveModes = std::count_if(std::begin(aModes), std::end(aModes), [&](auto Mode) { return Playtime(Mode) > 0; });
			ActivityPanel(Bottom, Localize("Activity"), Localize("Active game modes"), HaveModes ? std::to_string(ActiveModes) : "—",
				Localize("Time in the most played mode"), HaveModes && TotalModeSeconds ? FormatTime(Playtime(aModes[aOrder[0]])) : "—", "\uF080", "\uF017");
		}
	};

	static constexpr const char *apTypes[] = {"Novice", "Moderate", "Brutal", "Insane", "Dummy", "Solo", "Race", "Oldschool", "DDmaX", "Event", "Fun"};
	struct SCatalogMap
	{
		CCommunityMap m_Name;
		SHA256_DIGEST m_Hash;
		size_t m_Type;
		int m_Points;
		int m_Stars;
	};
	static std::vector<SCatalogMap> s_vCatalog;
	static std::shared_ptr<IHttpRequest> s_pCatalogRequest;
	static int64_t s_NextCatalogRequest = 0;
	const int64_t Now = time_get();
	if(!s_pCatalogRequest && Now >= s_NextCatalogRequest)
	{
		s_NextCatalogRequest = Now + 60 * time_freq();
		s_pCatalogRequest = HttpGet("https://ddnet.org/releases/maps.json");
		s_pCatalogRequest->MaxResponseSize(8 * 1024 * 1024);
		s_pCatalogRequest->Timeout(CTimeout{10000, 30000, 0, 0});
		Http()->Run(s_pCatalogRequest);
	}
	if(s_pCatalogRequest && s_pCatalogRequest->Done())
	{
		json_value *pCatalog = s_pCatalogRequest->State() == EHttpState::DONE ? s_pCatalogRequest->ResultJson() : nullptr;
		if(pCatalog && pCatalog->type == json_array)
		{
			std::vector<SCatalogMap> vMaps;
			std::unordered_set<CCommunityMap, CCommunityMap::SHash> Seen;
			for(unsigned Index = 0; Index < pCatalog->u.array.length; ++Index)
			{
				const json_value &Map = (*pCatalog)[Index];
				const json_value &Name = Map["name"];
				const json_value &Type = Map["type"];
				if(Name.type != json_string || Type.type != json_string)
					continue;
				const char *pName = Name;
				const char *pType = Type;
				if(str_startswith(pType, "DDmaX"))
					pType = "DDmaX";
				for(size_t Category = 0; Category < std::size(apTypes); ++Category)
				{
					if(str_comp_nocase(pType, apTypes[Category]) == 0 && Seen.emplace(pName).second)
						vMaps.push_back({CCommunityMap(pName), sha256(pName, str_length(pName)), Category, Map["points"].type == json_integer ? static_cast<int>(Map["points"].u.integer) : 0, Map["stars"].type == json_integer ? static_cast<int>(Map["stars"].u.integer) : 0});
				}
			}
			if(!vMaps.empty())
			{
				s_vCatalog = std::move(vMaps);
				s_NextCatalogRequest = Now + 60 * 60 * time_freq();
			}
		}
		if(pCatalog)
			json_value_free(pCatalog);
		s_pCatalogRequest.reset();
	}
	struct SProgressCount
	{
		int m_Total = 0;
		int m_DDNet = 0;
		int m_Reiv = 0;
	};
	static std::array<SProgressCount, std::size(apTypes)> s_aProgress;
	static int64_t s_NextProgress = 0;
	static std::string s_ProgressPlayer;
	if(Now >= s_NextProgress || s_ProgressPlayer != pName)
	{
		s_ProgressPlayer = pName;
		s_NextProgress = Now + time_freq();
		s_aProgress = {};
		for(const auto &Map : s_vCatalog)
		{
			auto &Count = s_aProgress[Map.m_Type];
			++Count.m_Total;
			Count.m_DDNet += FinishedDDNet(Map.m_Name.Name());
			Count.m_Reiv += FinishedReiv(Map);
		}
	}
	const auto DrawMapProgress = [&](CUIRect Progress) {
		ProfileSurface(Progress, 0.36f, ReivStyle::RADIUS);
		Progress.Margin(CardPadding, &Progress);
		Progress.HSplitTop(19.0f, &Row, &Progress);
		ProfileLabel(Row, Localize("Map progress"), 11.0f);
		Progress.HSplitTop(4.0f, nullptr, &Progress);
		CUIRect ProgressLeft, ProgressRight;
		Progress.VSplitMid(&ProgressLeft, &ProgressRight, 8.0f);
		static UiAnimation::CFloat s_aMapProgress[std::size(apTypes)];
		const auto AnimationTime = time_get_nanoseconds();
		const float LineHeight = Progress.h / 6.0f;
		for(size_t Category = 0; Category < std::size(apTypes); ++Category)
		{
			CUIRect &Column = Category < 6 ? ProgressLeft : ProgressRight;
			CUIRect Cell, Bar, Name, CountText;
			Column.HSplitTop(LineHeight, &Cell, &Column);
			Cell.HSplitBottom(8.0f, &Cell, &Bar);
			Cell.VSplitRight(45.0f, &Name, &CountText);
			ProfileLabel(Name, apTypes[Category], 8.5f);
			const auto &Count = s_aProgress[Category];
			const int Finished = ShowReiv ? Count.m_Reiv : Count.m_DDNet;
			if(!Count.m_Total)
				str_copy(aValue, "— / —");
			else if(!ShowReiv && !NickStatsAvailable)
				str_format(aValue, sizeof(aValue), "— / %d", Count.m_Total);
			else
				str_format(aValue, sizeof(aValue), "%d / %d", Finished, Count.m_Total);
			Ui()->DoLabel(&CountText, aValue, 8.0f, TEXTALIGN_MR, Muted);
			Bar.HMargin(1.5f, &Bar);
			Bar.Draw(ColorRGBA(0.24f, 0.24f, 0.30f, 0.9f), IGraphics::CORNER_ALL, 1.5f);
			const float Fraction = Count.m_Total > 0 ? std::clamp(static_cast<float>(Finished) / Count.m_Total, 0.0f, 1.0f) : 0.0f;
			const float Animated = s_aMapProgress[Category].Update(AnimationTime, Fraction, UiAnimation::PROGRESS);
			const ColorRGBA aCategoryColors[] = {ReivStyle::MINT, ReivStyle::BLUE, ReivStyle::VIOLET,
				{0.93f, 0.40f, 0.50f}, {0.96f, 0.65f, 0.28f}, {0.72f, 0.82f, 0.36f},
				{0.38f, 0.76f, 0.95f}, {0.79f, 0.58f, 0.42f}, {0.68f, 0.58f, 0.96f},
				{0.94f, 0.58f, 0.80f}, {0.40f, 0.86f, 0.70f}};
			if(Animated > 0.0f)
			{
				Bar.w *= std::clamp(Animated, 0.0f, 1.0f);
				const float Radius = std::min(1.5f, Bar.w * 0.5f);
				const auto Color = aCategoryColors[Category];
				const ColorRGBA Light(mix(Color.r, 1.0f, 0.24f), mix(Color.g, 1.0f, 0.24f), mix(Color.b, 1.0f, 0.24f));
				Graphics()->DrawRect4(Bar.x, Bar.y, Bar.w, Bar.h, Color, Light, Color, Light, IGraphics::CORNER_ALL, Radius);
			}
		}
	};

	const char *apTabs[] = {Localize("Profile overview"), Localize("Statistics"), Localize("Account"), Localize("Pet")};
	const char *apTabIcons[] = {"\uF015", "\uF080", "\uF007", "\uF1B0"};
	if(!Modern)
	{
		for(int Page = 0; Page < TabCount; ++Page)
		{
			SidebarTabs.HSplitTop(TabHeight, &Row, &SidebarTabs);
			if(Page + 1 < TabCount)
				SidebarTabs.HSplitTop(TabGap, nullptr, &SidebarTabs);
			auto &Id = s_aTabs[Page];
			const bool Active = s_Page == Page;
			const CUIRect Visual = Ui()->AnimatedButton(&Id, Row);
			ReivStyle::DrawProfileButton(Visual, Active, Ui()->ButtonHover(&Id), 5.0f);
			CUIRect Icon, Caption;
			Visual.VSplitLeft(34.0f * LayoutScale, &Icon, &Caption);
			Caption.VSplitRight(8.0f * LayoutScale, &Caption, nullptr);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Ui()->DoLabel(&Icon, apTabIcons[Page], 15.0f * LayoutScale, TEXTALIGN_MC);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			ProfileLabel(Caption, apTabs[Page], 16.0f * LayoutScale, !Active);
			if(Ui()->DoButtonLogic(&Id, 0, &Row, BUTTONFLAG_LEFT))
			{
				s_Page = Page;
				s_Password.Clear();
				s_ConfirmImport = false;
			}
		}
	}
	Details = Body;
	const std::string Missing = Localize("Unavailable");
	if(Modern && s_Page == 0)
	{
		const auto Label = [&](CUIRect Rect, const char *pText, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
			SLabelProperties Props;
			Props.SetColor(Color.WithAlpha(ProfileOpacity));
			Props.m_MaxWidth = Rect.w;
			Props.m_EllipsisAtEnd = true;
			Ui()->DoLabel(&Rect, pText, Size, Align, Props);
		};
		const auto Rule = [](CUIRect Rect) {
			Rect.h = 0.6f;
			Rect.Draw(ColorRGBA(1, 1, 1, 0.08f), 0, 0.0f);
		};
		CUIRect Summary;
		Details.HSplitTop(Details.h * 0.24f, &Summary, &Details);
		const char *apLabels[] = {Localize("DDNet points"), Localize("Completed maps"), Localize("Time played"), Localize("Current streak"), Localize("Best streak")};
		const char *apSymbols[] = {"\uF091", "\uF024", "\uF017", "\uF06D", "\uF521"};
		const auto Days = [](uint64_t Value) {
			char aDays[48];
			str_format(aDays, sizeof(aDays), Localize("%llu days"), static_cast<unsigned long long>(Value));
			return std::string(aDays);
		};
		const std::string aValues[] = {
			Points >= 0 ? std::to_string(Points) : Missing,
			ShowReiv ? std::to_string(CompletedReiv()) : NickStatsAvailable ? std::to_string(pDDNet->FinishedMapCount()) :
											  Missing,
			ShowReiv ? FormatTime(ReivSeconds) : s_DDStats.m_Seconds >= 0 ? FormatTime(s_DDStats.m_Seconds) :
											Missing,
			ShowReiv ? Days(Profile.ActiveStreak()) : Missing,
			ShowReiv ? Days(Profile.BestActiveStreak()) : Missing};
		const float Width = Summary.w / 5;
		for(int i = 0; i < 5; ++i)
		{
			CUIRect Cell, Symbol, Caption;
			Summary.VSplitLeft(Width, &Cell, &Summary);
			Cell.HMargin((Cell.h - 48.0f) / 2, &Cell);
			if(i)
			{
				CUIRect Border = Cell;
				Border.w = 0.6f;
				Border.Draw(ColorRGBA(1, 1, 1, 0.08f), 0, 0.0f);
			}
			Cell.VMargin(8.0f, &Cell);
			Cell.HSplitTop(19.0f, &Caption, &Cell);
			Caption.VSplitLeft(20.0f, &Symbol, &Caption);
			const ColorRGBA Accent = i == 4 ? ColorRGBA(0xffcc77) : Bay::Accent;
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Label(Symbol, apSymbols[i], 13.0f, Accent);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Label(Caption, apLabels[i], 11.5f, ReivStyle::MUTED);
			Label(Cell, aValues[i].c_str(), aValues[i] == Missing ? 12.0f : 19.0f, aValues[i] == Missing ? ReivStyle::MUTED : i >= 3 ? Accent :
																		   ReivStyle::TEXT);
		}
		Rule(Details);
		Details.HSplitTop(10.0f, nullptr, &Details);
		Details.HSplitTop(28.0f, &Row, &Details);
		Label(Row, Localize("About me"), 17.0f, Bay::Accent);
		Details.HSplitTop(36.0f, &Row, &Details);
		const auto Bio = ShowReiv ? Sync.ProfileBio(false) : Missing;
		Ui()->ClipEnable(&Row);
		TextRender()->TextColor(ReivStyle::MUTED);
		TextRender()->Text(Row.x, Row.y + 3, 13.0f, Bio.empty() ? "—" : Bio.c_str(), Row.w);
		TextRender()->TextColor(ReivStyle::TEXT);
		Ui()->ClipDisable();
		Details.HSplitTop(36.0f, &Row, &Details);
		Label(Row, Localize("Recent finishes"), 17.0f, Bay::Accent);
		static CButtonContainer s_Maps;
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Label(Row, "\uF061", 14.0f, Bay::Accent, TEXTALIGN_MR);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		if(Ui()->DoButtonLogic(&s_Maps, 0, &Row, BUTTONFLAG_LEFT))
			s_Page = 4;
		const float Height = Details.h / 3;
		if(!ShowReiv)
		{
			Rule(Details);
			Details.HSplitTop(Height, &Row, nullptr);
			ProfileLabel(Row, Missing.c_str(), 13.0f, true);
			DrawOverlays();
			return;
		}
		if(!Profile.PointAward(0))
		{
			Details.HSplitTop(Height, &Row, nullptr);
			ProfileLabel(Row, Localize("No recent finishes"), 13.0f, true);
		}
		for(size_t i = 0; i < 3; ++i)
		{
			const auto *pFinish = Profile.PointAward(i);
			if(!pFinish)
				break;
			Rule(Details);
			Details.HSplitTop(Height, &Row, &Details);
			CUIRect Icon, Date, Score;
			Row.VSplitLeft(40.0f, &Icon, &Row);
			Row.VSplitRight(100.0f, &Row, &Date);
			Row.VSplitRight(100.0f, &Row, &Score);
			const auto Map = std::find_if(s_vCatalog.begin(), s_vCatalog.end(), [&](const auto &Item) { return str_comp(Item.m_Name.Name(), pFinish->m_aMap) == 0; });
			const ColorRGBA Tint = Map == s_vCatalog.end() ? Bay::Accent : aModeColors[Map->m_Type % std::size(aModeColors)];
			Icon.HMargin((Icon.h - 28.0f) / 2, &Icon);
			Icon.w = 28;
			Icon.Draw(Tint.WithAlpha(0.16f), IGraphics::CORNER_ALL, Bay::Small);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Label(Icon, "\uF279", 14.0f, Tint, TEXTALIGN_MC);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			if(Map != s_vCatalog.end())
			{
				CUIRect Mode;
				Row.HSplitMid(&Row, &Mode);
				char aMode[64];
				str_format(aMode, sizeof(aMode), "%s · %d/5", apTypes[Map->m_Type], Map->m_Stars);
				ProfileLabel(Mode, aMode, 11, true);
			}
			ProfileLabel(Row, pFinish->m_aMap, 13);
			char aDate[32], aPoints[32];
			str_timestamp_ex(static_cast<time_t>(pFinish->m_At), aDate, sizeof(aDate), "%d.%m.%Y");
			str_format(aPoints, sizeof(aPoints), "+%d %s", pFinish->m_ReivPoints ? pFinish->m_ReivPoints : pFinish->m_DDNetPoints, pFinish->m_ReivPoints ? "REIV" : "DDNet");
			Label(Score, aPoints, 12, ReivStyle::TEXT, TEXTALIGN_MR);
			Label(Date, aDate, 11, ReivStyle::MUTED, TEXTALIGN_MR);
		}
		DrawOverlays();
		return;
	}
	if(Modern && s_Page == 4)
	{
		DrawMapProgress(Details);
		DrawOverlays();
		return;
	}
	if(Modern && s_Page == 5)
	{
		static CScrollRegion s_Honors;
		if(vAllBadges.empty())
			ProfileLabel(Details, Localize("No achievements yet"), 14, true);
		s_Honors.Begin(&Details);
		for(const auto &Badge : vAllBadges)
		{
			Details.HSplitTop(44.0f, &Row, &Details);
			if(!s_Honors.AddRect(Row))
				continue;
			CUIRect Icon;
			Row.VSplitLeft(40.0f, &Icon, &Row);
			Icon.Margin(6.0f, &Icon);
			DrawBadge(Badge, Icon);
			ProfileLabel(Row, Badge.m_Label.c_str(), 14);
		}
		s_Honors.End();
		DrawOverlays();
		return;
	}
	if(s_Page == 0)
	{
		DrawOverview();
		DrawOverlays();
		return;
	}
	if(pFriend && s_Page != 1)
	{
		Ui()->DoLabel(&Details, "—", 13.0f, TEXTALIGN_MC);
		DrawOverlays();
		return;
	}

	if(s_Page == 3)
	{
		RenderPetSettings(Details);
		DrawOverlays();
		return;
	}
	if(Modern && s_Page == 1)
	{
		using LP = CLocalProfile;
		const int Selected = s_Report;
		const bool Overview = Selected == 0;
		const auto Mode = Overview ? LP::OTHER : aModes[Selected - 1];
		const bool CombatMode = !Overview && (Mode == LP::FNG || Mode == LP::BLOCK || Mode == LP::PVP);
		const bool PointsMode = Mode == LP::DDRACE;
		const bool TimeMode = !CombatMode && !PointsMode;
		const auto Text = [&](CUIRect Box, const std::string &Value, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
			SLabelProperties Style;
			Style.SetColor(Color.WithAlpha(ProfileOpacity));
			Style.m_MaxWidth = Box.w;
			Style.m_EllipsisAtEnd = true;
			Ui()->DoLabel(&Box, Value.c_str(), Size, Align, Style);
		};
		const auto Duration = [](uint64_t Seconds) -> std::string {
			char aTime[64];
			if(Seconds > 0 && Seconds < 60)
				return Localize("< 1 min");
			if(Seconds >= 3600 && (Seconds / 60) % 60 == 0)
				str_format(aTime, sizeof(aTime), Localize("%d h"), (int)(Seconds / 3600));
			else if(Seconds >= 3600)
				str_format(aTime, sizeof(aTime), Localize("%d h %d min"), (int)(Seconds / 3600), (int)(Seconds / 60 % 60));
			else
				str_format(aTime, sizeof(aTime), Localize("%d min"), (int)(Seconds / 60));
			return aTime;
		};
		const auto Rule = [](CUIRect Box) {
			Box.h = 0.6f;
			Box.Draw(ColorRGBA(1, 1, 1, 0.09f), 0, 0.0f);
		};
		static CScrollRegion s_aReports[2][LP::NUM_MODES + 1];
		auto &Scroll = s_aReports[ShowReiv][Selected];
		CScrollRegionParams Params;
		Params.m_ScrollbarThickness = 10.0f;
		Params.m_ScrollbarMargin = 3.0f;
		Params.m_SliderColor = Bay::Accent.WithAlpha(0.85f);
		Params.m_SliderColorHover = Bay::Accent;
		Params.m_SliderColorGrabbed = Bay::Accent;
		Scroll.Begin(&Details, &Params);
		Details.VSplitRight(8 + (Scroll.ScrollbarShown() ? 0 : Params.m_ScrollbarThickness), &Details, nullptr);
		const auto Take = [&](float Height) {
			CUIRect Rect;
			Details.HSplitTop(Height, &Rect, &Details);
			Scroll.AddRect(Rect);
			return Rect;
		};
		const auto HeadingRow = [&](const char *pTitle, const std::string &Note = "") {
			auto Rect = Take(39);
			Rule(Rect);
			Rect.HSplitTop(6, nullptr, &Rect);
			Text(Rect, pTitle, 16, Bay::Accent);
			if(!Note.empty())
				Text(Rect, Note, 11, ReivStyle::MUTED, TEXTALIGN_MR);
		};
		const auto Field = [&](CUIRect Rect, const char *pCaption, const std::string &Value, const char *pIcon) {
			Rule(Rect);
			CUIRect Icon, Key, Data;
			Rect.VSplitLeft(23, &Icon, &Rect);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Text(Icon, pIcon, 12, Bay::Accent, TEXTALIGN_MC);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Rect.VSplitLeft(Rect.w * 0.59f, &Key, &Data);
			Text(Key, pCaption, 12.5f, ReivStyle::TEXT);
			Text(Data, Value.empty() || Value == "—" ? Missing : Value, 12.5f, ReivStyle::TEXT, TEXTALIGN_MR);
		};
		const auto Pair = [&](const char *pLeft, const std::string &A, const char *pIcon, const char *pRight, const std::string &B, const char *pIcon2) {
			CUIRect Left, Right;
			Take(36).VSplitMid(&Left, &Right, 24);
			Field(Left, pLeft, A, pIcon);
			Field(Right, pRight, B, pIcon2);
		};
		const auto Summary = [&](CUIRect Rect, const char *pCaption, const std::string &Value, bool Primary = false) {
			CUIRect Caption;
			Rect.HSplitTop(24, &Caption, &Rect);
			Text(Caption, pCaption, Primary ? 15 : 12, Primary ? Bay::Accent : ReivStyle::MUTED);
			Text(Rect, ShowReiv ? Value : Missing, ShowReiv ? (Primary ? 24 : 20) : 13, ShowReiv ? ReivStyle::TEXT : ReivStyle::MUTED);
		};
		const int64_t Today = LP::CalendarDay(time_timestamp());
		const auto Date = [](int64_t Day, bool Full) {
			using namespace std::chrono;
			const year_month_day DateValue{sys_days{days{static_cast<int>(Day)}}};
			const unsigned Number = static_cast<unsigned>(DateValue.day());
			if(!Full)
				return std::to_string(Number);
			char aText[24];
			str_format(aText, sizeof(aText), "%02u.%02u", Number, static_cast<unsigned>(DateValue.month()));
			return std::string(aText);
		};
		const auto Seconds = Playtime(Mode);
		const auto Time = HaveModes ? Duration(Seconds) : std::string("—");
		{
			const auto Value = [&](uint64_t Amount) -> std::string {
				return TimeMode ? Duration(Amount) : (PointsMode ? "+" : "") + std::to_string(Amount);
			};
			std::array<uint64_t, LP::HISTORY_DAYS> aDays{};
			for(int i = 0; ShowReiv && i < LP::HISTORY_DAYS; ++i)
			{
				const auto &Day = Profile.History(Today - i);
				if(Overview)
				{
					for(auto Seconds : Day.m_aSeconds)
						aDays[i] += Seconds;
				}
				else
					aDays[i] = TimeMode ? Day.m_aSeconds[Mode] : PointsMode ? Day.m_Points :
												  Day.m_aKills[Mode];
			}
			// The older profile format retained a limited list of awards, but no daily counters.
			if(ShowReiv && PointsMode && !Profile.HistoryStart())
			{
				for(size_t i = 0; const auto *pEntry = Profile.PointAward(i); ++i)
				{
					const auto Day = LP::CalendarDay(pEntry->m_At);
					if(Day <= Today && Today - Day < LP::HISTORY_DAYS)
						aDays[Today - Day] += pEntry->m_ReivPoints;
				}
			}
			const auto Sum = [&](int Count) {
				uint64_t Total = 0;
				for(int i = 0; i < Count; ++i)
					Total += aDays[i];
				return Total;
			};
			const auto Peak = std::max_element(aDays.begin(), aDays.begin() + 14);
			const int Best = (int)(Peak - aDays.begin());
			const int Recorded = ShowReiv && Profile.HistoryStart() ? (int)std::clamp<int64_t>(Today - Profile.HistoryStart() + 1, 0, 30) : 0;
			const auto BestText = *Peak ? Date(Today - Best, true) + " · " + Value(*Peak) : "—";
			Rule(Details);
			Take(7);
			auto Top = Take(58);
			CUIRect First, Second, Third;
			Top.VSplitLeft(Top.w * (TimeMode ? 0.37f : 0.32f), &First, &Top);
			const char *pTitle = Overview ? Localize("Time played in 2 weeks") : PointsMode ? Localize("Points in 2 weeks") :
										     CombatMode         ? Localize("Kills in 2 weeks") :
										     Mode == LP::GORES  ? Localize("Gores in 2 weeks") :
													  Localize("Other modes in 2 weeks");
			Summary(First, pTitle, Value(Sum(14)), true);
			if(TimeMode)
			{
				Top.VSplitLeft(Top.w * 0.46f, &Second, &Third);
				Summary(Second, Localize("Daily average"), Duration((Sum(14) + 7) / 14));
				Summary(Third, Localize("Most active day"), BestText);
			}
			else
			{
				Top.VSplitLeft(Top.w * 0.29f, &Second, &Top);
				Top.VSplitLeft(Top.w * 0.44f, &Third, &Top);
				Summary(Second, Localize("Today"), Value(aDays[0]));
				Summary(Third, Localize("Last 7 days"), Value(Sum(7)));
				Summary(Top, PointsMode ? Localize("Last 30 days") : Localize("Best day"), PointsMode ? Value(Sum(30)) : BestText);
			}
			Take(10);
			auto Chart = Take(104);
			CUIRect Dates;
			Chart.HSplitBottom(22, &Chart, &Dates);
			for(int i = 0; i <= 3; ++i)
			{
				auto Line = Chart;
				Line.y += i * Chart.h / 3;
				Rule(Line);
			}
			std::string Hint;
			for(int i = 0; i < 14; ++i)
			{
				const int Ago = 13 - i;
				auto Bar = Chart;
				Bar.w /= 14;
				Bar.x += i * Bar.w;
				const bool Known = Ago < Recorded || aDays[Ago] > 0;
				const bool Hover = Ui()->MouseHovered(&Bar);
				if(Hover)
					Hint = Date(Today - Ago, true) + " · " + (Known ? Value(aDays[Ago]) : Localize("No data"));
				Text({Bar.x, Dates.y, Bar.w, Dates.h}, Date(Today - Ago, false), 10, Hover ? Bay::Accent : ReivStyle::MUTED, TEXTALIGN_MC);
				Bar.VMargin(Bar.w * 0.21f, &Bar);
				const float Height = aDays[Ago] ? std::max(3.0f, Bar.h * aDays[Ago] / *Peak) : 2.0f;
				Bar.y += Bar.h - Height;
				Bar.h = Height;
				if(aDays[Ago])
					ReivStyle::DrawVerticalGradient(Graphics(), Bar, ProfileOpacity, std::min(Bay::Small, Height / 2));
				else
					Bar.Draw(ReivStyle::MUTED.WithAlpha(Known ? 0.65f : 0.16f), IGraphics::CORNER_ALL, 1);
			}
			if(!ShowReiv)
				Hint = Missing;
			else if(Hint.empty() && Recorded < (PointsMode ? 30 : 14))
				Hint = Recorded ? std::string(Localize("Tracking since")) + " " + Date(Profile.HistoryStart(), true) : Localize("History starts when you play");
			Text(Take(17), Hint, 10, ReivStyle::MUTED, TEXTALIGN_MR);
		}
		if(!Overview)
		{
			HeadingRow(Localize("All time"));
			Pair(Localize("Time played"), Time, "\uF017", Localize("Playtime share"), ModeShare(Seconds), "\uF200");
		}
		if(Overview)
		{
			HeadingRow(Localize("Time by mode"), Localize("All time"));
			auto Panel = Take(228);
			CUIRect Ring, List;
			Panel.VSplitLeft(Panel.w * 0.39f, &Ring, &List);
			const float Radius = std::min(Ring.w, Ring.h) * 0.42f;
			const auto Center = Ring.Center();
			const ColorRGBA aColors[] = {Bay::Accent, ReivStyle::BLUE, ColorRGBA(0xB7A0EF), ColorRGBA(0xF9C774), ColorRGBA(0xEE8D99), ColorRGBA(0x738197)};
			float Start = -1.5707963f;
			static CButtonContainer s_aModes[LP::NUM_MODES];
			for(int i = 0; i < LP::NUM_MODES; ++i)
			{
				const auto Amount = Playtime(aModes[i]);
				const float Span = TotalModeSeconds ? 6.2831853f * Amount / TotalModeSeconds : (i ? 0.0f : 6.2831853f);
				// Feather both circular edges and the two ends in physical pixels.
				if(Span > 0.0f)
				{
					const auto Color = TotalModeSeconds ? aColors[i] : ReivStyle::MUTED.WithAlpha(0.22f);
					const float Feather = 1.35f * Ui()->PixelSize();
					const float Half = Feather * 0.5f;
					const float GapAngle = Span >= 6.28318f ? 0.0f : std::min(Span * 0.18f, 0.015f);
					const float Fade = GapAngle ? std::min(Feather / (Radius - 5.0f), Span * 0.25f) : 0.0f;
					const float A = Start + GapAngle + Fade * 0.5f;
					const float B = Start + Span - GapAngle - Fade * 0.5f;
					const int Steps = std::max(1, (int)std::ceil((B - A) * std::sqrt(Radius / Feather * 3.0f)));
					const float aRadii[] = {Radius + Half, Radius - Half, Radius - 10 + Half, Radius - 10 - Half};
					const auto Transparent = Color.WithAlpha(0);
					const auto DrawBand = [&](float From, float To, bool FadeIn, bool FadeOut) {
						const vec2 U(std::cos(From), std::sin(From)), V(std::cos(To), std::sin(To));
						for(int Band = 0; Band < 3; ++Band)
						{
							const float Outer = aRadii[Band], Inner = aRadii[Band + 1];
							Graphics()->SetColor4(Band && !FadeIn ? Color : Transparent, Band && !FadeOut ? Color : Transparent,
								Band != 2 && !FadeOut ? Color : Transparent, Band != 2 && !FadeIn ? Color : Transparent);
							const IGraphics::CFreeformItem Quad(Center + U * Outer, Center + V * Outer, Center + U * Inner, Center + V * Inner);
							Graphics()->QuadsDrawFreeform(&Quad, 1);
						}
					};
					Graphics()->TextureClear();
					Graphics()->QuadsBegin();
					if(Fade > 0)
						DrawBand(A - Fade, A, true, false);
					for(int k = 0; k < Steps; ++k)
						DrawBand(A + (B - A) * k / Steps, A + (B - A) * (k + 1) / Steps, false, false);
					if(Fade > 0)
						DrawBand(B, B + Fade, false, true);
					Graphics()->QuadsEnd();
				}
				Start += Span;
				CUIRect Line, Dot, Percent, HoursBox;
				List.HSplitTop(Panel.h / LP::NUM_MODES, &Line, &List);
				if(Ui()->DoButtonLogic(&s_aModes[i], 0, &Line, BUTTONFLAG_LEFT))
					s_Report = i + 1;
				Line.Draw(ColorRGBA(1, 1, 1, Ui()->ButtonHover(&s_aModes[i]) * 0.07f), IGraphics::CORNER_ALL, Bay::Small);
				Line.VSplitLeft(22, &Dot, &Line);
				Dot = {Dot.Center().x - 4, Dot.Center().y - 4, 8, 8};
				Dot.Draw(aColors[i], IGraphics::CORNER_ALL, 4);
				Line.VSplitRight(65, &Line, &Percent);
				Line.VSplitRight(Line.w * 0.43f, &Line, &HoursBox);
				Text(Line, apModes[i], 13, ReivStyle::TEXT);
				Text(HoursBox, HaveModes ? Duration(Amount) : "—", 13, ReivStyle::TEXT, TEXTALIGN_MR);
				Text(Percent, ModeShare(Amount), 11, ReivStyle::MUTED, TEXTALIGN_MR);
			}
			Text({Center.x - Radius + 12, Center.y - 21, Radius * 2 - 24, 27}, HaveModes ? Duration(TotalModeSeconds) : "—", 21, ReivStyle::TEXT, TEXTALIGN_MC);
			Text({Center.x - Radius + 10, Center.y + 6, Radius * 2 - 20, 18}, Localize("Total playtime"), 10, ReivStyle::MUTED, TEXTALIGN_MC);
			if(!ShowReiv)
				Pair(Localize("Daily average"), FormatTime(s_DDStats.m_Average), "\uF017", Localize("Points"), Points >= 0 ? std::to_string(Points) : "—", "\uF091");
		}
		else if(PointsMode)
		{
			static int64_t s_NextHardest = 0;
			static std::string s_Hardest;
			static bool s_HardestSource = false;
			if(Now >= s_NextHardest || ShowReiv != s_HardestSource)
			{
				s_HardestSource = ShowReiv;
				s_NextHardest = Now + time_freq();
				const SCatalogMap *pBest = nullptr;
				for(const auto &Map : s_vCatalog)
				{
					if((!pBest || Map.m_Points > pBest->m_Points || (Map.m_Points == pBest->m_Points && Map.m_Stars > pBest->m_Stars)) &&
						(ShowReiv ? FinishedReiv(Map) : FinishedDDNet(Map.m_Name.Name())))
						pBest = &Map;
				}
				s_Hardest = pBest ? std::string(pBest->m_Name.Name()) + " · " + apTypes[pBest->m_Type] + " " + std::to_string(pBest->m_Stars) : "—";
			}
			Field(Take(36), Localize("Hardest completed map"), s_Hardest, "\uF6FC");
			HeadingRow(Localize("Map progress"), Localize("Completed / total"));
			CUIRect Cells;
			for(size_t i = 0; i < std::size(apTypes); ++i)
			{
				if(i % 2 == 0)
					Cells = Take(32);
				CUIRect Left, Right, Name, Amount;
				Cells.VSplitMid(&Left, &Right, 28);
				auto Bar = i % 2 ? Right : Left;
				Bar.VSplitLeft(Bar.w * 0.27f, &Name, &Bar);
				Bar.VSplitRight(Bar.w * 0.34f, &Bar, &Amount);
				const auto &Count = s_aProgress[i];
				const int Done = ShowReiv ? Count.m_Reiv : Count.m_DDNet;
				Text(Name, apTypes[i], 12, ReivStyle::TEXT);
				Text(Amount, !Count.m_Total ? "—" : (!ShowReiv && !NickStatsAvailable ? "—" : std::to_string(Done)) + " / " + std::to_string(Count.m_Total), 11, ReivStyle::MUTED, TEXTALIGN_MR);
				Bar.HMargin((Bar.h - 5) / 2, &Bar);
				Bar.Draw(ReivStyle::MUTED.WithAlpha(0.2f), IGraphics::CORNER_ALL, 2.5f);
				if(Count.m_Total && Done)
				{
					Bar.w *= std::min(1.0f, (float)Done / Count.m_Total);
					ReivStyle::DrawGradient(Graphics(), Bar, ProfileOpacity, 2.5f);
				}
			}
		}
		else
		{
			std::string PvpLife;
			if(!ShowReiv && CombatMode)
			{
				Pair(Localize("Kills"), Missing, "\uF05B", Mode == LP::FNG ? Localize("Accuracy") : Localize("Kills per hour"), Missing, "\uF140");
				Pair(Localize("Deaths"), Missing, "\uF54C", Localize("Best Kill Streak"), Missing, "\uF06D");
				Pair("K/D", Missing, "\uF24E", Mode == LP::BLOCK ? Localize("Average lifetime") : Localize("Best Multi Kill"), Missing, "\uF0E7");
				if(Mode == LP::FNG)
				{
					HeadingRow(Localize("Spike kills"), Missing);
					HeadingRow(Localize("Laser"));
					Pair(Localize("Laser shots"), Missing, "\uF05B", Localize("Laser hits"), Missing, "\uF140");
					Pair(Localize("Kills per hour"), Missing, "\uF017", Localize("Average lifetime"), Missing, "\uF254");
				}
			}
			else if(CombatMode)
			{
				const auto &Combat = Profile.Combat(Mode);
				const auto Kills = Combat.m_Kills;
				char aRatio[32], aRate[32] = "—", aHit[32] = "—";
				str_format(aRatio, sizeof(aRatio), "%.2f", double(Kills) / std::max<uint64_t>(1, Combat.m_Deaths));
				if(Seconds)
					str_format(aRate, sizeof(aRate), "%.1f", Kills * 3600.0 / Seconds);
				if(Profile.LaserShots())
					str_format(aHit, sizeof(aHit), "%.1f%%", std::min(100.0, Profile.LaserHits() * 100.0 / Profile.LaserShots()));
				const bool Fng = Mode == LP::FNG;
				Pair(Localize("Kills"), std::to_string(Kills), "\uF05B", Fng ? Localize("Accuracy") : Localize("Kills per hour"), Fng ? aHit : aRate, "\uF140");
				Pair(Localize("Deaths"), std::to_string(Combat.m_Deaths), "\uF54C", Localize("Best Kill Streak"), std::to_string(Combat.m_BestStreak), "\uF06D");
				const auto Life = Combat.m_CompletedLives ? std::to_string(Combat.m_LifeSeconds / Combat.m_CompletedLives) + " " + Localize("sec") : "—";
				Pair("K/D", aRatio, "\uF24E", Mode == LP::BLOCK ? Localize("Average lifetime") : Localize("Best Multi Kill"), Mode == LP::BLOCK ? Life : std::to_string(Profile.BestMultiKill(Mode)), "\uF0E7");
				if(Fng)
				{
					const LP::ESpike aTypes[] = {LP::GREEN, LP::GOLD, LP::RED, LP::BLUE, LP::PURPLE, LP::NORMAL, LP::UNKNOWN};
					const char *apNames[] = {Localize("Green spikes"), Localize("Gold spikes"), Localize("Red spikes"), Localize("Blue spikes"), Localize("Purple spikes"), Localize("Normal spikes"), Localize("Unknown spikes")};
					const ColorRGBA aColors[] = {ColorRGBA(0x79E4AD), ColorRGBA(0xFFD070), ColorRGBA(0xFC8486), ColorRGBA(0x68B7FF), ColorRGBA(0xBF98FA), ColorRGBA(0xCCD5DF), ColorRGBA(0x828D9F)};
					uint64_t Total = 0;
					for(auto Type : aTypes)
						Total += Profile.FngSpikeKills(Type);
					HeadingRow(Localize("Spike kills"), std::to_string(Total));
					auto Track = Take(9);
					if(!Total)
						Track.Draw(ReivStyle::MUTED.WithAlpha(0.2f), IGraphics::CORNER_ALL, 4);
					Take(7);
					float X = Track.x;
					CUIRect Legend;
					for(int i = 0; i < LP::NUM_SPIKES; ++i)
					{
						const auto Amount = Profile.FngSpikeKills(aTypes[i]);
						if(Amount)
						{
							const float Width = Track.w * Amount / Total;
							CUIRect Segment{X, Track.y, std::max(0.5f, Width - 2), Track.h};
							Segment.Draw(aColors[i], IGraphics::CORNER_ALL, std::min(Segment.w / 2, 4.0f));
							X += Width;
						}
						if(i % 4 == 0)
							Legend = Take(26);
						CUIRect Cell, Icon, Number;
						Legend.VSplitLeft(Track.w / 4, &Cell, &Legend);
						Cell.VSplitRight(12, &Cell, nullptr);
						Cell.VSplitLeft(18, &Icon, &Cell);
						Cell.VSplitRight(Cell.w * 0.32f, &Cell, &Number);
						TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
						Text(Icon, "\uF6FC", 11, aColors[i]);
						TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
						Text(Cell, apNames[i], 10.5f, ReivStyle::TEXT);
						Text(Number, std::to_string(Amount), 11, ReivStyle::TEXT, TEXTALIGN_MR);
					}
					HeadingRow(Localize("Laser"));
					Pair(Localize("Laser shots"), std::to_string(Profile.LaserShots()), "\uF05B", Localize("Laser hits"), std::to_string(Profile.LaserHits()), "\uF140");
					Pair(Localize("Kills per hour"), aRate, "\uF017", Localize("Average lifetime"), Life, "\uF254");
				}
				else if(Mode == LP::PVP)
					PvpLife = Life;
			}
			if(ShowReiv)
			{
				if(Mode == LP::GORES)
				{
					Field(Take(39), Localize("Completed maps"), std::to_string(Profile.GoresFinishCount()), "\uF11E");
					Field(Take(39), Localize("Last completed map"), Profile.LastGoresMap(), "\uF279");
				}
				if(Mode == LP::PVP)
					Field(Take(36), Localize("Average lifetime"), PvpLife, "\uF254");
				Field(Take(39), Localize("Favorite server"), Profile.MostPlayedServer(Mode), "\uF233");
				if(Sync.HaveProfile())
					Field(Take(39), Localize("Average playtime per day"), FormatTime(Sync.DailyModeSeconds(Mode)), "\uF073");
			}
			else
			{
				if(Mode == LP::GORES)
				{
					Field(Take(39), Localize("Completed maps"), Missing, "\uF11E");
					Field(Take(39), Localize("Last completed map"), Missing, "\uF279");
				}
				if(Mode == LP::PVP)
					Field(Take(36), Localize("Average lifetime"), Missing, "\uF254");
				Field(Take(39), Localize("Favorite server"), Missing, "\uF233");
				Field(Take(39), Localize("Average playtime per day"), Missing, "\uF073");
			}
		}
		Scroll.End();
		DrawOverlays();
		return;
	}
	if(s_Page == 1)
	{
		static int s_Section = 0;
		static CButtonContainer s_aSections[std::size(aModes)];
		static CScrollRegion s_aStatsScroll[std::size(aModes)];
		CUIRect ModeNavigation, StatsLower;
		Details.HSplitTop(44.0f * LayoutScale, &ModeNavigation, &Details);
		Details.HSplitTop(Gap, nullptr, &Details);
		const float ModeGap = 7.0f * LayoutScale;
		const float ModeWidth = (ModeNavigation.w - (std::size(aModes) - 1) * ModeGap) / std::size(aModes);
		for(size_t Index = 0; Index < std::size(aModes); ++Index)
		{
			CUIRect Button;
			ModeNavigation.VSplitLeft(ModeWidth, &Button, &ModeNavigation);
			ModeNavigation.VSplitLeft(ModeGap, nullptr, &ModeNavigation);
			auto &Id = s_aSections[Index];
			const bool Active = s_Section == static_cast<int>(Index);
			const CUIRect Visual = Ui()->AnimatedButton(&Id, Button);
			ReivStyle::DrawProfileButton(Visual, Active, Ui()->ButtonHover(&Id), 5.0f);
			SLabelProperties Label;
			Label.SetColor(Active ? ReivStyle::TEXT : ReivStyle::MUTED);
			Label.m_MaxWidth = std::max(0.0f, Visual.w - 6.0f);
			Ui()->DoLabel(&Visual, apModes[Index], 16.0f * LayoutScale, TEXTALIGN_MC, Label);
			if(Ui()->DoButtonLogic(&Id, 0, &Button, BUTTONFLAG_LEFT))
				s_Section = static_cast<int>(Index);
		}
		auto &s_StatsScroll = s_aStatsScroll[s_Section];
		const bool ShowMapProgress = aModes[s_Section] == CLocalProfile::DDRACE;
		if(ShowMapProgress)
		{
			Details.HSplitTop(215.0f * LayoutScale, &Details, &StatsLower);
			StatsLower.HSplitTop(Gap, nullptr, &StatsLower);
		}
		CScrollRegionParams ScrollParams;
		ScrollParams.m_ScrollbarThickness = 12.0f;
		ScrollParams.m_ScrollbarMargin = 4.0f;
		ScrollParams.m_RailBgColor = ReivStyle::SURFACE.WithAlpha(0.75f);
		ScrollParams.m_SliderColor = ReivStyle::MUTED.WithAlpha(0.55f);
		ScrollParams.m_SliderColorHover = ReivStyle::BLUE.WithAlpha(0.78f);
		ScrollParams.m_SliderColorGrabbed = ReivStyle::MINT.WithAlpha(0.85f);
		s_StatsScroll.Begin(&Details, &ScrollParams);
		const auto Mode = aModes[s_Section];
		struct SCard
		{
			const char *m_pTitle;
			std::string m_Value, m_Note;
			bool m_Wide;
		};
		std::vector<SCard> vCards;
		const auto Add = [&](const char *pTitle, std::string Value, std::string Note = {}, bool Wide = false) {
			vCards.push_back({pTitle, std::move(Value), std::move(Note), Wide});
		};
		const auto Count = [&](const char *pTitle, uint64_t Value) { Add(pTitle, std::to_string(Value)); };
		const auto Section = [&](const char *pTitle) { Add(pTitle, {}, {}, true); };
		const uint64_t Seconds = Playtime(Mode);
		Add(Localize("Time played"), FormatTime((ShowReiv ? !pFriend || FriendStatsReady : s_DDStats.m_HaveModes) ? static_cast<double>(Seconds) : -1.0));
		Add(Localize("Playtime share"), ModeShare(Seconds));
		if(ShowReiv)
			Add(Localize("Average playtime per day"), FormatTime(pFriend ? (FriendStatsReady ? Sync.FriendDaily(Mode) : -1.0) : Sync.HaveProfile() ? Sync.DailyModeSeconds(Mode) :
																				 -1.0));
		if(Mode == CLocalProfile::DDRACE)
		{
			Add(Localize("Points"), pFriend && ShowReiv ? (pFriend->m_Points < 0 ? "—" : std::to_string(pFriend->m_Points)) : ShowReiv ? (Sync.PublicId()[0] ? (Sync.HaveProfile() ? std::to_string(Sync.Points()) : "—") : std::to_string(Profile.MapPoints())) :
																  Points >= 0      ? std::to_string(Points) :
																		     "—");
			const size_t TotalFinished = CompletedReiv();
			Add(Localize("Completed maps"), ShowReiv           ? std::to_string(TotalFinished) :
							NickStatsAvailable ? std::to_string(pFriend ? s_DDStats.m_FinishedMaps.size() : pDDNet->FinishedMapCount()) :
									     "—");
			int TodayPoints = 0;
			const auto Day = time_timestamp() / 86400;
			for(size_t Index = 0; const auto *pAward = pFriend ? nullptr : Profile.PointAward(Index); ++Index)
				if(pAward->m_At / 86400 == Day)
					TodayPoints += ShowReiv ? pAward->m_ReivPoints : pAward->m_DDNetPoints;
			if(!pFriend)
				Count(Localize("Points earned today"), TodayPoints);
			const SCatalogMap *pHardest = nullptr;
			for(const auto &Map : s_vCatalog)
			{
				const bool Finished = ShowReiv ? (FinishedReiv(Map)) :
								 FinishedDDNet(Map.m_Name.Name());
				if(Finished && (!pHardest || Map.m_Points > pHardest->m_Points))
					pHardest = &Map;
			}
			char aDifficulty[64]{};
			if(pHardest)
			{
				const char *pCategory = apTypes[pHardest->m_Type];
				if(pHardest->m_Stars > 0)
					str_format(aDifficulty, sizeof(aDifficulty), "%s  %d ★", pCategory, pHardest->m_Stars);
				else
					str_copy(aDifficulty, pCategory);
			}
			Add(Localize("Hardest completed map"), pHardest ? pHardest->m_Name.Name() : "—", aDifficulty);
		}
		else if(!ShowReiv || (pFriend && !FriendStatsReady))
		{
			// The shared view only shows statistics available for this profile.
		}
		else if(Mode == CLocalProfile::GORES)
		{
			Count(Localize(pFriend ? "Race finishes" : "Completed maps"), pFriend ? Sync.FriendMode(Mode).m_Finishes : Profile.GoresFinishCount());
			if(!pFriend)
				Add(Localize("Last completed map"), Profile.LastGoresMap()[0] ? Profile.LastGoresMap() : Profile.GoresFinishCount() ? "—" :
																		      Localize("No completed maps"),
					{}, true);
		}
		else if(Mode == CLocalProfile::OTHER)
			Add(Localize("Favorite server"), pFriend ? RemoteServer(Sync.FriendMode(Mode).m_FavoriteServer) : ServerName(Profile.MostPlayedServer(Mode)));
		else
		{
			const auto &Combat = Profile.Combat(Mode);
			const auto &Remote = Sync.FriendMode(Mode);
			const uint64_t Kills = pFriend ? Remote.m_Kills : Combat.m_Kills;
			const uint64_t Deaths = pFriend ? Remote.m_Deaths : Combat.m_Deaths;
			const uint64_t Lives = pFriend ? Remote.m_Lives : Combat.m_CompletedLives;
			const uint64_t LifeSeconds = pFriend ? Remote.m_LifeSeconds : Combat.m_LifeSeconds;
			char aKd[32], aLife[32] = "—";
			str_format(aKd, sizeof(aKd), "%.2f", Deaths ? static_cast<double>(Kills) / Deaths : static_cast<double>(Kills));
			Section(Localize("Combat"));
			Add("K/D", aKd);
			Count(Localize("Kills"), Kills);
			Count(Localize("Deaths"), Deaths);
			Count(Localize("Best Kill Streak"), pFriend ? Remote.m_BestStreak : Combat.m_BestStreak);
			if(Mode != CLocalProfile::BLOCK)
				Count(Localize("Best Multi Kill"), pFriend ? Remote.m_Multi : Profile.BestMultiKill(Mode));
			if(Lives)
				str_time(100 * (LifeSeconds / Lives), ETimeFormat::HOURS, aLife, sizeof(aLife));
			if(Mode != CLocalProfile::PVP)
				Add(Localize("Average lifetime"), aLife);
			if(Seconds > 0)
			{
				char aKillsPerHour[32];
				str_format(aKillsPerHour, sizeof(aKillsPerHour), "%.1f", 3600.0 * Kills / Seconds);
				Add(Localize("Kills per hour"), aKillsPerHour);
			}
			if(Mode == CLocalProfile::FNG)
			{
				const uint64_t Shots = pFriend ? Remote.m_Shots : Profile.LaserShots();
				const uint64_t Hits = pFriend ? Remote.m_Hits : Profile.LaserHits();
				char aAccuracy[32] = "—";
				if(Shots)
					str_format(aAccuracy, sizeof(aAccuracy), "%.1f%%", std::min(1.0, static_cast<double>(Hits) / Shots) * 100.0);
				Section(Localize("Laser"));
				Add(Localize("Accuracy"), aAccuracy);
				Count(Localize("Laser hits"), Hits);
				Count(Localize("Laser shots"), Shots);
			}
			if(Mode == CLocalProfile::PVP)
				Add(Localize("Average lifetime"), aLife);
			Add(Localize("Favorite server"), pFriend ? RemoteServer(Sync.FriendMode(Mode).m_FavoriteServer) : ServerName(Profile.MostPlayedServer(Mode)), {}, true);
			if(Mode == CLocalProfile::FNG)
			{
				Section(Localize("Spike kills"));
				Count(Localize("Green spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::GREEN] : Profile.FngSpikeKills(CLocalProfile::GREEN));
				Count(Localize("Gold spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::GOLD] : Profile.FngSpikeKills(CLocalProfile::GOLD));
				Count(Localize("Red spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::RED] : Profile.FngSpikeKills(CLocalProfile::RED));
				Count(Localize("Blue spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::BLUE] : Profile.FngSpikeKills(CLocalProfile::BLUE));
				Count(Localize("Purple spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::PURPLE] : Profile.FngSpikeKills(CLocalProfile::PURPLE));
				Count(Localize("Normal spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::NORMAL] : Profile.FngSpikeKills(CLocalProfile::NORMAL));
				Count(Localize("Unknown spike kills"), pFriend ? Remote.m_aSpikes[CLocalProfile::UNKNOWN] : Profile.FngSpikeKills(CLocalProfile::UNKNOWN));
			}
		}
		for(size_t Index = 0; Index < vCards.size();)
		{
			if(vCards[Index].m_Wide && vCards[Index].m_Value.empty())
			{
				Details.HSplitTop(20.0f, &Row, &Details);
				if(s_StatsScroll.AddRect(Row))
				{
					Row.VMargin(5.0f, &Row);
					ProfileLabel(Row, vCards[Index].m_pTitle, 10.0f);
				}
				++Index;
				continue;
			}
			Details.HSplitTop(94.0f * LayoutScale, &Row, &Details);
			const bool Visible = s_StatsScroll.AddRect(Row);
			const bool Wide = vCards[Index].m_Wide;
			const float Width = Row.w / (Wide ? 1.0f : 3.0f);
			for(int Column = 0; Column < (Wide ? 1 : 3) && Index < vCards.size() && (Column == 0 || !vCards[Index].m_Wide); ++Column, ++Index)
			{
				const auto &Card = vCards[Index];
				if(!Visible)
					continue;
				CUIRect Cell, Caption, Note;
				Row.VSplitLeft(Width, &Cell, &Row);
				Cell.Margin(4.0f * LayoutScale, &Cell);
				ProfileSurface(Cell, 0.52f, ReivStyle::RADIUS);
				Cell.VMargin(16.0f * LayoutScale, &Cell);
				Cell.HMargin(8.0f * LayoutScale, &Cell);
				Cell.HSplitTop(19.0f * LayoutScale, &Caption, &Cell);
				if(!Card.m_Note.empty())
					Cell.HSplitBottom(16.0f * LayoutScale, &Cell, &Note);
				ProfileLabel(Caption, Card.m_pTitle, 15.0f * LayoutScale, true);
				ProfileLabel(Cell, Card.m_Value.c_str(), 23.0f * LayoutScale);
				if(!Card.m_Note.empty())
					ProfileLabel(Note, Card.m_Note.c_str(), 13.0f * LayoutScale, true);
			}
		}
		s_StatsScroll.End();
		if(ShowMapProgress && Mode == CLocalProfile::DDRACE)
			DrawMapProgress(StatsLower);
		if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			SetShowStart(true);
		DrawOverlays();
		return;
	}
	static CButtonContainer s_ReivSync, s_SteamLink, s_DiscordLink, s_TelegramLink, s_GuestProfile;
	static CScrollRegion s_AccountScroll;
	ProfileSurface(Details, 0.78f);
	Details.Margin(std::max(10.0f, Gap), &Details);
	s_AccountScroll.Begin(&Details);
	Details.HSplitTop(28.0f, &Row, &Details);
	if(s_AccountScroll.AddRect(Row))
		ProfileLabel(Row, Localize("Linked accounts"), 17.0f);
	Details.HSplitTop(42.0f, &Row, &Details);
	if(s_AccountScroll.AddRect(Row))
	{
		CUIRect Steam, Discord, Telegram;
		const float ButtonWidth = (Row.w - 16.0f) / 3.0f;
		Row.VSplitLeft(ButtonWidth, &Steam, &Row);
		Row.VSplitLeft(8.0f, nullptr, &Row);
		Row.VSplitLeft(ButtonWidth, &Discord, &Telegram);
		Telegram.VSplitLeft(8.0f, nullptr, &Telegram);
		const bool Ready = !Sync.ProviderFlowBusy();
		if(DoReivProviderButton(s_SteamLink, Steam, ELoginProvider::STEAM, "Steam", Ready && !Sync.SteamLinked(), Sync.SteamLinked()))
			Sync.RequestSteamLogin(true);
		if(DoReivProviderButton(s_DiscordLink, Discord, ELoginProvider::DISCORD, "Discord", Ready && !Sync.DiscordLinked(), Sync.DiscordLinked()))
			Sync.RequestDiscordLink();
		DoReivProviderButton(s_TelegramLink, Telegram, ELoginProvider::TELEGRAM, "Telegram", false);
	}
	Details.HSplitTop(7.0f, nullptr, &Details);
	Details.HSplitTop(30.0f, &Row, &Details);
	if(s_AccountScroll.AddRect(Row))
	{
		CUIRect SyncButton;
		Row.VSplitRight(std::min(176.0f, Row.w * 0.48f), &Row, &SyncButton);
		ProfileLabel(Row, Localize(Sync.Status()), 12.0f, true);
		if(DoButton_Menu(&s_ReivSync, Localize("Synchronize now"), 0, &SyncButton))
			Sync.SynchronizeNow();
	}
	Details.HSplitTop(19.0f, nullptr, &Details);
	if(EditProfile)
	{
		static CButtonContainer s_SaveBio;
		Details.HSplitTop(20.0f, &Row, &Details);
		if(s_AccountScroll.AddRect(Row))
			ProfileLabel(Row, Localize("About me"), 11.0f);
		Details.HSplitTop(30.0f, &Row, &Details);
		if(s_AccountScroll.AddRect(Row))
		{
			CUIRect Save;
			Row.VSplitRight(64.0f, &Row, &Save);
			Row.VSplitRight(4.0f, &Row, nullptr);
			const float TextWidth = std::min(BioContent.w, Row.w);
			Row.w = TextWidth;
			s_Bio.SetMultilineValidator([this, TextWidth](const std::string &Candidate) {
				size_t Bytes, Characters;
				str_utf8_stats(Candidate.c_str(), Candidate.size() + 1, 121, &Bytes, &Characters);
				if(Characters > 120 || std::count(Candidate.begin(), Candidate.end(), '\n') > 1 || Candidate.find('\r') != std::string::npos)
					return false;
				const std::string Measured = Candidate.ends_with('\n') ? Candidate + "x" : Candidate;
				int Lines = 0;
				STextSizeProperties SizeProperties;
				SizeProperties.m_pLineCount = &Lines;
				TextRender()->TextWidth(10.0f, Measured.c_str(), -1, TextWidth, 0, SizeProperties);
				return Lines <= 2;
			});
			Ui()->DoEditBox(&s_Bio, &Row, 10.0f);
			if(DoButton_Menu(&s_SaveBio, Localize("Save"), 0, &Save))
				Sync.SaveProfileBio(s_Bio.GetString());
		}
		auto vLayout = vAllBadges;
		static CButtonContainer s_aaBadgeButtons[32][3];
		for(size_t Index = 0; Index < std::min(vLayout.size(), std::size(s_aaBadgeButtons)); ++Index)
		{
			Details.HSplitTop(23.0f, &Row, &Details);
			if(!s_AccountScroll.AddRect(Row))
				continue;
			CUIRect Up, Down, Visible;
			Row.VSplitRight(27.0f, &Row, &Down);
			Row.VSplitRight(27.0f, &Row, &Up);
			Row.VSplitRight(100.0f, &Row, &Visible);
			ProfileLabel(Row, vLayout[Index].m_Label.c_str(), 9.0f);
			bool Changed = DoButton_Menu(&s_aaBadgeButtons[Index][0], vLayout[Index].m_Hidden ? Localize("Show") : Localize("Hide"), 0, &Visible);
			if(Changed)
				vLayout[Index].m_Hidden = !vLayout[Index].m_Hidden;
			if(Index > 0 && DoButton_Menu(&s_aaBadgeButtons[Index][1], "↑", 0, &Up))
			{
				std::swap(vLayout[Index], vLayout[Index - 1]);
				Changed = true;
			}
			if(Index + 1 < vLayout.size() && DoButton_Menu(&s_aaBadgeButtons[Index][2], "↓", 0, &Down))
			{
				std::swap(vLayout[Index], vLayout[Index + 1]);
				Changed = true;
			}
			if(Changed)
			{
				std::string NewLayout = ",";
				for(const auto &Badge : vLayout)
					NewLayout += (Badge.m_Hidden ? "!" : "") + Badge.m_Key + ",";
				Sync.SaveBadgeLayout(NewLayout);
			}
		}
	}
	if(g_Config.m_ClReivIdentity)
	{
		Details.HSplitTop(28.0f, &Row, &Details);
		if(s_AccountScroll.AddRect(Row) && DoButton_Menu(&s_GuestProfile, Localize("Use guest profile"), 0, &Row))
			Sync.UseGuestProfile();
	}
	Details.HSplitTop(12.0f, nullptr, &Details);
	Details.HSplitTop(26.0f, &Row, &Details);
	if(s_AccountScroll.AddRect(Row))
		ProfileLabel(Row, Localize("Profile backup"), 17.0f);
	Details.HSplitTop(25.0f, &Row, &Details);
	s_Password.SetHidden(true);
	s_Password.SetEmptyText(Localize("Backup password (at least 12 bytes)"));
	if(s_AccountScroll.AddRect(Row) && Ui()->DoEditBox(&s_Password, &Row, 13.0f))
		s_ConfirmImport = false;
	Details.HSplitTop(8.0f, nullptr, &Details);
	Details.HSplitTop(26.0f, &Row, &Details);
	CUIRect Export, Import;
	Row.VSplitMid(&Export, &Import, 8.0f);
	if(s_AccountScroll.AddRect(Row) && DoButton_Menu(&s_Export, Localize("Export profile"), 0, &Export))
	{
		const bool Exported = GameClient()->m_LocalProfile.Export(Storage(), s_Password.GetString());
		s_pStatus = Exported ? Localize("Encrypted backup saved.") : Localize("Export failed. Check the password and existing backup.");
		s_Password.Clear();
		s_ConfirmImport = false;
	}
	if(s_AccountScroll.AddRect(Row) && DoButton_Menu(&s_Import, s_ConfirmImport ? Localize("Confirm replacement") : Localize("Import profile"), 0, &Import))
	{
		if(s_ConfirmImport)
		{
			const bool Imported = GameClient()->m_LocalProfile.Import(Storage(), s_Password.GetString());
			s_pStatus = Imported ? Localize("Profile imported.") : Localize("Import failed. Check the backup and password.");
			s_Password.Clear();
			s_ConfirmImport = false;
		}
		else
			s_ConfirmImport = true;
	}
	Details.HSplitTop(6.0f, nullptr, &Details);
	Details.HSplitTop(24.0f, &Row, &Details);
	if(s_AccountScroll.AddRect(Row))
		Ui()->DoLabel(&Row, s_pStatus, 12.0f, TEXTALIGN_ML);
	s_AccountScroll.End();
	if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
	{
		s_Password.Clear();
		s_ConfirmImport = false;
		SetShowStart(true);
	}
	DrawOverlays();
}

bool CMenus::RenderHslaScrollbars(CUIRect *pRect, unsigned int *pColor, bool Alpha, float DarkestLight)
{
	const unsigned PrevPackedColor = *pColor;
	ColorHSLA Color(*pColor, Alpha);
	const ColorHSLA OriginalColor = Color;
	const char *apLabels[] = {Localize("Hue"), Localize("Sat."), Localize("Lht."), Localize("Alpha")};
	const float SizePerEntry = 20.0f;
	const float MarginPerEntry = 5.0f;
	const float PreviewMargin = 2.5f;
	const float PreviewHeight = 40.0f + 2 * PreviewMargin;
	const float OffY = (SizePerEntry + MarginPerEntry) * (3 + (Alpha ? 1 : 0)) - PreviewHeight;

	CUIRect Preview;
	pRect->VSplitLeft(PreviewHeight, &Preview, pRect);
	Preview.HSplitTop(OffY / 2.0f, nullptr, &Preview);
	Preview.HSplitTop(PreviewHeight, &Preview, nullptr);

	Preview.Draw(ColorRGBA(0.15f, 0.15f, 0.15f, 1.0f), IGraphics::CORNER_ALL, 4.0f + PreviewMargin);
	Preview.Margin(PreviewMargin, &Preview);
	Preview.Draw(color_cast<ColorRGBA>(Color.UnclampLighting(DarkestLight)), IGraphics::CORNER_ALL, 4.0f + PreviewMargin);

	auto &&RenderHueRect = [&](CUIRect *pColorRect) {
		float CurXOff = pColorRect->x;
		const float SizeColor = pColorRect->w / 6;

		// red to yellow
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(1, 0, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		// yellow to green
		CurXOff += SizeColor;
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 1, 0, 1),
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(1, 1, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// green to turquoise
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 1, 0, 1),
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 1, 0, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// turquoise to blue
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 1, 1, 1),
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(0, 1, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// blue to purple
		{
			Graphics()->SetColor4(
				ColorRGBA(0, 0, 1, 1),
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(0, 0, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}

		CurXOff += SizeColor;
		// purple to red
		{
			Graphics()->SetColor4(
				ColorRGBA(1, 0, 1, 1),
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 0, 0, 1),
				ColorRGBA(1, 0, 1, 1));

			IGraphics::CFreeformItem Freeform(
				CurXOff, pColorRect->y,
				CurXOff + SizeColor, pColorRect->y,
				CurXOff, pColorRect->y + pColorRect->h,
				CurXOff + SizeColor, pColorRect->y + pColorRect->h);
			Graphics()->QuadsDrawFreeform(&Freeform, 1);
		}
	};

	auto &&RenderSaturationRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColor) {
		ColorHSLA LeftColor = color_cast<ColorHSLA>(CurColor);
		ColorHSLA RightColor = color_cast<ColorHSLA>(CurColor);

		LeftColor.s = 0.0f;
		RightColor.s = 1.0f;

		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(LeftColor);
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(RightColor);

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	auto &&RenderLightingRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColor) {
		ColorHSLA LeftColor = color_cast<ColorHSLA>(CurColor);
		ColorHSLA RightColor = color_cast<ColorHSLA>(CurColor);

		LeftColor.l = DarkestLight;
		RightColor.l = 1.0f;

		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(LeftColor);
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(RightColor);

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	auto &&RenderAlphaRect = [&](CUIRect *pColorRect, const ColorRGBA &CurColorFull) {
		const ColorRGBA LeftColorRGBA = color_cast<ColorRGBA>(color_cast<ColorHSLA>(CurColorFull).WithAlpha(0.0f));
		const ColorRGBA RightColorRGBA = color_cast<ColorRGBA>(color_cast<ColorHSLA>(CurColorFull).WithAlpha(1.0f));

		Graphics()->SetColor4(LeftColorRGBA, RightColorRGBA, RightColorRGBA, LeftColorRGBA);

		IGraphics::CFreeformItem Freeform(
			pColorRect->x, pColorRect->y,
			pColorRect->x + pColorRect->w, pColorRect->y,
			pColorRect->x, pColorRect->y + pColorRect->h,
			pColorRect->x + pColorRect->w, pColorRect->y + pColorRect->h);
		Graphics()->QuadsDrawFreeform(&Freeform, 1);
	};

	for(int i = 0; i < 3 + Alpha; i++)
	{
		CUIRect Button, Label;
		pRect->HSplitTop(SizePerEntry, &Button, pRect);
		pRect->HSplitTop(MarginPerEntry, nullptr, pRect);
		Button.VSplitLeft(140.0f, &Label, &Button);
		Label.VMargin(10.0f, &Label);

		Button.Draw(ColorRGBA(0.15f, 0.15f, 0.15f, 1.0f), IGraphics::CORNER_ALL, 1.0f);

		CUIRect Rail;
		Button.Margin(2.0f, &Rail);

		char aBuf[32];

		// Hue
		if(i == 0)
			str_format(aBuf, sizeof(aBuf), "%s: %.1f° (%03d)", apLabels[i], Color[i] * 360.0f, round_to_int(Color[i] * 255.0f));
		// Lht
		else if(i == 2)
		{
			// handle internal light clamping, see `UnclampLighting`
			float Lht = DarkestLight + Color[i] * (1.0f - DarkestLight);
			str_format(aBuf, sizeof(aBuf), "%s: %.1f%% (%03d)", apLabels[i], Lht * 100.0f, round_to_int(Color[i] * 255.0f));
		}
		// Sat and Alpha
		else
			str_format(aBuf, sizeof(aBuf), "%s: %.1f%% (%03d)", apLabels[i], Color[i] * 100.0f, round_to_int(Color[i] * 255.0f));
		Ui()->DoLabel(&Label, aBuf, 12.0f, TEXTALIGN_ML);

		ColorRGBA HandleColor;
		Graphics()->TextureClear();
		Graphics()->TrianglesBegin();
		if(i == 0)
		{
			RenderHueRect(&Rail);
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, 1.0f, 0.5f, 1.0f));
		}
		else if(i == 1)
		{
			RenderSaturationRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, 1.0f, 0.5f, 1.0f)));
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, 0.5f, 1.0f));
		}
		else if(i == 2)
		{
			RenderLightingRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, 0.5f, 1.0f)));
			HandleColor = color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, Color.l, 1.0f).UnclampLighting(DarkestLight));
		}
		else if(i == 3)
		{
			RenderAlphaRect(&Rail, color_cast<ColorRGBA>(ColorHSLA(Color.h, Color.s, Color.l, 1.0f).UnclampLighting(DarkestLight)));
			HandleColor = color_cast<ColorRGBA>(Color.UnclampLighting(DarkestLight));
		}
		Graphics()->TrianglesEnd();

		Color[i] = Ui()->DoScrollbarH(&((char *)pColor)[i], &Button, Color[i], &HandleColor);
	}

	if(OriginalColor != Color)
	{
		*pColor = Color.Pack(Alpha);
	}
	return PrevPackedColor != *pColor;
}

// Навигация по списку друзей, заявкам и каталогу игроков.
void CMenus::RenderReivFriends(CUIRect View)
{
	auto &Sync = GameClient()->m_LocalProfile.Sync();
	if(!m_FriendProfileId.empty())
	{
		if(m_FriendProfileId != DDSTATS_PROFILE)
			Sync.ViewFriendProfile(m_FriendProfileId.c_str());
		RenderLocalProfile(View, m_FriendProfileId.c_str());
		return;
	}
	CUIRect Sidebar, Row;
	RenderReivCommunityLayout(View, false, Sidebar, View);
	static int s_Tab = 0;
	enum
	{
		FRIENDS,
		RECENT,
		REQUESTS,
		FIND,
		DDNET_FRIENDS,
		NUM_TABS
	};
	if(m_FriendProfileReturnTab >= 0)
	{
		s_Tab = m_FriendProfileReturnTab;
		m_FriendProfileReturnTab = -1;
	}
	s_Tab = std::clamp(s_Tab, 0, NUM_TABS - 1);

	static int s_Filter = 0;
	static int s_DirectoryPage = 0;
	static CButtonContainer s_aTabs[NUM_TABS], s_aFilters[3], s_Find, s_Prev, s_Next;
	static CLineInputBuffered<65> s_Search;
	const char *apTabs[] = {Localize("My friends"), Localize("Recently played with"), Localize("Friend requests"), Localize("Find friends"), Localize("DDNet friends")};
	const auto Label = [&](CUIRect Rect, const char *pText, float Size, ColorRGBA Color = ReivStyle::TEXT) {
		SLabelProperties Props;
		Props.m_MaxWidth = Rect.w;
		Props.m_EllipsisAtEnd = true;
		Props.SetColor(Color);
		Ui()->DoLabel(&Rect, pText, Size, TEXTALIGN_ML, Props);
	};
	namespace Bay = ReivStyle::Bay;
	const bool Modern = g_Config.m_ClReivMenus;
	static float s_aTabBadgeAnim[NUM_TABS]{};
	for(int Index = 0; Index < NUM_TABS; ++Index)
	{
		Sidebar.HSplitTop(Modern ? 36.0f : 24.0f, &Row, &Sidebar);
		Sidebar.HSplitTop(5.0f, nullptr, &Sidebar);
		const bool Active = s_Tab == Index;
		const CUIRect Visual = Row;
		if(!Modern)
			ReivStyle::DrawProfileButton(Visual, Active, Ui()->ButtonHover(&s_aTabs[Index]), 5.0f);
		CUIRect Caption = Visual, Icon;
		Caption.VMargin(5.0f, &Caption);
		Caption.VSplitLeft(15.0f, &Icon, &Caption);
		const int BadgeCount = Index == REQUESTS ? Sync.IncomingFriendRequestCount() : 0;
		const char *apIcons[] = {"\uF0C0", "\uF017", "\uF0E0", "\uF002", "\uF005"};
		if(Modern)
		{
			CUIRect Hit = Row;
			if(BadgeCount > 0)
				Hit.VSplitRight(24, &Hit, nullptr);
			if(Bay::Button(Ui(), Graphics(), &s_aTabs[Index], Hit, apTabs[Index], Active ? Bay::ERole::Selected : Bay::ERole::Navigation, apIcons[Index]))
				s_Tab = Index;
			RenderNotificationBadge(Row, BadgeCount, s_aTabBadgeAnim[Index], 0.88f, 1.0f);
			continue;
		}
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Label(Icon, apIcons[Index], 9.0f, Active ? ReivStyle::TEXT : ReivStyle::MUTED);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		if(BadgeCount > 0 || s_aTabBadgeAnim[Index] >= 0.02f)
		{
			CUIRect TextRect = Caption;
			TextRect.VSplitRight(28.0f * std::max(0.0f, s_aTabBadgeAnim[Index]), &TextRect, nullptr);
			Label(TextRect, apTabs[Index], 10.0f, Active ? ReivStyle::TEXT : ReivStyle::MUTED);
			RenderNotificationBadge(Visual, BadgeCount, s_aTabBadgeAnim[Index], 0.88f, 1.0f);
		}
		else
			Label(Caption, apTabs[Index], 10.0f, Active ? ReivStyle::TEXT : ReivStyle::MUTED);
		if(Ui()->DoButtonLogic(&s_aTabs[Index], 0, &Row, BUTTONFLAG_LEFT))
			s_Tab = Index;
	}
	Sidebar.HSplitBottom(48.0f, nullptr, &Sidebar);
	Sidebar.Margin(8.0f, &Sidebar);
	Sidebar.HSplitTop(16.0f, &Row, &Sidebar);
	Label(Row, Localize("Reiv Online"), 10.5f, Sync.HaveProfile() ? ReivStyle::MINT : ReivStyle::MUTED);
	Label(Sidebar, Localize(Sync.Status()), 8.0f, ReivStyle::MUTED);

	CUIRect Search;
	View.HSplitTop(Modern ? 32 : 26, &Row, &View);
	if(Modern)
	{
		Row.VSplitRight(Row.w * 0.47f, &Row, &Search);
		View.HSplitTop(12, nullptr, &View);
	}
	Label(Row, apTabs[s_Tab], Modern ? 20 : 17);
	if(s_Tab == DDNET_FRIENDS)
	{
		RefreshBrowserFriends(true);
		RenderServerbrowserFriends(View, true);
		return;
	}
	const bool HasFriends = std::any_of(Sync.SocialPlayers().begin(), Sync.SocialPlayers().end(), [](const auto &Player) { return Player.m_Relation == "friend"; });
	if(s_Tab != FRIENDS || HasFriends)
	{
		if(Modern)
			Row = Search;
		else
			View.HSplitTop(29.0f, &Row, &View);
		s_Search.SetEmptyText(Localize("Search by nickname or ID"));
		static CButtonContainer s_ClearSearch;
		CUIRect Clear;
		Row.VSplitRight(Row.h, &Row, &Clear);
		Row.VSplitRight(4.0f, &Row, nullptr);
		if(Ui()->DoEditBox(&s_Search, &Row, 11.0f))
			s_DirectoryPage = 0;
		if(!s_Search.IsEmpty() && DoButton_Menu(&s_ClearSearch, "×", 0, &Clear))
		{
			s_Search.Clear();
			s_DirectoryPage = 0;
		}
	}
	std::string DirectoryQuery;
	if(s_Tab == FIND && s_Search.IsEmpty())
	{
		View.HSplitTop(22.0f, &Row, &View);
		CUIRect Prev, Next;
		Row.VSplitLeft(40.0f, &Prev, &Row);
		Row.VSplitRight(40.0f, &Row, &Next);
		if(s_DirectoryPage > 0 && DoButton_Menu(&s_Prev, "<", 0, &Prev))
			--s_DirectoryPage;
		if(Sync.DirectoryMore() && DoButton_Menu(&s_Next, ">", 0, &Next))
			++s_DirectoryPage;
		DirectoryQuery = "*" + std::to_string(s_DirectoryPage);
	}
	Sync.SearchPlayers(s_Tab == FIND ? (DirectoryQuery.empty() ? s_Search.GetString() : DirectoryQuery.c_str()) : "");
	View.HSplitTop(6.0f, nullptr, &View);
	if(s_Tab == FRIENDS)
	{
		if(!Modern)
			View.HSplitTop(23.0f, &Row, &View);
		const char *apFilters[] = {Localize("All"), Localize("Online"), Localize("Offline")};
		if(Modern)
			s_Filter = Bay::Tabs(Ui(), View, s_aFilters, apFilters, s_Filter);
		else
			for(int Index = 0; Index < 3; ++Index)
			{
				CUIRect Filter;
				Row.VSplitLeft(64.0f, &Filter, &Row);
				Row.VSplitLeft(4.0f, nullptr, &Row);
				if(DoButton_Menu(&s_aFilters[Index], apFilters[Index], s_Filter == Index, &Filter))
					s_Filter = Index;
			}
		View.HSplitTop(6.0f, nullptr, &View);
	}
	static CScrollRegion s_aScroll[NUM_TABS];
	auto &Scroll = s_aScroll[s_Tab];
	Scroll.Begin(&View);
	bool Any = false;
	const char *pSearch = s_Search.GetString();
	const auto &vSocial = Sync.SocialPlayers();
	const auto &vPlayers = s_Tab == FIND ? Sync.DirectoryPlayers() : vSocial;
	for(const auto &Entry : vPlayers)
	{
		const auto Social = s_Tab == FIND ? std::find_if(vSocial.begin(), vSocial.end(), [&](const auto &Item) { return Item.m_Id == Entry.m_Id; }) : vSocial.end();
		const auto &Player = Social == vSocial.end() ? Entry : *Social;
		const bool Friend = Player.m_Relation == "friend";
		const bool Incoming = Player.m_Relation == "incoming";
		const bool Outgoing = Player.m_Relation == "outgoing";
		const bool SearchMatch = !*pSearch || str_utf8_find_nocase(Player.m_Name.c_str(), pSearch) || str_utf8_find_nocase(Sync.FriendDisplayName(Player.m_Id.c_str(), Player.m_Name.c_str()), pSearch) || str_find(Player.m_Id.c_str(), pSearch) || (s_Tab == FIND && Player.m_Relation == "result");
		if((s_Tab != FIND && !SearchMatch) ||
			(s_Tab == FRIENDS && (!Friend || (s_Filter == 1 && !Player.m_Online) || (s_Filter == 2 && Player.m_Online))) ||
			(s_Tab == REQUESTS && !Incoming && !Outgoing) ||
			(s_Tab == RECENT && !Player.m_Recent && Player.m_Relation != "recent"))
			continue;
		Any = true;
		View.HSplitTop(Modern ? 54 : 42, &Row, &View);
		View.HSplitTop(5.0f, nullptr, &View);
		if(!Scroll.AddRect(Row))
			continue;
		if(Modern)
		{
			CUIRect Line;
			Row.HSplitTop(Ui()->Screen()->h / Graphics()->ScreenHeight(), &Line, nullptr);
			Line.Draw(ColorRGBA(1, 1, 1, 0.09f), 0, 0);
			if(Ui()->MouseHovered(&Row))
				Row.Draw(ColorRGBA(1, 1, 1, 0.045f), IGraphics::CORNER_ALL, Bay::Medium);
		}
		else
			ReivStyle::DrawPanel(Row, 0.46f, ReivStyle::RADIUS);
		Row.Margin(6.0f, &Row);
		CUIRect Identity, State, Primary, Secondary;
		Row.VSplitRight(78.0f, &Row, &Primary);
		Row.VSplitRight(74.0f, &Row, &Secondary);
		Row.VSplitLeft(Row.w * 0.48f, &Identity, &State);
		CUIRect Name, Id, Status, Server;
		CUIRect Avatar;
		Identity.VSplitLeft(36.0f, &Avatar, &Identity);
		CTeeRenderInfo Tee;
		Tee.Apply(GameClient()->m_Skins.Find(Player.m_Skin.empty() ? "default" : Player.m_Skin.c_str()));
		Tee.ApplyColors(Player.m_CustomSkinColors, Player.m_SkinBody, Player.m_SkinFeet);
		Tee.m_Size = 32.0f;
		RenderTools()->RenderTee(CAnimState::GetIdle(), &Tee, EMOTE_NORMAL, vec2(1, 0), Avatar.Center());
		Identity.HSplitMid(&Name, &Id);
		State.HSplitMid(&Status, &Server);
		Label(Name, Sync.FriendDisplayName(Player.m_Id.c_str(), Player.m_Name.c_str()), 12.0f);
		if(s_Tab == RECENT && Player.m_RecentCount > 0)
		{
			char aEncounters[32];
			str_format(aEncounters, sizeof(aEncounters), "%s  x%d%s", Player.m_Id.c_str(), std::min(Player.m_RecentCount, 99), Player.m_RecentCount > 99 ? "+" : "");
			Label(Id, aEncounters, 8.5f, ReivStyle::MUTED);
		}
		else
			Label(Id, Player.m_Id.c_str(), 8.5f, ReivStyle::MUTED);
		if((Friend || s_Tab == FIND) && Ui()->DoButtonLogic(&Player.m_Name, 0, &Identity, BUTTONFLAG_LEFT))
		{
			m_FriendProfileId = Player.m_Id;
			m_FriendProfileShowReiv = true;
			m_FriendProfileReturnTab = s_Tab;
		}
		Label(Status, Incoming ? Localize("Incoming request") : Outgoing ? Localize("Invitation sent") :
								Player.m_Online  ? (Player.m_Address.empty() ? Localize("Online") : Localize("In game")) :
								Friend           ? Localize("Offline") :
										   "",
			10.0f, Player.m_Online ? ReivStyle::MINT : ReivStyle::MUTED);
		Label(Server, Player.m_Server.empty() ? Player.m_Address.c_str() : Player.m_Server.c_str(), 8.5f, ReivStyle::MUTED);
		Primary.Margin(2.0f, &Primary);
		Secondary.Margin(2.0f, &Secondary);
		const auto Action = [&](const CUIRect &Button, const void *pId, const char *pLabel) {
			Button.Draw(ReivStyle::SURFACE.WithAlpha(0.68f + 0.22f * Ui()->ButtonHover(pId)), IGraphics::CORNER_ALL, ReivStyle::RADIUS);
			Ui()->DoLabel(&Button, pLabel, 9.0f, TEXTALIGN_MC);
			return Ui()->DoButtonLogic(pId, 0, &Button, BUTTONFLAG_LEFT);
		};
		if(Incoming)
		{
			if(Action(Primary, &Player.m_Id, Localize("Accept")))
				Sync.SocialAction("accept", Player.m_Id.c_str());
			if(Action(Secondary, &Player.m_Relation, Localize("Decline")))
				Sync.SocialAction("decline", Player.m_Id.c_str());
		}
		else if(Friend || Outgoing)
		{
			NETADDR Address;
			if(Friend && Player.m_Online && !Player.m_Address.empty() && net_addr_from_str(&Address, Player.m_Address.c_str()) == 0 &&
				Action(Secondary, &Player.m_Relation, Localize("Join")))
				Client()->Connect(Player.m_Address.c_str());
			if(Action(Primary, &Player.m_Id, Outgoing ? Localize("Cancel") : Localize("Remove")))
				Sync.SocialAction("remove", Player.m_Id.c_str());
		}
		else if(Sync.FriendInvitePending(Player.m_Id))
			Action(Primary, &Player.m_Id, Localize("Invitation sent"));
		else if(Action(Primary, &Player.m_Id, Localize("Invite")))
			Sync.SocialAction("invite", Player.m_Id.c_str());
	}
	if(!Any && Modern && s_Tab == FRIENDS && !HasFriends)
	{
		View.HMargin(std::max(0.0f, (View.h - 120) * 0.5f), &View);
		View.HSplitTop(34, &Row, &View);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->TextColor(Bay::Accent);
		Ui()->DoLabel(&Row, "\uF0C0", 24, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		View.HSplitTop(27, &Row, &View);
		Ui()->DoLabel(&Row, Localize("No friends yet"), 17, TEXTALIGN_MC);
		View.HSplitTop(20, &Row, &View);
		TextRender()->TextColor(ReivStyle::MUTED);
		Ui()->DoLabel(&Row, Localize("Find players and add them to your friends list."), 11, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		View.HSplitBottom(30, nullptr, &Row);
		Row.VMargin(std::max(0.0f, (Row.w - 174) * 0.5f), &Row);
		if(Bay::Button(Ui(), Graphics(), &s_Find, Row, Localize("Find friends"), Bay::ERole::Primary, "\uF002"))
			s_Tab = FIND;
	}
	else if(!Any)
	{
		CUIRect Empty;
		View.HSplitTop(std::min(150.0f, View.h), &Empty, &View);
		if(Scroll.AddRect(Empty))
		{
			Empty.Margin(12.0f, &Empty);
			CUIRect Message, Action;
			Empty.HSplitMid(&Message, &Action, 8.0f);
			if(s_Tab == FRIENDS)
			{
				Label(Message, Localize("No friends yet"), 15.0f);
				Label(Action, Localize("Find players and add them to your friends list."), 9.0f, ReivStyle::MUTED);
				Action.HSplitTop(8.0f, nullptr, &Action);
				Action.HSplitTop(26.0f, &Action, nullptr);
				Action.VMargin(std::max(0.0f, (Action.w - 150.0f) * 0.5f), &Action);
				if(DoButton_Menu(&s_Find, Localize("Find friends"), s_Tab == FIND, &Action))
					s_Tab = FIND;
			}
			else
			{
				const char *pStatus = Localize("No players found");
				if(s_Tab == FIND && !Sync.DirectoryReady())
					pStatus = Localize(Sync.DirectoryFailed() ? "Could not load Reiv players" : Sync.Status());
				Label(Message, pStatus, 11.0f, ReivStyle::MUTED);
			}
		}
	}
	Scroll.End();
}
