// Бинды, чувствительность мыши и остальные настройки управления.

/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "menus_settings_controls.h"

#include <base/str.h>

#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/shared/localization.h>
#include <engine/textrender.h>

#include <game/client/components/binds.h>
#include <game/client/components/key_binder.h>
#include <game/client/components/menus.h>
#include <game/client/gameclient.h>
#include <game/client/reiv_bay.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/localization.h>

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	void UpdateBindCommand(CBinds &Binds, const CBindSlot &Key, const std::string &Command, bool Add)
	{
		if(Key.m_Key == KEY_UNKNOWN)
			return;
		auto vCommands = CBinds::SplitBindCommands(Binds.Get(Key));
		if(Add && std::find(vCommands.begin(), vCommands.end(), Command) == vCommands.end())
			vCommands.push_back(Command);
		else if(!Add)
			std::erase(vCommands, Command);
		std::string Combined;
		for(const auto &Entry : vCommands)
		{
			if(!Combined.empty())
				Combined += "; ";
			Combined += Entry;
		}
		Binds.Bind(Key.m_Key, Combined.c_str(), false, Key.m_ModifierMask);
	}
}

inline constexpr float HEADER_FONT_SIZE = 16.0f;
inline constexpr float FONT_SIZE = 13.0f;
inline constexpr float MARGIN = 10.0f;
inline constexpr float BUTTON_HEIGHT = 20.0f;
inline constexpr float BUTTON_SPACING = 2.0f;
inline constexpr float BIND_OPTION_SPACING = 4.0f;

bool CBindSlotUiElement::operator<(const CBindSlotUiElement &Other) const
{
	if(m_Bind == EMPTY_BIND_SLOT)
	{
		return false;
	}
	if(Other.m_Bind == EMPTY_BIND_SLOT)
	{
		return true;
	}
	return (m_Bind.m_ModifierMask != Other.m_Bind.m_ModifierMask) ? (m_Bind.m_ModifierMask < Other.m_Bind.m_ModifierMask) : (m_Bind.m_Key < Other.m_Bind.m_Key);
}

std::vector<CBindSlotUiElement>::iterator CBindOption::GetBindSlotElement(const CBindSlot &BindSlot)
{
	return std::find_if(m_vCurrentBinds.begin(), m_vCurrentBinds.end(), [&](const CBindSlotUiElement &BindSlotUiElement) {
		return BindSlotUiElement.m_Bind == BindSlot;
	});
}

bool CBindOption::MatchesSearch(const char *pSearch) const
{
	return (m_Group != EBindOptionGroup::CUSTOM && str_utf8_find_nocase(Localize(m_pLabel), pSearch) != nullptr) ||
	       str_utf8_find_nocase(m_Command.c_str(), pSearch) != nullptr;
}

void CMenusSettingsControls::OnInterfacesInit(CGameClient *pClient)
{
	CComponentInterfaces::OnInterfacesInit(pClient);

	m_vBindOptions = {
		{EBindOptionGroup::MOVEMENT, Localizable("Move left"), "+left"},
		{EBindOptionGroup::MOVEMENT, Localizable("Move right"), "+right"},
		{EBindOptionGroup::MOVEMENT, Localizable("Jump"), "+jump"},
		{EBindOptionGroup::MOVEMENT, Localizable("Fire"), "+fire"},
		{EBindOptionGroup::MOVEMENT, Localizable("Hook"), "+hook"},
		{EBindOptionGroup::MOVEMENT, Localizable("Hook collisions"), "+showhookcoll"},
		{EBindOptionGroup::MOVEMENT, Localizable("Pause"), "say /pause"},
		{EBindOptionGroup::MOVEMENT, Localizable("Kill"), "+reset"},
		{EBindOptionGroup::MOVEMENT, Localizable("Zoom in"), "zoom+"},
		{EBindOptionGroup::MOVEMENT, Localizable("Zoom out"), "zoom-"},
		{EBindOptionGroup::MOVEMENT, Localizable("Default zoom"), "zoom"},
		{EBindOptionGroup::MOVEMENT, Localizable("Show others"), "say /showothers"},
		{EBindOptionGroup::MOVEMENT, Localizable("Show all"), "say /showall"},
		{EBindOptionGroup::MOVEMENT, Localizable("Toggle dyncam"), "toggle cl_dyncam 0 1"},
		{EBindOptionGroup::MOVEMENT, Localizable("Toggle ghost"), "toggle cl_race_show_ghost 0 1"},
		{EBindOptionGroup::WEAPON, Localizable("Hammer"), "+weapon1"},
		{EBindOptionGroup::WEAPON, Localizable("Pistol"), "+weapon2"},
		{EBindOptionGroup::WEAPON, Localizable("Shotgun"), "+weapon3"},
		{EBindOptionGroup::WEAPON, Localizable("Grenade"), "+weapon4"},
		{EBindOptionGroup::WEAPON, Localizable("Laser"), "+weapon5"},
		{EBindOptionGroup::WEAPON, Localizable("Next weapon"), "+nextweapon"},
		{EBindOptionGroup::WEAPON, Localizable("Prev. weapon"), "+prevweapon"},
		{EBindOptionGroup::VOTING, Localizable("Vote yes"), "vote yes"},
		{EBindOptionGroup::VOTING, Localizable("Vote no"), "vote no"},
		{EBindOptionGroup::CHAT, Localizable("Chat"), "+show_chat; chat all"},
		{EBindOptionGroup::CHAT, Localizable("Team chat"), "+show_chat; chat team"},
		{EBindOptionGroup::CHAT, Localizable("Converse"), "+show_chat; chat all /c "},
		{EBindOptionGroup::CHAT, Localizable("Chat command"), "+show_chat; chat all /"},
		{EBindOptionGroup::CHAT, Localizable("Show chat"), "+show_chat"},
		{EBindOptionGroup::DUMMY, Localizable("Toggle dummy"), "toggle cl_dummy 0 1"},
		{EBindOptionGroup::DUMMY, Localizable("Dummy copy"), "toggle cl_dummy_copy_moves 0 1"},
		{EBindOptionGroup::DUMMY, Localizable("Hammerfly dummy"), "toggle cl_dummy_hammer 0 1"},
		{EBindOptionGroup::PRACTICE, Localizable("Teleport to cursor"), "tp_to_cursor"},
		{EBindOptionGroup::PRACTICE, Localizable("Teleport dummy to cursor"), "tp_dummy_to_cursor"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Emoticon"), "+emote"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Spectator mode"), "+spectate"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Spectate next"), "spectate_next"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Spectate previous"), "spectate_previous"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Console"), "toggle_local_console"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Remote console"), "toggle_remote_console"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Screenshot"), "screenshot"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Scoreboard"), "+scoreboard"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Scoreboard cursor"), "toggle_scoreboard_cursor"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Statboard"), "+statboard"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Lock team"), "say /lock"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Show entities"), "toggle cl_overlay_entities 0 100"},
		{EBindOptionGroup::MISCELLANEOUS, Localizable("Show HUD"), "toggle cl_showhud 0 1"},
	};
	m_NumPredefinedBindOptions = m_vBindOptions.size();

	std::fill(std::begin(m_aBindGroupExpanded), std::end(m_aBindGroupExpanded), true);
	m_aBindGroupExpanded[(int)EBindOptionGroup::CUSTOM] = false;

	m_JoystickDropDownState.m_SelectionPopupContext.m_pScrollRegion = &m_JoystickDropDownScrollRegion;
}

void CMenusSettingsControls::Render(CUIRect MainView)
{
	static bool s_Visualizer = false;
	static CButtonContainer s_VisualizerButton;
	if(Ui()->m_SettingsSearchReveal && Ui()->IsSettingsSearchTarget(Localize("Visual key editor")))
	{
		s_Visualizer = true;
		Ui()->m_SettingsSearchReveal = false;
	}
	CUIRect Mode;
	MainView.HSplitTop(25.0f, &Mode, &MainView);
	if(g_Config.m_ClReivMenus)
		MainView.HSplitTop(8.0f, nullptr, &MainView);
	Mode.VSplitLeft(std::min(g_Config.m_ClReivMenus ? 240.0f : 185.0f, Mode.w), &Mode, nullptr);
	if(GameClient()->m_Menus.DoButton_Menu(&s_VisualizerButton, s_Visualizer ? Localize("Control categories") : Localize("Visual key editor"), 0, &Mode))
		s_Visualizer = !s_Visualizer;
	if(s_Visualizer)
	{
		RenderBindVisualizer(MainView);
		return;
	}
	UpdateBindOptions();

	CUIRect QuickSearch, SearchMatches, ResetToDefault;
	MainView.HSplitBottom(BUTTON_HEIGHT, &MainView, &QuickSearch);
	QuickSearch.VSplitRight(200.0f, &QuickSearch, &ResetToDefault);
	QuickSearch.VSplitRight(MARGIN, &QuickSearch, nullptr);
	QuickSearch.VSplitRight(150.0f, &QuickSearch, &SearchMatches);
	QuickSearch.VSplitRight(MARGIN, &QuickSearch, nullptr);
	MainView.HSplitBottom(MARGIN, &MainView, nullptr);

	// Quick search
	if(Ui()->DoEditBox_Search(&m_FilterInput, &QuickSearch, FONT_SIZE, !Ui()->IsPopupOpen() && !GameClient()->m_GameConsole.IsActive() && !GameClient()->m_KeyBinder.IsActive()))
	{
		m_CurrentSearchMatch = 0;
		UpdateSearchMatches();
		m_SearchMatchReveal = true;
	}
	else if(!m_vSearchMatches.empty() && (Ui()->ConsumeHotkey(CUi::EHotkey::HOTKEY_ENTER) || Ui()->ConsumeHotkey(CUi::EHotkey::HOTKEY_TAB)))
	{
		UpdateSearchMatches();
		m_CurrentSearchMatch += Input()->ShiftIsPressed() ? -1 : 1;
		if(m_CurrentSearchMatch >= (int)m_vSearchMatches.size())
		{
			m_CurrentSearchMatch = 0;
		}
		if(m_CurrentSearchMatch < 0)
		{
			m_CurrentSearchMatch = m_vSearchMatches.size() - 1;
		}
		m_SearchMatchReveal = true;
	}

	if(!m_FilterInput.IsEmpty())
	{
		if(!m_vSearchMatches.empty())
		{
			char aSearchMatchLabel[64];
			str_format(aSearchMatchLabel, sizeof(aSearchMatchLabel), Localize("Match %d of %d"), m_CurrentSearchMatch + 1, (int)m_vSearchMatches.size());
			Ui()->DoLabel(&SearchMatches, aSearchMatchLabel, FONT_SIZE, TEXTALIGN_MC);
		}
		else
		{
			Ui()->DoLabel(&SearchMatches, Localize("No results"), FONT_SIZE, TEXTALIGN_MC);
		}
	}

	// Reset to default button
	if(GameClient()->m_Menus.DoButton_Menu(&m_ResetToDefaultButton, Localize("Reset to defaults"), 0, &ResetToDefault))
	{
		GameClient()->m_Menus.PopupConfirm(Localize("Reset controls"), Localize("Are you sure that you want to reset the controls to their defaults?"),
			Localize("Reset"), Localize("Cancel"), &CMenus::ResetSettingsControls);
	}

	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 6.0f * BUTTON_HEIGHT;
	ScrollParams.m_ForceShowScrollbar = true;
	m_SettingsScrollRegion.Begin(&MainView, &ScrollParams);

	CUIRect LeftColumn, RightColumn;
	MainView.VSplitMid(&LeftColumn, &RightColumn, MARGIN);
	if(g_Config.m_ClReivMenus)
		LeftColumn = MainView;

	// Left column
	RenderSettingsBlock(MeasureSettingsMouseHeight(), &LeftColumn,
		Localize("Mouse"), nullptr, nullptr, std::bind_front(&CMenusSettingsControls::RenderSettingsMouse, this));
	RenderSettingsBlock(MeasureSettingsJoystickHeight(), &LeftColumn,
		Localize("Controller"), nullptr, nullptr, std::bind_front(&CMenusSettingsControls::RenderSettingsJoystick, this));
	RenderSettingsBindsBlock(EBindOptionGroup::MOVEMENT, &LeftColumn, Localize("Movement"));
	RenderSettingsBindsBlock(EBindOptionGroup::WEAPON, &LeftColumn, Localize("Weapon"));

	if(g_Config.m_ClReivMenus)
		RightColumn = LeftColumn;
	// Right column
	RenderSettingsBindsBlock(EBindOptionGroup::VOTING, &RightColumn, Localize("Voting"));
	RenderSettingsBindsBlock(EBindOptionGroup::CHAT, &RightColumn, Localize("Chat"));
	RenderSettingsBindsBlock(EBindOptionGroup::DUMMY, &RightColumn, Localize("Dummy"));
	RenderSettingsBindsBlock(EBindOptionGroup::PRACTICE, &RightColumn, Localize("Practice"));
	RenderSettingsBindsBlock(EBindOptionGroup::MISCELLANEOUS, &RightColumn, Localize("Miscellaneous"));
	if(std::any_of(m_vBindOptions.begin(), m_vBindOptions.end(), [](const CBindOption &Option) { return Option.m_Group == EBindOptionGroup::CUSTOM; }))
	{
		RenderSettingsBindsBlock(EBindOptionGroup::CUSTOM, &RightColumn, Localize("Custom"));
	}

	m_SettingsScrollRegion.End();
}

void CMenusSettingsControls::UpdateBindOptions()
{
	for(CBindOption &Option : m_vBindOptions)
	{
		for(CBindSlotUiElement &BindSlot : Option.m_vCurrentBinds)
		{
			if(BindSlot.m_Bind != EMPTY_BIND_SLOT)
			{
				BindSlot.m_ToBeDeleted = true;
			}
		}
	}

	for(int Mod = KeyModifier::NONE; Mod < KeyModifier::COMBINATION_COUNT; Mod++)
	{
		for(int KeyId = KEY_FIRST; KeyId < KEY_LAST; KeyId++)
		{
			const CBindSlot BindSlot = CBindSlot(KeyId, Mod);
			for(const auto &Command : CBinds::SplitBindCommands(GameClient()->m_Binds.Get(BindSlot)))
			{
				const char *pBind = Command.c_str();

				auto ExistingOption = std::find_if(m_vBindOptions.begin(), m_vBindOptions.end(), [pBind](const CBindOption &Option) {
					return str_comp(pBind, Option.m_Command.c_str()) == 0;
				});
				if(ExistingOption == m_vBindOptions.end())
				{
					// Bind option not found for command, add custom bind option.
					CBindOption NewOption = {EBindOptionGroup::CUSTOM, nullptr, pBind};
					ExistingOption = m_vBindOptions.insert(
						std::upper_bound(m_vBindOptions.begin() + m_NumPredefinedBindOptions, m_vBindOptions.end(), NewOption, [&](const CBindOption &Option1, const CBindOption &Option2) {
							return str_utf8_comp_nocase(Option1.m_Command.c_str(), Option2.m_Command.c_str()) < 0;
						}),
						NewOption);

					// Update search matches due to new option being added.
					if(!m_FilterInput.IsEmpty())
					{
						const int OptionIndex = ExistingOption - m_vBindOptions.begin();
						for(int &SearchMatch : m_vSearchMatches)
						{
							if(OptionIndex <= SearchMatch)
							{
								++SearchMatch;
							}
						}
						if(ExistingOption->MatchesSearch(m_FilterInput.GetString()))
						{
							const int MatchIndex = m_vSearchMatches.insert(std::upper_bound(m_vSearchMatches.begin(), m_vSearchMatches.end(), OptionIndex), OptionIndex) - m_vSearchMatches.begin();
							if(MatchIndex <= m_CurrentSearchMatch)
							{
								++m_CurrentSearchMatch;
							}
						}
					}
				}
				auto ExistingBindSlot = ExistingOption->GetBindSlotElement(BindSlot);
				if(ExistingBindSlot == ExistingOption->m_vCurrentBinds.end())
				{
					// Remove empty bind slot if one is present because it will be replaced with a bind slot for the new bind.
					auto ExistingEmptyBindSlot = ExistingOption->GetBindSlotElement(EMPTY_BIND_SLOT);
					if(ExistingEmptyBindSlot != ExistingOption->m_vCurrentBinds.end())
					{
						ExistingOption->m_vCurrentBinds.erase(ExistingEmptyBindSlot);
					}

					CBindSlotUiElement BindSlotUiElement = {BindSlot};
					ExistingOption->m_vCurrentBinds.insert(
						std::upper_bound(ExistingOption->m_vCurrentBinds.begin(), ExistingOption->m_vCurrentBinds.end(), BindSlotUiElement),
						BindSlotUiElement);
				}
				else
				{
					ExistingBindSlot->m_ToBeDeleted = false;
				}
			}
		}
	}

	// Remove bind slots that are not bound anymore,
	// mark unused custom bind options for removal.
	for(CBindOption &Option : m_vBindOptions)
	{
		Option.m_vCurrentBinds.erase(std::remove_if(Option.m_vCurrentBinds.begin(), Option.m_vCurrentBinds.end(),
						     [&](const CBindSlotUiElement &BindSlotUiElement) { return BindSlotUiElement.m_ToBeDeleted; }),
			Option.m_vCurrentBinds.end());

		Option.m_ToBeDeleted = Option.m_vCurrentBinds.empty() && Option.m_Group == EBindOptionGroup::CUSTOM;
		if(Option.m_ToBeDeleted)
		{
			continue;
		}

		if(Option.m_vCurrentBinds.empty() ||
			(Option.m_AddNewBind && Option.GetBindSlotElement(EMPTY_BIND_SLOT) == Option.m_vCurrentBinds.end()))
		{
			Option.m_vCurrentBinds.emplace_back(EMPTY_BIND_SLOT);
		}
	}

	// Update search matches when removing bind options.
	for(const CBindOption &Option : m_vBindOptions)
	{
		if(!Option.m_ToBeDeleted)
		{
			continue;
		}
		const int OptionIndex = &Option - m_vBindOptions.data();
		auto ExactSearchMatch = std::find(m_vSearchMatches.begin(), m_vSearchMatches.end(), OptionIndex);
		if(ExactSearchMatch != m_vSearchMatches.end())
		{
			m_vSearchMatches.erase(ExactSearchMatch);
			if((int)(ExactSearchMatch - m_vSearchMatches.begin()) < m_CurrentSearchMatch)
			{
				--m_CurrentSearchMatch;
			}
		}
		for(int &SearchMatch : m_vSearchMatches)
		{
			if(OptionIndex < SearchMatch)
			{
				--SearchMatch;
			}
		}
	}
	if(m_vSearchMatches.empty())
	{
		m_CurrentSearchMatch = 0;
	}
	else if(m_CurrentSearchMatch >= (int)m_vSearchMatches.size())
	{
		m_CurrentSearchMatch = m_vSearchMatches.size() - 1;
	}

	// Remove unused bind options.
	m_vBindOptions.erase(std::remove_if(m_vBindOptions.begin() + m_NumPredefinedBindOptions, m_vBindOptions.end(),
				     [&](const CBindOption &Option) { return Option.m_ToBeDeleted; }),
		m_vBindOptions.end());
}

void CMenusSettingsControls::UpdateSearchMatches()
{
	m_vSearchMatches.clear();

	if(!m_FilterInput.IsEmpty())
	{
		for(CBindOption &Option : m_vBindOptions)
		{
			if(!Option.MatchesSearch(m_FilterInput.GetString()))
			{
				continue;
			}

			m_aBindGroupExpanded[(int)Option.m_Group] = true;
			m_vSearchMatches.emplace_back(&Option - m_vBindOptions.data());
		}
	}

	if(m_vSearchMatches.empty())
	{
		m_CurrentSearchMatch = 0;
	}
	else if(m_CurrentSearchMatch >= (int)m_vSearchMatches.size())
	{
		m_CurrentSearchMatch = m_vSearchMatches.size() - 1;
	}
}

void CMenusSettingsControls::RevealBind(const char *pCommand)
{
	m_FilterInput.Set(pCommand);
	m_CurrentSearchMatch = 0;
	UpdateSearchMatches();
	for(size_t Index = 0; Index < m_vSearchMatches.size(); ++Index)
	{
		if(m_vBindOptions[m_vSearchMatches[Index]].m_Command == pCommand)
		{
			m_CurrentSearchMatch = static_cast<int>(Index);
			m_SearchMatchReveal = true;
			break;
		}
	}
}

void CMenusSettingsControls::RenderSettingsBlock(float Height, CUIRect *pParentRect, const char *pTitle,
	bool *pExpanded, CButtonContainer *pExpandButton, const std::function<void(CUIRect Rect)> &RenderContentFunction)
{
	const bool WasExpanded = pExpanded == nullptr || *pExpanded;
	float FullHeight = WasExpanded ? Height : 0.0f; // Content
	FullHeight += pTitle == nullptr ? 0.0f : HEADER_FONT_SIZE + (WasExpanded ? MARGIN : 0.0f); // Title and spacing
	FullHeight += 2.0f * MARGIN; // Margin

	CUIRect SettingsBlock;
	pParentRect->HSplitTop(FullHeight, &SettingsBlock, pParentRect);
	pParentRect->HSplitTop(MARGIN, nullptr, pParentRect);
	if(m_SettingsScrollRegion.AddRect(SettingsBlock) || m_SearchMatchReveal)
	{
		if(!g_Config.m_ClReivMenus)
			SettingsBlock.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, pExpandButton == nullptr || Ui()->HotItem() != pExpandButton ? 0.25f : 0.3f), IGraphics::CORNER_ALL, 10.0f);
		SettingsBlock.Margin(MARGIN, &SettingsBlock);

		if(pTitle != nullptr)
		{
			CUIRect Label;
			SettingsBlock.HSplitTop(HEADER_FONT_SIZE, &Label, &SettingsBlock);
			if(WasExpanded)
			{
				SettingsBlock.HSplitTop(MARGIN, nullptr, &SettingsBlock);
			}

			if(pExpanded != nullptr)
			{
				CUIRect ButtonArea;
				Label.Margin(-MARGIN, &ButtonArea);
				if(Ui()->DoButtonLogic(pExpandButton, 0, &ButtonArea, BUTTONFLAG_LEFT))
				{
					*pExpanded = !*pExpanded;
				}

				CUIRect ExpandButton;
				Label.VSplitRight(20.0f, &Label, &ExpandButton);
				Label.VSplitRight(BUTTON_SPACING, &Label, nullptr);
				if(m_SettingsScrollRegion.AddRect(ExpandButton))
				{
					SLabelProperties Props;
					Props.SetColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.65f * Ui()->ButtonColorMul(pExpandButton)));
					Props.m_EnableWidthCheck = false;
					TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
					TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
					Ui()->DoLabel(&ExpandButton, *pExpanded ? FontIcon::CHEVRON_UP : FontIcon::CHEVRON_DOWN, HEADER_FONT_SIZE, TEXTALIGN_MR, Props);
					TextRender()->SetRenderFlags(0);
					TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
				}
			}

			if(m_SettingsScrollRegion.AddRect(Label))
			{
				SLabelProperties Heading;
				if(g_Config.m_ClReivMenus)
					Heading.SetColor(ColorRGBA(0x87E3D9));
				Ui()->DoLabel(&Label, pTitle, HEADER_FONT_SIZE, TEXTALIGN_ML, Heading);
			}
		}

		if(WasExpanded)
		{
			RenderContentFunction(SettingsBlock);
		}
	}
}

void CMenusSettingsControls::RenderSettingsBindsBlock(EBindOptionGroup Group, CUIRect *pParentRect, const char *pTitle)
{
	RenderSettingsBlock(MeasureSettingsBindsHeight(Group), pParentRect, pTitle,
		&m_aBindGroupExpanded[(int)Group], &m_aBindGroupExpandButtons[(int)Group],
		[&](CUIRect Rect) { RenderSettingsBinds(Group, Rect); });
}

float CMenusSettingsControls::MeasureSettingsBindsHeight(EBindOptionGroup Group) const
{
	float Height = 0.0f;
	for(const CBindOption &BindOption : m_vBindOptions)
	{
		if(BindOption.m_Group != Group)
		{
			continue;
		}
		if(Height > 0.0f)
		{
			Height += BIND_OPTION_SPACING;
		}
		Height += BUTTON_HEIGHT * BindOption.m_vCurrentBinds.size() + BUTTON_SPACING * (BindOption.m_vCurrentBinds.size() - 1) + BIND_OPTION_SPACING;
	}
	return Height;
}

void CMenusSettingsControls::RenderSettingsBinds(EBindOptionGroup Group, CUIRect View)
{
	for(CBindOption &BindOption : m_vBindOptions)
	{
		if(BindOption.m_Group != Group)
		{
			continue;
		}

		CUIRect KeyReaders;
		View.HSplitTop(BUTTON_HEIGHT * BindOption.m_vCurrentBinds.size() + BUTTON_SPACING * (BindOption.m_vCurrentBinds.size() - 1) + 4.0f, &KeyReaders, &View);
		View.HSplitTop(BIND_OPTION_SPACING, nullptr, &View);
		if(!m_SettingsScrollRegion.AddRect(KeyReaders) && !m_SearchMatchReveal)
		{
			continue;
		}
		if(g_Config.m_ClReivMenus)
		{
			CUIRect Rule{KeyReaders.x, KeyReaders.y - 1.0f, KeyReaders.w, 0.65f};
			Rule.Draw(ReivStyle::TEXT.WithAlpha(0.11f), IGraphics::CORNER_NONE, 0);
		}
		else
			KeyReaders.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.1f), IGraphics::CORNER_ALL, 5.0f);
		KeyReaders.Margin(2.0f, &KeyReaders);

		CUIRect Label, AddButton;
		KeyReaders.VSplitLeft(KeyReaders.w * (g_Config.m_ClReivMenus ? 0.50f : 1.0f / 3.0f), &Label, &KeyReaders);
		KeyReaders.VSplitLeft(5.0f, nullptr, &KeyReaders);
		KeyReaders.VSplitLeft(BUTTON_HEIGHT, &AddButton, &KeyReaders);
		AddButton.HSplitTop(BUTTON_HEIGHT, &AddButton, nullptr);
		KeyReaders.VSplitLeft(2.0f, nullptr, &KeyReaders);
		Label.HSplitTop(BUTTON_HEIGHT, &Label, nullptr);

		const auto SearchMatch = std::find(m_vSearchMatches.begin(), m_vSearchMatches.end(), &BindOption - m_vBindOptions.data());
		const bool SearchMatchSelected = SearchMatch != m_vSearchMatches.end() && m_CurrentSearchMatch == (int)(SearchMatch - m_vSearchMatches.begin());
		if(SearchMatchSelected && m_SearchMatchReveal)
		{
			m_SearchMatchReveal = false;
			// Scroll to reveal search match
			CUIRect ScrollTarget;
			Label.HMargin(-MARGIN, &ScrollTarget);
			m_SettingsScrollRegion.AddRect(ScrollTarget, true);
		}
		SLabelProperties LabelProps = {.m_MaxWidth = Label.w, .m_EllipsisAtEnd = BindOption.m_Group == EBindOptionGroup::CUSTOM, .m_MinimumFontSize = 9.0f};
		if(SearchMatchSelected)
		{
			LabelProps.SetColor(ColorRGBA(0.1f, 0.1f, 1.0f, 1.0f));
		}
		else if(SearchMatch != m_vSearchMatches.end())
		{
			LabelProps.SetColor(ColorRGBA(0.4f, 0.4f, 0.9f, 1.0f));
		}
		LabelProps.m_pTooltipId = BindOption.m_Group == EBindOptionGroup::CUSTOM ? &BindOption.m_TooltipButtonId : nullptr;
		const CLabelResult LabelResult = Ui()->DoLabel(&Label, BindOption.m_Group == EBindOptionGroup::CUSTOM ? BindOption.m_Command.c_str() : Localize(BindOption.m_pLabel),
			FONT_SIZE, TEXTALIGN_ML, LabelProps);
		if(BindOption.m_Group != EBindOptionGroup::CUSTOM || LabelResult.m_Truncated)
		{
			Ui()->DoButtonLogic(&BindOption.m_TooltipButtonId, 0, &Label, BUTTONFLAG_NONE);
			if(BindOption.m_Group != EBindOptionGroup::CUSTOM)
				Ui()->DoToolTip(&BindOption.m_TooltipButtonId, &Label, BindOption.m_Command.c_str(), -1.0f);
		}

		for(CBindSlotUiElement &CurrentBind : BindOption.m_vCurrentBinds)
		{
			CUIRect KeyReader;
			KeyReaders.HSplitTop(BUTTON_HEIGHT, &KeyReader, &KeyReaders);
			KeyReaders.HSplitTop(BUTTON_SPACING, nullptr, &KeyReaders);
			const bool ActivateKeyReader = BindOption.m_AddNewBindActivate && CurrentBind.m_Bind == EMPTY_BIND_SLOT;
			const CKeyBinder::CKeyReaderResult KeyReaderResult = GameClient()->m_KeyBinder.DoKeyReader(
				&CurrentBind.m_KeyReaderButton, &CurrentBind.m_KeyResetButton,
				&KeyReader, CurrentBind.m_Bind, ActivateKeyReader);
			if(ActivateKeyReader)
			{
				BindOption.m_AddNewBindActivate = false;
				// Scroll to reveal activated key reader
				CUIRect ScrollTarget;
				KeyReader.HMargin(-MARGIN, &ScrollTarget);
				m_SettingsScrollRegion.AddRect(ScrollTarget, true);
			}
			if(KeyReaderResult.m_Aborted)
			{
				BindOption.m_AddNewBind = false;
				if(CurrentBind.m_Bind == EMPTY_BIND_SLOT && (&CurrentBind - BindOption.m_vCurrentBinds.data()) > 0)
				{
					CurrentBind.m_ToBeDeleted = true;
				}
			}
			else if(KeyReaderResult.m_Bind != CurrentBind.m_Bind)
			{
				BindOption.m_AddNewBind = false;
				if(CurrentBind.m_Bind.m_Key != KEY_UNKNOWN || KeyReaderResult.m_Bind.m_Key == KEY_UNKNOWN)
				{
					UpdateBindCommand(GameClient()->m_Binds, CurrentBind.m_Bind, BindOption.m_Command, false);
				}
				if(KeyReaderResult.m_Bind.m_Key != KEY_UNKNOWN)
				{
					UpdateBindCommand(GameClient()->m_Binds, KeyReaderResult.m_Bind, BindOption.m_Command, true);
				}
			}
		}

		if(Ui()->DoButton_FontIcon(&BindOption.m_AddBindButtonContainer, FontIcon::PLUS, BindOption.m_AddNewBind ? 1 : 0, &AddButton, BUTTONFLAG_LEFT))
		{
			BindOption.m_AddNewBind = true;
			BindOption.m_AddNewBindActivate = true;
		}
	}
}

float CMenusSettingsControls::MeasureSettingsMouseHeight() const
{
	return 2.0f * (g_Config.m_ClReivMenus ? 42.0f : BUTTON_HEIGHT) + 2.0f * BUTTON_SPACING + 20.0f;
}

void CMenusSettingsControls::RenderBindVisualizer(CUIRect View)
{
	UpdateBindOptions();
	auto &Menus = GameClient()->m_Menus;
	auto &Binds = GameClient()->m_Binds;
	static CScrollRegion s_Scroll;
	static CLineInputBuffered<128> s_Search;
	static CLineInput s_Command;
	static std::vector<char> s_vCommand;
	static std::string s_Original;
	static CBindSlot s_Selected = EMPTY_BIND_SLOT;
	static int s_Mods = KeyModifier::NONE;
	static std::string s_ConfirmedDraft;
	static CButtonContainer s_aMods[4], s_aKeys[KEY_LAST], s_aaAssignments[KeyModifier::COMBINATION_COUNT][KEY_LAST];
	static CButtonContainer s_Save, s_Remove, s_Reload;
	static const int s_aModifierBits[] = {KeyModifier::CTRL, KeyModifier::ALT, KeyModifier::SHIFT, KeyModifier::GUI};
	const char *apModifiers[] = {"Ctrl", "Alt", "Shift", "GUI"};
	const auto Select = [&](int Key, int Mods) {
		s_Selected = CBindSlot(Key, Mods & ~CBinds::GetModifierMaskOfKey(Key));
		s_Original = Binds.Get(s_Selected);
		s_vCommand.assign(std::max<size_t>(4096, s_Original.size() + 1), '\0');
		s_Command.SetBuffer(s_vCommand.data(), s_vCommand.size());
		s_Command.Set(s_Original.c_str());
		s_ConfirmedDraft.clear();
	};

	CScrollRegionParams Params;
	Params.m_ScrollUnit = 46.0f;
	s_Scroll.Begin(&View, &Params);
	View.Margin(8.0f, &View);
	CUIRect Row, Search;
	View.HSplitTop(25.0f, &Row, &View);
	Row.VSplitRight(std::max(100.0f, Row.w * 0.52f), &Row, &Search);
	s_Scroll.AddRect(Search);
	Ui()->DoEditBox_Search(&s_Search, &Search, 12.0f, !Ui()->IsPopupOpen());
	const char *pSearch = s_Search.GetString();
	const auto Matches = [&](const char *pKeyName, const char *pCommand) {
		if(!pSearch[0] || str_find_nocase(pKeyName, pSearch) || str_find_nocase(pCommand, pSearch))
			return true;
		for(const auto &Option : m_vBindOptions)
			if(!Option.m_Command.empty() && str_find_nocase(pCommand, Option.m_Command.c_str()) && Option.MatchesSearch(pSearch))
				return true;
		return false;
	};
	for(int Index = 0; Index < 4; ++Index)
	{
		CUIRect Part;
		Row.VSplitLeft(Row.w / (4 - Index), &Part, &Row);
		Part.VMargin(1.0f, &Part);
		const int Bit = 1 << s_aModifierBits[Index];
		if(Menus.DoButton_Menu(&s_aMods[Index], apModifiers[Index], s_Mods & Bit, &Part))
		{
			s_Mods ^= Bit;
			if(s_Selected != EMPTY_BIND_SLOT)
				Select(s_Selected.m_Key, s_Mods);
		}
	}

	struct CKeyCap
	{
		int m_Key;
		const char *m_pLabel;
		float m_Units = 1.0f;
	};
	static constexpr CKeyCap aaMain[][16] = {
		{{KEY_ESCAPE, "Esc"}, {KEY_F1, "F1"}, {KEY_F2, "F2"}, {KEY_F3, "F3"}, {KEY_F4, "F4"}, {KEY_F5, "F5"}, {KEY_F6, "F6"}, {KEY_F7, "F7"}, {KEY_F8, "F8"}, {KEY_F9, "F9"}, {KEY_F10, "F10"}, {KEY_F11, "F11"}, {KEY_F12, "F12"}},
		{{KEY_GRAVE, "`"}, {KEY_1, "1"}, {KEY_2, "2"}, {KEY_3, "3"}, {KEY_4, "4"}, {KEY_5, "5"}, {KEY_6, "6"}, {KEY_7, "7"}, {KEY_8, "8"}, {KEY_9, "9"}, {KEY_0, "0"}, {KEY_MINUS, "-"}, {KEY_EQUALS, "="}, {KEY_BACKSPACE, "⌫", 2}},
		{{KEY_TAB, "Tab", 1.5f}, {KEY_Q, "Q"}, {KEY_W, "W"}, {KEY_E, "E"}, {KEY_R, "R"}, {KEY_T, "T"}, {KEY_Y, "Y"}, {KEY_U, "U"}, {KEY_I, "I"}, {KEY_O, "O"}, {KEY_P, "P"}, {KEY_LEFTBRACKET, "["}, {KEY_RIGHTBRACKET, "]"}, {KEY_BACKSLASH, "\\", 1.5f}},
		{{KEY_CAPSLOCK, "Caps", 1.75f}, {KEY_A, "A"}, {KEY_S, "S"}, {KEY_D, "D"}, {KEY_F, "F"}, {KEY_G, "G"}, {KEY_H, "H"}, {KEY_J, "J"}, {KEY_K, "K"}, {KEY_L, "L"}, {KEY_SEMICOLON, ";"}, {KEY_APOSTROPHE, "'"}, {KEY_RETURN, "Enter", 2.25f}},
		{{KEY_LSHIFT, "Shift", 2.25f}, {KEY_Z, "Z"}, {KEY_X, "X"}, {KEY_C, "C"}, {KEY_V, "V"}, {KEY_B, "B"}, {KEY_N, "N"}, {KEY_M, "M"}, {KEY_COMMA, ","}, {KEY_PERIOD, "."}, {KEY_SLASH, "/"}, {KEY_RSHIFT, "Shift", 2.75f}},
		{{KEY_LCTRL, "Ctrl", 1.25f}, {KEY_LGUI, "Win", 1.25f}, {KEY_LALT, "Alt", 1.25f}, {KEY_SPACE, "Space", 6.25f}, {KEY_RALT, "Alt", 1.25f}, {KEY_RGUI, "Win", 1.25f}, {KEY_APPLICATION, "Menu", 1.25f}, {KEY_RCTRL, "Ctrl", 1.25f}},
	};
	static constexpr CKeyCap aaNav[][3] = {
		{{KEY_PRINTSCREEN, "Prt"}, {KEY_SCROLLLOCK, "Scr"}, {KEY_PAUSE, "Pause"}},
		{{KEY_INSERT, "Ins"}, {KEY_HOME, "Home"}, {KEY_PAGEUP, "PgUp"}},
		{{KEY_DELETE, "Del"}, {KEY_END, "End"}, {KEY_PAGEDOWN, "PgDn"}},
		{},
		{{KEY_UNKNOWN, ""}, {KEY_UP, "↑"}},
		{{KEY_LEFT, "←"}, {KEY_DOWN, "↓"}, {KEY_RIGHT, "→"}},
	};
	static constexpr CKeyCap aaPad[][4] = {
		{},
		{{KEY_NUMLOCKCLEAR, "Num"}, {KEY_KP_DIVIDE, "/"}, {KEY_KP_MULTIPLY, "*"}, {KEY_KP_MINUS, "-"}},
		{{KEY_KP_7, "7"}, {KEY_KP_8, "8"}, {KEY_KP_9, "9"}, {KEY_KP_PLUS, "+"}},
		{{KEY_KP_4, "4"}, {KEY_KP_5, "5"}, {KEY_KP_6, "6"}},
		{{KEY_KP_1, "1"}, {KEY_KP_2, "2"}, {KEY_KP_3, "3"}, {KEY_KP_ENTER, "Ent"}},
		{{KEY_KP_0, "0", 2}, {KEY_KP_PERIOD, "."}},
	};
	const auto Key = [&](const CKeyCap &Cap, CUIRect Rect) {
		if(Cap.m_Key == KEY_UNKNOWN || !Cap.m_pLabel || s_Scroll.RectClipped(Rect))
			return;
		const int Mods = s_Mods & ~CBinds::GetModifierMaskOfKey(Cap.m_Key);
		const char *pBind = Binds.Get(Cap.m_Key, Mods);
		const bool Selected = s_Selected == CBindSlot(Cap.m_Key, Mods);
		char aName[128];
		Binds.GetKeyBindName(Cap.m_Key, Mods, aName, sizeof(aName));
		const bool Match = Matches(aName, pBind);
		Rect.Margin(1.0f, &Rect);
		const ColorRGBA Tint = Selected ? ReivStyle::MINT : pBind[0] ? ReivStyle::SELECTION :
									       ReivStyle::SURFACE_LIGHT;
		Rect.Draw(Tint.WithAlpha(Match ? 0.94f : 0.25f), IGraphics::CORNER_ALL, 3.0f);
		const float Font = std::clamp(Rect.w * 0.27f, 5.0f, 10.0f);
		const bool Clicked = Ui()->DoButtonLogic(&s_aKeys[Cap.m_Key], 0, &Rect, BUTTONFLAG_LEFT) != 0;
		TextRender()->TextColor((Selected ? ReivStyle::SURFACE : ReivStyle::TEXT).WithAlpha(Match ? 1.0f : 0.50f));
		Ui()->DoLabel(&Rect, Cap.m_pLabel, Font, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		if(Clicked)
			Select(Cap.m_Key, Mods);
		if(pBind[0])
			Ui()->DoToolTip(&s_aKeys[Cap.m_Key], &Rect, pBind);
	};
	const float Unit = std::min(View.w / 23.0f, 34.0f);
	const float KeyHeight = std::clamp(Unit * 0.76f, 16.0f, 24.0f);
	View.HSplitTop(7.0f, nullptr, &View);
	for(int Index = 0; Index < 6; ++Index)
	{
		View.HSplitTop(KeyHeight, &Row, &View);
		s_Scroll.AddRect(Row);
		const auto Caps = [&](const auto &aCaps, float X) {
			for(const auto &Cap : aCaps)
			{
				Key(Cap, {X, Row.y, Unit * Cap.m_Units, KeyHeight});
				X += Unit * Cap.m_Units;
			}
		};
		Caps(aaMain[Index], Row.x);
		Caps(aaNav[Index], Row.x + Unit * 15.5f);
		Caps(aaPad[Index], Row.x + Unit * 19.0f);
	}
	View.HSplitTop(10.0f, nullptr, &View);
	View.HSplitTop(KeyHeight * 4.0f, &Row, &View);
	s_Scroll.AddRect(Row);
	const CUIRect Mouse{Row.x + 2.0f, Row.y + 2.0f, KeyHeight * 4.0f, Row.h - 4.0f};
	if(!s_Scroll.RectClipped(Mouse))
		Mouse.Draw(ReivStyle::SURFACE.WithAlpha(0.90f), IGraphics::CORNER_ALL, Mouse.h * 0.35f);
	const auto MouseKey = [&](int Code, const char *pLabel, int Column, int Line) {
		Key({Code, pLabel}, {Mouse.x + 6.0f + Column * (Mouse.w - 12.0f) / 3.0f,
					    Mouse.y + 5.0f + Line * (Mouse.h - 10.0f) / 4.0f, (Mouse.w - 12.0f) / 3.0f, (Mouse.h - 10.0f) / 4.0f});
	};
	MouseKey(KEY_MOUSE_1, "L", 0, 0);
	MouseKey(KEY_MOUSE_WHEEL_UP, "↑", 1, 0);
	MouseKey(KEY_MOUSE_2, "R", 2, 0);
	MouseKey(KEY_MOUSE_4, "4", 0, 1);
	MouseKey(KEY_MOUSE_3, "M", 1, 1);
	MouseKey(KEY_MOUSE_5, "5", 2, 1);
	MouseKey(KEY_MOUSE_6, "6", 0, 2);
	MouseKey(KEY_MOUSE_WHEEL_DOWN, "↓", 1, 2);
	MouseKey(KEY_MOUSE_7, "7", 2, 2);
	MouseKey(KEY_MOUSE_8, "8", 0, 3);
	MouseKey(KEY_MOUSE_9, "9", 2, 3);

	CUIRect Edit = Row;
	Edit.VSplitLeft(Mouse.w + 15.0f, nullptr, &Edit);
	if(s_Selected != EMPTY_BIND_SLOT)
	{
		char aKeyName[128];
		Binds.GetKeyBindName(s_Selected.m_Key, s_Selected.m_ModifierMask, aKeyName, sizeof(aKeyName));
		CUIRect Label, Input, Buttons, Notice;
		Edit.HSplitTop(KeyHeight, &Label, &Edit);
		Ui()->DoLabel(&Label, aKeyName, 13.0f, TEXTALIGN_ML);
		Edit.HSplitTop(KeyHeight, &Input, &Edit);
		Ui()->DoEditBox(&s_Command, &Input, 11.0f);
		Edit.HSplitTop(KeyHeight, &Buttons, &Edit);
		Edit.HSplitTop(KeyHeight, &Notice, &Edit);
		const std::string Actual = Binds.Get(s_Selected);
		const bool ChangedOutside = Actual != s_Original;
		CUIRect Save, Remove, Reload;
		Buttons.VSplitMid(&Save, &Buttons, 3.0f);
		Buttons.VSplitMid(&Remove, &Reload, 3.0f);
		if(ChangedOutside)
		{
			s_ConfirmedDraft.clear();
			Ui()->DoLabel(&Notice, Localize("The bind changed. Reload it before editing."), 10.0f, TEXTALIGN_ML);
			if(Menus.DoButton_Menu(&s_Reload, Localize("Reload"), 0, &Reload))
				Select(s_Selected.m_Key, s_Selected.m_ModifierMask);
		}
		else
		{
			const char *pDraft = s_Command.GetString();
			if(s_ConfirmedDraft != pDraft)
				s_ConfirmedDraft.clear();
			if(*pDraft && Actual != pDraft &&
				Menus.DoButton_Menu(&s_Save, Actual.empty() ? Localize("Save") : Localize("Replace bind"), 0, &Save))
			{
				if(Actual.empty() || s_ConfirmedDraft == pDraft)
				{
					Binds.Bind(s_Selected.m_Key, pDraft, false, s_Selected.m_ModifierMask);
					Select(s_Selected.m_Key, s_Selected.m_ModifierMask);
				}
				else
					s_ConfirmedDraft = pDraft;
			}
			if(!Actual.empty() && Menus.DoButton_Menu(&s_Remove, Localize("Remove bind"), 0, &Remove))
			{
				Binds.Bind(s_Selected.m_Key, "", false, s_Selected.m_ModifierMask);
				Select(s_Selected.m_Key, s_Selected.m_ModifierMask);
			}
			if(!s_ConfirmedDraft.empty())
				Ui()->DoLabel(&Notice, Localize("Press Replace again to overwrite this binding."), 10.0f, TEXTALIGN_ML);
			else if(Actual.empty() && s_Selected.m_ModifierMask && Binds.Get(s_Selected.m_Key, KeyModifier::NONE)[0])
				Ui()->DoLabel(&Notice, Localize("This key also has an unmodified binding."), 10.0f, TEXTALIGN_ML);
		}
	}
	else
		Ui()->DoLabel(&Edit, Localize("Select a key or mouse button to edit its bind"), 12.0f, TEXTALIGN_ML);

	View.HSplitTop(26.0f, &Row, &View);
	s_Scroll.AddRect(Row);
	Ui()->DoLabel(&Row, Localize("Assigned commands"), 15.0f, TEXTALIGN_ML);
	for(int Mods = 0; Mods < KeyModifier::COMBINATION_COUNT; ++Mods)
		for(int Id = KEY_FIRST; Id < KEY_LAST; ++Id)
		{
			const char *pBind = Binds.Get(Id, Mods);
			if(!*pBind)
				continue;
			char aKeyName[128];
			Binds.GetKeyBindName(Id, Mods, aKeyName, sizeof(aKeyName));
			if(!Matches(aKeyName, pBind))
				continue;
			View.HSplitTop(21.0f, &Row, &View);
			if(!s_Scroll.AddRect(Row))
				continue;
			CUIRect KeyRect, CommandRect;
			Row.VSplitLeft(std::min(Row.w * 0.25f, 120.0f), &KeyRect, &CommandRect);
			if(Menus.DoButton_Menu(&s_aaAssignments[Mods][Id], aKeyName, s_Selected == CBindSlot(Id, Mods), &KeyRect))
			{
				s_Mods = Mods;
				Select(Id, Mods);
				s_Scroll.AddRect(Mouse, true);
			}
			CommandRect.VMargin(4.0f, &CommandRect);
			SLabelProperties LabelProps;
			LabelProps.m_EllipsisAtEnd = true;
			Ui()->DoLabel(&CommandRect, pBind, 10.0f, TEXTALIGN_ML, LabelProps);
		}
	s_Scroll.End();
}

void CMenusSettingsControls::RenderSettingsMouse(CUIRect View)
{
	static CLineInputBuffered<16> s_GameInput, s_MenuInput;
	const auto Sensitivity = [&](int &Value, CLineInputBuffered<16> &Input, const char *pLabel) {
		CUIRect Row, Field, Label;
		if(g_Config.m_ClReivMenus)
		{
			Row = ReivStyle::Bay::SettingRow(View);
			Row.HMargin(9.0f, &Row);
			Row.VSplitMid(&Label, &Row, 12.0f);
		}
		else
		{
			View.HSplitTop(BUTTON_HEIGHT, &Row, &View);
			Row.VSplitLeft(std::min(Row.w * 0.52f, TextRender()->TextWidth(11.0f, pLabel) + 8.0f), &Label, &Row);
		}
		Ui()->DoLabel(&Label, pLabel, g_Config.m_ClReivMenus ? 14.0f : 11.0f, TEXTALIGN_ML);
		Row.VSplitLeft(58.0f, &Field, &Row);
		Row.VSplitLeft(6.0f, nullptr, &Row);
		if(!Input.IsActive())
		{
			char aValue[16];
			str_format(aValue, sizeof(aValue), "%d", Value);
			Input.Set(aValue);
		}
		if(Ui()->DoEditBox(&Input, &Field, 12.0f))
		{
			int Parsed;
			if(str_toint(Input.GetString(), &Parsed))
				Value = std::clamp(Parsed, 1, 700000);
		}
		const auto &Scale = CUi::ms_LogarithmicScrollbarScale;
		const float Position = Scale.ToRelative(std::clamp(Value, 1, 10000), 1, 10000);
		const float Next = Ui()->DoScrollbarH(&Value, &Row, Position);
		if(Next != Position)
			Value = Scale.ToAbsolute(Next, 1, 10000);
	};
	Sensitivity(g_Config.m_InpMousesens, s_GameInput, Localize("Ingame mouse sens."));
	View.HSplitTop(BUTTON_SPACING, nullptr, &View);
	Sensitivity(g_Config.m_UiMousesens, s_MenuInput, Localize("UI mouse sens."));
	View.HSplitTop(BUTTON_SPACING, nullptr, &View);
	SLabelProperties Hint;
	if(g_Config.m_ClReivMenus)
		Hint.SetColor(ReivStyle::MUTED);
	Ui()->DoLabel(&View, Localize("Type a value up to 700,000 in the field."), g_Config.m_ClReivMenus ? 11.0f : 9.0f, TEXTALIGN_ML, Hint);
}

float CMenusSettingsControls::MeasureSettingsJoystickHeight() const
{
	int NumOptions = 1; // expandable header
	if(g_Config.m_InpControllerEnable)
	{
		NumOptions++; // message or joystick name/selection
		if(Input()->NumJoysticks() > 0)
		{
			NumOptions += 3; // mode, ui sens, tolerance
			if(!g_Config.m_InpControllerAbsolute)
				NumOptions++; // ingame sens
			NumOptions += Input()->GetActiveJoystick()->GetNumAxes() + 1; // axis selection + header
		}
	}
	return NumOptions * (BUTTON_HEIGHT + BUTTON_SPACING) + (NumOptions == 1 ? 0.0f : BUTTON_SPACING);
}

void CMenusSettingsControls::RenderSettingsJoystick(CUIRect View)
{
	CUIRect Button;
	View.HSplitTop(BUTTON_SPACING, nullptr, &View);
	View.HSplitTop(BUTTON_HEIGHT, &Button, &View);
	const bool WasJoystickEnabled = g_Config.m_InpControllerEnable;
	if(GameClient()->m_Menus.DoButton_CheckBox(&g_Config.m_InpControllerEnable, Localize("Enable controller"), g_Config.m_InpControllerEnable, &Button))
	{
		g_Config.m_InpControllerEnable ^= 1;
	}
	if(!WasJoystickEnabled) // Use old value because this was used to allocate the available height
	{
		return;
	}

	const int NumJoysticks = Input()->NumJoysticks();
	if(NumJoysticks > 0)
	{
		// show joystick device selection if more than one available or just the joystick name if there is only one
		{
			CUIRect JoystickDropDown;
			View.HSplitTop(BUTTON_SPACING, nullptr, &View);
			View.HSplitTop(BUTTON_HEIGHT, &JoystickDropDown, &View);
			if(NumJoysticks > 1)
			{
				std::vector<std::string> vJoystickNames;
				std::vector<const char *> vpJoystickNames;
				vJoystickNames.resize(NumJoysticks);
				vpJoystickNames.resize(NumJoysticks);

				for(int i = 0; i < NumJoysticks; ++i)
				{
					char aJoystickName[256];
					str_format(aJoystickName, sizeof(aJoystickName), "%s %d: %s", Localize("Controller"), i, Input()->GetJoystick(i)->GetName());
					vJoystickNames[i] = aJoystickName;
					vpJoystickNames[i] = vJoystickNames[i].c_str();
				}

				const int CurrentJoystick = Input()->GetActiveJoystick()->GetIndex();
				const int NewJoystick = Ui()->DoDropDown(&JoystickDropDown, CurrentJoystick, vpJoystickNames.data(), vpJoystickNames.size(), m_JoystickDropDownState);
				if(NewJoystick != CurrentJoystick)
				{
					Input()->SetActiveJoystick(NewJoystick);
				}
			}
			else
			{
				char aBuf[256];
				str_format(aBuf, sizeof(aBuf), "%s 0: %s", Localize("Controller"), Input()->GetJoystick(0)->GetName());
				Ui()->DoLabel(&JoystickDropDown, aBuf, FONT_SIZE, TEXTALIGN_ML);
			}
		}

		const bool WasAbsolute = g_Config.m_InpControllerAbsolute;
		GameClient()->m_Menus.DoLine_RadioMenu(View, Localize("Ingame controller mode"),
			m_vJoystickIngameModeButtonContainers,
			{Localize("Relative", "Ingame controller mode"), Localize("Absolute", "Ingame controller mode")},
			{0, 1},
			g_Config.m_InpControllerAbsolute);

		if(!WasAbsolute) // Use old value because this was used to allocate the available height
		{
			View.HSplitTop(BUTTON_SPACING, nullptr, &View);
			View.HSplitTop(BUTTON_HEIGHT, &Button, &View);
			Ui()->DoScrollbarOption(&g_Config.m_InpControllerSens, &g_Config.m_InpControllerSens, &Button, Localize("Ingame controller sens."), 1, 500,
				&CUi::ms_LogarithmicScrollbarScale, CUi::SCROLLBAR_OPTION_NOCLAMPVALUE);
		}

		View.HSplitTop(BUTTON_SPACING, nullptr, &View);
		View.HSplitTop(BUTTON_HEIGHT, &Button, &View);
		Ui()->DoScrollbarOption(&g_Config.m_UiControllerSens, &g_Config.m_UiControllerSens, &Button, Localize("UI controller sens."), 1, 500,
			&CUi::ms_LogarithmicScrollbarScale, CUi::SCROLLBAR_OPTION_NOCLAMPVALUE);

		View.HSplitTop(BUTTON_SPACING, nullptr, &View);
		View.HSplitTop(BUTTON_HEIGHT, &Button, &View);
		Ui()->DoScrollbarOption(&g_Config.m_InpControllerTolerance, &g_Config.m_InpControllerTolerance, &Button, Localize("Controller jitter tolerance"), 0, 50);

		View.HSplitTop(BUTTON_SPACING, nullptr, &View);
		if(m_SettingsScrollRegion.AddRect(View))
		{
			View.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.1f), IGraphics::CORNER_ALL, 5.0f);
			RenderJoystickAxisPicker(View);
		}
	}
	else
	{
		View.HSplitTop(View.h - BUTTON_HEIGHT, nullptr, &View);
		View.HSplitTop(BUTTON_HEIGHT, &Button, &View);
		Ui()->DoLabel(&Button, Localize("No controller found. Plug in a controller."), FONT_SIZE, TEXTALIGN_ML);
	}
}

void CMenusSettingsControls::RenderJoystickAxisPicker(CUIRect View)
{
	const float AxisWidth = 0.2f * View.w;
	const float StatusWidth = 0.4f * View.w;
	const float AimBindWidth = 90.0f;
	const float SpacingV = (View.w - AxisWidth - StatusWidth - AimBindWidth) / 2.0f;

	CUIRect Row, Axis, Status, AimBind;
	View.HSplitTop(BUTTON_SPACING, nullptr, &View);
	View.HSplitTop(BUTTON_HEIGHT, &Row, &View);
	Row.VSplitLeft(AxisWidth, &Axis, &Row);
	Row.VSplitLeft(SpacingV, nullptr, &Row);
	Row.VSplitLeft(StatusWidth, &Status, &Row);
	Row.VSplitLeft(SpacingV, nullptr, &Row);
	Row.VSplitLeft(AimBindWidth, &AimBind, &Row);

	Ui()->DoLabel(&Axis, Localize("Axis"), FONT_SIZE, TEXTALIGN_MC);
	Ui()->DoLabel(&Status, Localize("Status"), FONT_SIZE, TEXTALIGN_MC);
	Ui()->DoLabel(&AimBind, Localize("Aim bind"), FONT_SIZE, TEXTALIGN_MC);

	IInput::IJoystick *pJoystick = Input()->GetActiveJoystick();
	for(int i = 0; i < std::min(pJoystick->GetNumAxes(), (int)NUM_JOYSTICK_AXES); i++)
	{
		View.HSplitTop(BUTTON_SPACING, nullptr, &View);
		View.HSplitTop(BUTTON_HEIGHT, &Row, &View);
		if(!m_SettingsScrollRegion.AddRect(Row))
		{
			continue;
		}
		Row.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.1f), IGraphics::CORNER_ALL, 5.0f);
		Row.VSplitLeft(AxisWidth, &Axis, &Row);
		Row.VSplitLeft(SpacingV, nullptr, &Row);
		Row.VSplitLeft(StatusWidth, &Status, &Row);
		Row.VSplitLeft(SpacingV, nullptr, &Row);
		Row.VSplitLeft(AimBindWidth, &AimBind, &Row);

		const bool Active = g_Config.m_InpControllerX == i || g_Config.m_InpControllerY == i;

		// Axis label
		char aLabel[16];
		str_format(aLabel, sizeof(aLabel), "%d", i + 1);
		SLabelProperties LabelProps;
		if(!Active)
		{
			LabelProps.SetColor(ColorRGBA(0.7f, 0.7f, 0.7f, 1.0f));
		}
		Ui()->DoLabel(&Axis, aLabel, FONT_SIZE, TEXTALIGN_MC, LabelProps);

		// Axis status
		Status.HMargin(7.0f, &Status);
		RenderJoystickBar(&Status, (pJoystick->GetAxisValue(i) + 1.0f) / 2.0f, g_Config.m_InpControllerTolerance / 50.0f, Active);

		// Bind to X/Y
		CUIRect AimBindX, AimBindY;
		AimBind.VSplitMid(&AimBindX, &AimBindY);
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_aaJoystickAxisCheckboxIds[i][0], "X", g_Config.m_InpControllerX == i, &AimBindX))
		{
			if(g_Config.m_InpControllerY == i)
				g_Config.m_InpControllerY = g_Config.m_InpControllerX;
			g_Config.m_InpControllerX = i;
		}
		if(GameClient()->m_Menus.DoButton_CheckBox(&m_aaJoystickAxisCheckboxIds[i][1], "Y", g_Config.m_InpControllerY == i, &AimBindY))
		{
			if(g_Config.m_InpControllerX == i)
				g_Config.m_InpControllerX = g_Config.m_InpControllerY;
			g_Config.m_InpControllerY = i;
		}
	}
}

void CMenusSettingsControls::RenderJoystickBar(const CUIRect *pRect, float Current, float Tolerance, bool Active)
{
	CUIRect Handle;
	pRect->VSplitLeft(pRect->h, &Handle, nullptr); // Slider size
	Handle.x += (pRect->w - Handle.w) * Current;

	pRect->Draw(ColorRGBA(1.0f, 1.0f, 1.0f, Active ? 0.25f : 0.125f), IGraphics::CORNER_ALL, pRect->h / 2.0f);

	CUIRect ToleranceArea = *pRect;
	ToleranceArea.w *= Tolerance;
	ToleranceArea.x += (pRect->w - ToleranceArea.w) / 2.0f;
	const ColorRGBA ToleranceColor = Active ? ColorRGBA(0.8f, 0.35f, 0.35f, 1.0f) : ColorRGBA(0.7f, 0.5f, 0.5f, 1.0f);
	ToleranceArea.Draw(ToleranceColor, IGraphics::CORNER_ALL, ToleranceArea.h / 2.0f);

	const ColorRGBA SliderColor = Active ? ColorRGBA(0.95f, 0.95f, 0.95f, 1.0f) : ColorRGBA(0.8f, 0.8f, 0.8f, 1.0f);
	Handle.Draw(SliderColor, IGraphics::CORNER_ALL, Handle.h / 2.0f);
}

void CMenus::ResetSettingsControls()
{
	GameClient()->m_Binds.SetDefaults();

	g_Config.m_InpMousesens = 200;
	g_Config.m_UiMousesens = 200;

	g_Config.m_InpControllerEnable = 0;
	g_Config.m_InpControllerGUID[0] = '\0';
	g_Config.m_InpControllerAbsolute = 0;
	g_Config.m_InpControllerSens = 100;
	g_Config.m_InpControllerX = 0;
	g_Config.m_InpControllerY = 1;
	g_Config.m_InpControllerTolerance = 5;
	g_Config.m_UiControllerSens = 100;
}
