// Главный экран: кнопки, карточки профиля и последнего сервера, переходы между экранами.

/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
#include "menus_start.h"

#include "sounds.h"

#include <base/net.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client/updater.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/image.h>
#include <engine/keys.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/sound.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/client_data.h>

#include <game/client/animstate.h>
#include <game/client/gameclient.h>
#include <game/client/reiv_bay.h>
#include <game/client/reiv_style.h>
#include <game/client/render.h>
#include <game/client/ui.h>
#include <game/client/ui_animation.h>
#include <game/localization.h>
#include <game/version.h>

#include <algorithm>
#include <chrono>

void CMenusStart::RenderClassicStartMenu(CUIRect MainView)
{
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_START);

	// render logo
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_BANNER].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);
	IGraphics::CQuadItem QuadItem(MainView.w / 2 - 170, 60, 360, 103);
	Graphics()->QuadsDrawTL(&QuadItem, 1);
	Graphics()->QuadsEnd();

	const float Rounding = 10.0f;
	const float VMargin = MainView.w / 2 - 190.0f;

	CUIRect Button;
	int NewPage = -1;

	CUIRect ExtMenu;
	MainView.VSplitLeft(30.0f, nullptr, &ExtMenu);
	ExtMenu.VSplitLeft(100.0f, &ExtMenu, nullptr);

	ExtMenu.HSplitBottom(20.0f, &ExtMenu, &Button);
	static CButtonContainer s_DiscordButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_DiscordButton, Localize("Discord"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
	{
		Client()->ViewLink("https://discord.gg/DrB3kbsxfj");
	}

	ExtMenu.HSplitBottom(5.0f, &ExtMenu, nullptr); // little space
	ExtMenu.HSplitBottom(20.0f, &ExtMenu, &Button);
	static CButtonContainer s_LearnButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_LearnButton, Localize("Learn"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
	{
		Client()->ViewLink(Localize("https://wiki.ddnet.org/"));
	}

	ExtMenu.HSplitBottom(5.0f, &ExtMenu, nullptr); // little space
	ExtMenu.HSplitBottom(20.0f, &ExtMenu, &Button);
	static CButtonContainer s_TutorialButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_TutorialButton, Localize("Tutorial"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
	{
		GameClient()->m_Menus.JoinTutorial();
	}

	ExtMenu.HSplitBottom(5.0f, &ExtMenu, nullptr); // little space
	ExtMenu.HSplitBottom(20.0f, &ExtMenu, &Button);
	static CButtonContainer s_WebsiteButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_WebsiteButton, Localize("Website"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
	{
		Client()->ViewLink("https://ddnet.org/");
	}

	ExtMenu.HSplitBottom(5.0f, &ExtMenu, nullptr); // little space
	ExtMenu.HSplitBottom(20.0f, &ExtMenu, &Button);
	static CButtonContainer s_NewsButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_NewsButton, Localize("News"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, g_Config.m_UiUnreadNews ? ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_N))
		NewPage = CMenus::PAGE_NEWS;

	CUIRect Menu;
	MainView.VMargin(VMargin, &Menu);
	Menu.HSplitBottom(25.0f, &Menu, nullptr);

	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_QuitButton;
	bool UsedEscape = false;
	if(GameClient()->m_Menus.DoButton_Menu(&s_QuitButton, Localize("Quit"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || (UsedEscape = Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE)) || CheckHotKey(KEY_Q))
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

	Menu.HSplitBottom(100.0f, &Menu, nullptr);
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_SettingsButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_SettingsButton, Localize("Settings"), 0, &Button, BUTTONFLAG_LEFT, g_Config.m_ClShowStartMenuImages ? "settings" : nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_S))
		NewPage = CMenus::PAGE_SETTINGS;

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_LocalServerButton;

	const char *pLocalServerImage = g_Config.m_ClShowStartMenuImages ? "local_server" : nullptr;
	const bool LocalServerRunning = GameClient()->m_LocalServer.IsServerRunning();
	if(LocalServerRunning)
	{
		// Split in the middle of the label area, the image is rendered on the right
		CUIRect JoinButton, StopButton;
		const float ImageWidth = pLocalServerImage == nullptr ? 0.0f : Button.h * CMenus::BUTTON_IMAGE_WIDTH_FACTOR;
		Button.VSplitLeft((Button.w - ImageWidth) / 2.0f, &JoinButton, &StopButton);
		if(GameClient()->m_Menus.DoButton_Menu(&s_LocalServerButton, Localize("Join"), 0, &JoinButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_L, Rounding, 0.5f, ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_J))
		{
			GameClient()->m_LocalServer.Connect();
		}
		static CButtonContainer s_StopServerButton;
		if(GameClient()->m_Menus.DoButton_Menu(&s_StopServerButton, Localize("Stop server"), 0, &StopButton, BUTTONFLAG_LEFT, pLocalServerImage, IGraphics::CORNER_R, Rounding, 0.5f, ColorRGBA(1.0f, 0.0f, 0.0f, 0.25f), &s_LocalServerButton) || CheckHotKey(KEY_R))
		{
			GameClient()->m_LocalServer.KillServer();
		}
	}
	else if(GameClient()->m_Menus.DoButton_Menu(&s_LocalServerButton, Localize("Run server"), 0, &Button, BUTTONFLAG_LEFT, pLocalServerImage, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_R))
	{
		GameClient()->m_LocalServer.RunServer({});
	}

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_MapEditorButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_MapEditorButton, Localize("Editor"), 0, &Button, BUTTONFLAG_LEFT, g_Config.m_ClShowStartMenuImages ? "editor" : nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, GameClient()->Editor()->HasUnsavedData() ? ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_E))
	{
		g_Config.m_ClEditor = 1;
		Input()->MouseModeRelative();
	}

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_DemoButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_DemoButton, Localize("Demos"), 0, &Button, BUTTONFLAG_LEFT, g_Config.m_ClShowStartMenuImages ? "demos" : nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_D))
	{
		NewPage = CMenus::PAGE_DEMOS;
	}

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_PlayButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_PlayButton, Localize("Play", "Start menu"), 0, &Button, BUTTONFLAG_LEFT, g_Config.m_ClShowStartMenuImages ? "play_game" : nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || CheckHotKey(KEY_P))
	{
		NewPage = g_Config.m_UiPage >= CMenus::PAGE_INTERNET && g_Config.m_UiPage <= CMenus::PAGE_FAVORITE_COMMUNITY_5 ? g_Config.m_UiPage : CMenus::PAGE_INTERNET;
	}

	// render version
	CUIRect CurVersion, ConsoleButton;
	MainView.HSplitBottom(45.0f, nullptr, &CurVersion);
	CurVersion.VSplitRight(40.0f, &CurVersion, nullptr);
	CurVersion.HSplitTop(20.0f, &ConsoleButton, &CurVersion);
	CurVersion.HSplitTop(5.0f, nullptr, &CurVersion);
	ConsoleButton.VSplitRight(40.0f, nullptr, &ConsoleButton);
	Ui()->DoLabel(&CurVersion, GAME_RELEASE_VERSION, 14.0f, TEXTALIGN_MR);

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
	if(str_comp(Client()->LatestVersion(), "0") != 0)
	{
		CUIRect DownloadButton;
		VersionUpdate.VSplitRight(100.0f, &VersionUpdate, &DownloadButton);
		VersionUpdate.VSplitRight(10.0f, &VersionUpdate, nullptr);

		static CButtonContainer s_DownloadButton;
		if(GameClient()->m_Menus.DoButton_Menu(&s_DownloadButton, Localize("Download"), 0, &DownloadButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Client()->ViewLink("https://ddnet.org/downloads/");
		}

		char aBuf[64];
		str_format(aBuf, sizeof(aBuf), Localize("DDNet %s is out!"), Client()->LatestVersion());
		SLabelProperties UpdateLabelProps;
		UpdateLabelProps.SetColor(ColorRGBA(1.0f, 0.4f, 0.4f, 1.0f));
		Ui()->DoLabel(&VersionUpdate, aBuf, 14.0f, TEXTALIGN_ML, UpdateLabelProps);
	}
#endif

	if(NewPage != -1)
	{
		GameClient()->m_Menus.SetShowStart(false);
		GameClient()->m_Menus.SetMenuPage(NewPage);
	}
}

void CMenusStart::RenderStartMenu(CUIRect MainView, bool Backdrop, const CUIRect *pProfileMorph)
{
	if(!g_Config.m_ClReivMenus)
	{
		RenderClassicStartMenu(MainView);
		return;
	}
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_START);
	MainView = *Ui()->Screen();
	const float Opacity = Ui()->m_DrawOpacity;
	const auto Now = time_get_nanoseconds();
	const bool Animated = !Backdrop && UiAnimation::Enabled();

	CUIRect Content, Left, Right;
	MainView.Margin(26.0f, &Content);
	Content.VSplitLeft(std::min(245.0f, Content.w * 0.40f), &Left, nullptr);
	Left.x += std::min(32.0f, Content.w * 0.03f);
	Content.VSplitRight(std::min(230.0f, Content.w * 0.36f), nullptr, &Right);

	const auto ScaleRect = [](const CUIRect &Rect, float Scale) {
		CUIRect Scaled;
		Rect.VMargin(Rect.w * (1.0f - Scale) * 0.5f, &Scaled);
		Scaled.HMargin(Rect.h * (1.0f - Scale) * 0.5f, &Scaled);
		return Scaled;
	};
	const auto Label = [&](const CUIRect &Rect, const char *pText, float Size, ColorRGBA Color, int Align = TEXTALIGN_ML) {
		SLabelProperties Props;
		Props.SetColor(Color.WithMultipliedAlpha(Opacity));
		Props.m_MaxWidth = Rect.w;
		Props.m_EllipsisAtEnd = true;
		const unsigned PreviousFlags = TextRender()->GetRenderFlags();
		const bool Dark = Color.r < 0.1f && Color.g < 0.2f && Color.b < 0.25f;
		const auto Outline = TextRender()->GetTextOutlineColor();
		if(Dark)
		{
			TextRender()->TextOutlineColor(Outline.WithAlpha(0.0f));
			TextRender()->SetRenderFlags(PreviousFlags & ~(TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | TEXT_RENDER_FLAG_SMOOTH_SCALE));
		}
		else
			TextRender()->SetRenderFlags(PreviousFlags | TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | TEXT_RENDER_FLAG_SMOOTH_SCALE);
		Ui()->DoLabel(&Rect, pText, Size, Align, Props);
		if(Dark)
			TextRender()->TextOutlineColor(Outline);
		TextRender()->SetRenderFlags(PreviousFlags);
	};
	constexpr unsigned IconFlags = TEXT_RENDER_FLAG_NO_FIRST_CHARACTER_X_BEARING |
				       TEXT_RENDER_FLAG_NO_LAST_CHARACTER_ADVANCE | TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT;
	const auto Icon = [&](const CUIRect &Rect, const char *pIcon, float Size, ColorRGBA Color) {
		const unsigned PreviousFlags = TextRender()->GetRenderFlags();
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->SetRenderFlags(IconFlags);
		Label(Rect, pIcon, Size, Color, TEXTALIGN_MC);
		TextRender()->SetRenderFlags(PreviousFlags);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	};
	const auto Circle = [&](vec2 Center, float Radius, ColorRGBA Color) {
		Graphics()->TextureClear();
		Graphics()->QuadsBegin();
		Graphics()->SetColor(Color.WithMultipliedAlpha(Opacity));
		Graphics()->DrawCircle(Center.x, Center.y, Radius, 48);
		Graphics()->QuadsEnd();
	};

	// Measure the visible wordmark once when uploading the texture.
	static IGraphics::CTextureHandle s_aLogos[2];
	static bool s_aLogoLoaded[2] = {};
	static CUIRect s_aLogoUvs[2] = {{0, 0, 1, 1}, {0, 0, 1, 1}};
	static float s_aLogoAspects[2] = {3.7f, 3.7f};
	const int LogoIndex = g_Config.m_ClIslandSnow ? 1 : 0;
	auto &s_Logo = s_aLogos[LogoIndex];
	auto &s_LogoLoaded = s_aLogoLoaded[LogoIndex];
	auto &s_LogoUv = s_aLogoUvs[LogoIndex];
	auto &s_LogoAspect = s_aLogoAspects[LogoIndex];
	if(!s_LogoLoaded)
	{
		s_LogoLoaded = true;
		const char *pPath = LogoIndex ? "menuimages/reiv-wordmark-winter.png" : "menuimages/reiv-wordmark.png";
		CImageInfo Image;
		if(Graphics()->LoadPng(Image, pPath, IStorage::TYPE_ALL) && Image.m_Width && Image.m_Height)
		{
			const size_t Width = Image.m_Width;
			const size_t Height = Image.m_Height;
			size_t MinX = 0, MinY = 0, MaxX = Width, MaxY = Height;
			if(Image.m_Format == CImageInfo::FORMAT_RGBA || Image.m_Format == CImageInfo::FORMAT_RA)
			{
				const size_t PixelSize = Image.PixelSize();
				MinX = Width;
				MinY = Height;
				MaxX = MaxY = 0;
				for(size_t Y = 0; Y < Height; ++Y)
				{
					for(size_t X = 0; X < Width; ++X)
					{
						if(!Image.m_pData[(Y * Width + X) * PixelSize + PixelSize - 1])
							continue;
						MinX = std::min(MinX, X);
						MinY = std::min(MinY, Y);
						MaxX = std::max(MaxX, X + 1);
						MaxY = std::max(MaxY, Y + 1);
					}
				}
			}
			if(MinX < MaxX && MinY < MaxY)
			{
				s_LogoUv = {MinX / static_cast<float>(Width), MinY / static_cast<float>(Height),
					(MaxX - MinX) / static_cast<float>(Width), (MaxY - MinY) / static_cast<float>(Height)};
				s_LogoAspect = (MaxX - MinX) / static_cast<float>(MaxY - MinY);
				s_Logo = Graphics()->LoadTextureRawMove(Image, 0, pPath);
			}
		}
	}
	// The winter artwork includes the overhanging hat, snow and transparent
	// margins. Map its letter area to the same rectangle as the plain logo.
	constexpr float PlainWordmarkAspect = 343.0f / 95.0f;
	const CUIRect Logo{Left.x, Left.y + 18.0f, Left.w, Left.w / (LogoIndex ? PlainWordmarkAspect : s_LogoAspect)};
	CUIRect Artwork = Logo;
	CUIRect Uv = s_LogoUv;
	if(LogoIndex)
	{
		const CUIRect Letters{330.0f / 2172.0f, 180.0f / 724.0f, 1585.0f / 2172.0f, 428.0f / 724.0f};
		Artwork.w = Logo.w / Letters.w;
		Artwork.h = Logo.h / Letters.h;
		Artwork.x -= Artwork.w * Letters.x;
		Artwork.y -= Artwork.h * Letters.y;
		Uv = {0.0f, 0.0f, 1.0f, 1.0f};
	}
	if(s_Logo.IsValid())
	{
		Graphics()->TextureSet(s_Logo);
		Graphics()->WrapClamp();
		Graphics()->QuadsBegin();
		Graphics()->QuadsSetSubset(Uv.x, Uv.y, Uv.x + Uv.w, Uv.y + Uv.h);
		Graphics()->SetColor(1, 1, 1, Opacity);
		const IGraphics::CQuadItem Quad(Artwork.x, Artwork.y, Artwork.w, Artwork.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
		Graphics()->QuadsEnd();
		Graphics()->WrapNormal();
	}
	else
		Label(Logo, "REIV", Logo.h * 0.80f, ReivStyle::MINT);

	enum ENav
	{
		PLAY,
		FRIENDS,
		WORKSHOP,
		LOCAL,
		DEMOS,
		EDITOR,
		SETTINGS,
		QUIT,
		NUM_NAV
	};
	static CButtonContainer s_aNav[NUM_NAV], s_LocalConnect;
	static UiAnimation::CFloat s_LocalState;
	const bool Running = GameClient()->m_LocalServer.IsServerRunning();
	const float RunningBlend = s_LocalState.Update(Now, Running ? 1.0f : 0.0f, UiAnimation::TAB);
	CUIRect aRows[NUM_NAV];
	CUIRect Subtitle{Logo.x, Left.y + 101.0f, Logo.w, 18.0f};
	CUIRect Rule;
	Subtitle.VSplitLeft(107.0f, &Subtitle, &Rule);
	Label(Subtitle, "DDNet Client", 13.0f, ReivStyle::TEXT);
	Rule.HMargin(8.65f, &Rule);
	Rule.Draw(ReivStyle::MUTED.WithAlpha(0.65f * Opacity), IGraphics::CORNER_NONE, 0.0f);
	Left.HSplitTop(128.0f, nullptr, &Left);
	for(int i = 0; i < NUM_NAV; ++i)
	{
		Left.HSplitTop(i == PLAY ? 64.0f : 44.0f, &aRows[i], &Left);
		aRows[i].HSplitBottom(i == PLAY ? 8.0f : 4.0f, &aRows[i], nullptr);
	}

	const auto NavCaption = [&](CUIRect Rect, const char *pText, const char *pIcon, float Scale, ColorRGBA IconColor, float Alpha, bool Primary) {
		Rect.VMargin(10.0f * Scale, &Rect);
		CUIRect Symbol;
		Rect.VSplitLeft(20.0f * Scale, &Symbol, &Rect);
		Rect.VSplitLeft(4.0f * Scale, nullptr, &Rect);
		Icon(Symbol, pIcon, (Primary ? 16.0f : 12.0f) * Scale, IconColor.WithAlpha(Alpha));
		Label(Rect, pText, (Primary ? 21.0f : 15.0f) * Scale, (Primary ? ReivStyle::Bay::Ink : ReivStyle::TEXT).WithAlpha(Alpha));
	};

	const char *apNavText[] = {Localize("Play", "Start menu"), Localize("Community"), Localize("Workshop"), Localize("Run server"),
		Localize("Demos"), Localize("Editor"), Localize("Settings"), Localize("Quit")};
	const char *apNavIcon[] = {"\uF04B", "\uF0C0", "\uF0AD", "\uF233", "\uF008", "\uF303", "\uF013", "\uF2F5"};
	const int aKeys[] = {KEY_P, 0, 0, KEY_R, KEY_D, KEY_E, KEY_S, KEY_Q};
	const ColorRGBA Danger(1.0f, 0.39f, 0.42f, 1.0f);
	bool aClicked[NUM_NAV]{};
	bool ConnectLocal = false;
	for(int i = 0; i < NUM_NAV; ++i)
	{
		const bool Primary = i == PLAY;
		const bool LocalRow = i == LOCAL;
		constexpr float DrawScale = 1.0f;
		const float Hover = Backdrop ? 0.0f : std::max(Ui()->ButtonHover(&s_aNav[i]), LocalRow && Running ? Ui()->ButtonHover(&s_LocalConnect) : 0.0f);
		const CUIRect Draw = ReivStyle::Bay::Face(Ui(), Graphics(), &s_aNav[i], aRows[i],
			Primary ? ReivStyle::Bay::ERole::Primary : ReivStyle::Bay::ERole::Navigation, Backdrop, Hover);
		CUIRect Caption = Draw;
		if(Primary)
		{
			CUIRect Arrow;
			Caption.VSplitRight(44.0f, &Caption, &Arrow);
			Icon(Arrow, "\uF061", 16.0f, ReivStyle::Bay::Ink);
		}
		if(Primary && g_Config.m_ClIslandSnow)
		{
			const auto Snowflake = Graphics()->IsConfigModernAPI() ? IGraphics::CTextureHandle{} : GameClient()->m_Effects.WeatherSprite(1);
			const float SnowScale = Ui()->Screen()->h / ReivStyle::ISLAND_REFERENCE_HEIGHT * (g_Config.m_ClIslandSize / 100.0f);
			ReivStyle::DrawIslandSnow(Graphics(), Draw, ReivStyle::RADIUS * DrawScale, SnowScale, Opacity, time_get(), Snowflake);
		}

		const auto TextColor = Primary ? ReivStyle::Bay::Ink : ReivStyle::Bay::Accent;
		const ColorRGBA IconColor = i == QUIT ? ColorRGBA(mix(TextColor.r, Danger.r, Hover),
								mix(TextColor.g, Danger.g, Hover), mix(TextColor.b, Danger.b, Hover), 1.0f) :
							TextColor;
		CUIRect Hit = aRows[i];
		if(LocalRow)
		{
			if(RunningBlend < 1.0f)
				NavCaption(Caption, apNavText[i], apNavIcon[i], DrawScale, IconColor, 1.0f - RunningBlend, false);
			if(RunningBlend > 0.0f)
			{
				CUIRect StopLabel, Connect;
				Caption.VSplitRight(39.0f, &StopLabel, &Connect);
				StopLabel.VSplitRight(4.0f * DrawScale, &StopLabel, nullptr);
				NavCaption(StopLabel, Localize("Stop server"), "\uF04D", DrawScale, Danger, RunningBlend, false);
				const float Side = std::min(Connect.w, Connect.h) - 8.0f * DrawScale;
				const vec2 Center = Connect.Center();
				Connect = {Center.x - Side * 0.5f, Center.y - Side * 0.5f, Side, Side};
				const float JoinHover = Backdrop ? 0.0f : Ui()->ButtonHover(&s_LocalConnect);
				const float Alpha = Opacity * RunningBlend;
				const float Radius = 4.0f * DrawScale;
				ReivStyle::DrawShadow(Connect, Radius, Alpha);
				Connect.Draw(ReivStyle::SURFACE.WithAlpha(Alpha * (0.86f + 0.14f * JoinHover)), IGraphics::CORNER_ALL, Radius);
				Icon(Connect, "\uF04B", 12.0f * DrawScale, ColorRGBA(1, 1, 1, RunningBlend));
			}
			if(Running && !Backdrop)
			{
				CUIRect JoinHit;
				Hit.VSplitRight(39.0f, &Hit, &JoinHit);
				ConnectLocal = Ui()->DoButtonLogic(&s_LocalConnect, 0, &JoinHit, BUTTONFLAG_LEFT) || CheckHotKey(KEY_J);
				Ui()->DoToolTip(&s_LocalConnect, &JoinHit, Localize("Connect"));
			}
		}
		else
		{
			NavCaption(Caption, apNavText[i], apNavIcon[i], DrawScale, IconColor, 1.0f, Primary);
		}
		if(!Backdrop)
			aClicked[i] = Ui()->DoButtonLogic(&s_aNav[i], 0, &Hit, BUTTONFLAG_LEFT) || (aKeys[i] && CheckHotKey(aKeys[i]));
	}

	int NewPage = -1;
	if(aClicked[PLAY] || (!Backdrop && Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER)))
		NewPage = g_Config.m_UiPage >= CMenus::PAGE_INTERNET && g_Config.m_UiPage <= CMenus::PAGE_FAVORITE_COMMUNITY_5 ? g_Config.m_UiPage : CMenus::PAGE_INTERNET;
	if(aClicked[FRIENDS])
		NewPage = CMenus::PAGE_REIV_FRIENDS;
	if(aClicked[WORKSHOP])
		NewPage = CMenus::PAGE_REIV_WORKSHOP;
	if(aClicked[LOCAL])
	{
		if(Running)
			GameClient()->m_LocalServer.KillServer();
		else
			GameClient()->m_LocalServer.RunServer({});
	}
	else if(ConnectLocal)
		GameClient()->m_LocalServer.Connect();
	if(aClicked[DEMOS])
		NewPage = CMenus::PAGE_DEMOS;
	if(aClicked[EDITOR])
	{
		g_Config.m_ClEditor = 1;
		Input()->MouseModeRelative();
	}
	if(aClicked[SETTINGS])
		NewPage = CMenus::PAGE_SETTINGS;
	const bool UsedEscape = !Backdrop && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE);
	if(aClicked[QUIT] || UsedEscape)
	{
		if(UsedEscape || GameClient()->Editor()->HasUnsavedData() ||
			(g_Config.m_ClConfirmQuitTime >= 0 && GameClient()->CurrentRaceTime() / 60 >= g_Config.m_ClConfirmQuitTime))
			GameClient()->m_Menus.ShowQuitPopup();
		else
			Client()->Quit();
	}

	CUIRect Footer{Logo.x, Content.y + Content.h - 31.0f, Logo.w * 0.88f, 31.0f};
	Footer.VMargin(4.0f, &Footer);
	static CButtonContainer s_aShortcuts[5];
	static UiAnimation::CFloat s_aShortcutScale[5];
	const char *apIcons[] = {FontIcon::NEWSPAPER, "\uF19D", FontIcon::EARTH_AMERICAS};
	const char *apLabels[] = {Localize("News"), Localize("Learn"), Localize("Website"), Localize("Discord"), "GitHub"};
	static float s_aShortcutSizes[5]{};
	if(s_aShortcutSizes[0] == 0.0f)
	{
		const unsigned PreviousFlags = TextRender()->GetRenderFlags();
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->SetRenderFlags(IconFlags);
		for(int i = 0; i < 3; ++i)
		{
			const float InkWidth = TextRender()->TextWidth(14.0f, apIcons[i]);
			s_aShortcutSizes[i] = 14.0f * std::min(1.0f, 15.5f / std::max(1.0f, InkWidth));
		}
		TextRender()->SetRenderFlags(PreviousFlags);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	const float ShortcutWidth = Footer.w * 0.144f;
	for(int Index = 0; Index < 5; ++Index)
	{
		CUIRect Slot;
		Footer.VSplitLeft(ShortcutWidth, &Slot, &Footer);
		const float Hover = Backdrop ? 0.0f : Ui()->ButtonHover(&s_aShortcuts[Index]);
		const float Target = Animated && Ui()->MouseHovered(&Slot) ? 1.078f : 1.0f;
		const float Scale = s_aShortcutScale[Index].Update(Now, Target, UiAnimation::HOVER) * Ui()->ButtonPressScale(&s_aShortcuts[Index]);
		const CUIRect Glyph = ScaleRect(Slot, Animated ? Scale : 1.0f);
		const ColorRGBA Tint = ReivStyle::MixColor(ReivStyle::MUTED, ReivStyle::BLUE, Hover);
		if(Index < 3)
			Icon(Glyph, apIcons[Index], s_aShortcutSizes[Index] * (Animated ? Scale : 1.0f), Tint);
		else
		{
			static const auto s_Discord = Graphics()->LoadTexture("menuimages/reiv-discord.png", IStorage::TYPE_ALL);
			static const auto s_GitHub = Graphics()->LoadTexture("menuimages/reiv-github.png", IStorage::TYPE_ALL);
			Graphics()->TextureSet(Index == 3 ? s_Discord : s_GitHub);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(Tint.r, Tint.g, Tint.b, Opacity);
			const float Size = 14.0f * (Animated ? Scale : 1.0f);
			IGraphics::CQuadItem Quad(Glyph.x + Glyph.w / 2, Glyph.y + Glyph.h / 2, Size, Size);
			Graphics()->QuadsDraw(&Quad, 1);
			Graphics()->QuadsEnd();
		}
		if(!Backdrop && Ui()->DoButtonLogic(&s_aShortcuts[Index], 0, &Slot, BUTTONFLAG_LEFT))
		{
			if(Index == 0)
				NewPage = CMenus::PAGE_NEWS;
			else if(Index == 1)
				GameClient()->m_Menus.JoinTutorial();
			else if(Index == 2)
				Client()->ViewLink("https://ddnet.org/");
			else if(Index == 3)
				Client()->ViewLink("https://discord.gg/DrB3kbsxfj");
			else
				Client()->ViewLink("https://github.com/ddnet/ddnet");
		}
		if(!Backdrop)
			Ui()->DoToolTip(&s_aShortcuts[Index], &Slot, apLabels[Index]);
	}
	CUIRect FooterRule;
	Footer.VSplitLeft(1.0f, &FooterRule, &Footer);
	FooterRule.HMargin(5.0f, &FooterRule);
	FooterRule.Draw(ReivStyle::MUTED.WithMultipliedAlpha(Opacity), IGraphics::CORNER_NONE, 0.0f);
	Footer.VSplitLeft(9.0f, nullptr, &Footer);
	Label(Footer, "Reiv · " REIV_CLIENT_VERSION, 10.0f, ReivStyle::MUTED);

	CUIRect ProfileHit, ProfileRow, ServerHit;
	Right.HSplitTop(56.0f, &ProfileRow, &Right);
	ProfileRow.VSplitLeft(std::min(64.0f, ProfileRow.w * 0.28f), nullptr, &ProfileHit);
	const float Available = ProfileRow.x - (Left.x + Left.w) - 12.0f;
	const float ProfileExtra = std::min(ProfileHit.w * 0.25f, std::max(0.0f, Available));
	ProfileHit.x -= ProfileExtra;
	ProfileHit.w += ProfileExtra;
	Right.HSplitBottom(90.0f, nullptr, &ServerHit);
	const float Extension = std::min(Content.w * 0.08f, 78.0f);
	ServerHit.x -= Extension;
	ServerHit.w += Extension;
	static CButtonContainer s_Profile, s_Connect;
	static UiAnimation::CFloat s_ProfileScale, s_ServerScale;
	const auto CardScale = [&](const CUIRect &Hit, const void *pId, UiAnimation::CFloat &Animation) {
		const float Target = Animated && Ui()->MouseHovered(&Hit) ? 1.026f : 1.0f;
		const float Value = Animation.Update(Now, Target, UiAnimation::TAB) * Ui()->ButtonPressScale(pId);
		return Animated ? Value : 1.0f;
	};
	const auto DrawCard = [&](const CUIRect &Rect, float Scale, const void *pId) {
		const float Hover = Backdrop ? 0.0f : Ui()->ButtonHover(pId);
		const float Radius = (pId == &s_Profile ? ReivStyle::Bay::Large : ReivStyle::Bay::Medium) * Scale;
		ReivStyle::Bay::SoftShadow(Graphics(), Rect, Radius, Opacity);
		ReivStyle::Bay::Panel(Rect, Opacity * (0.92f + 0.08f * Hover), Radius);
	};
	const float ProfileScale = CardScale(ProfileHit, &s_Profile, s_ProfileScale);
	const CUIRect Profile = ScaleRect(ProfileHit, ProfileScale);
	DrawCard(pProfileMorph ? *pProfileMorph : Profile, ProfileScale, &s_Profile);
	CUIRect Account, AvatarSlot, Chevron, TextGroup, Nick, Id;
	Profile.VMargin(9.0f * ProfileScale, &Account);
	Account.VSplitLeft(38.0f * ProfileScale, &AvatarSlot, &Account);
	const vec2 AvatarCenter = AvatarSlot.Center();
	Circle(AvatarCenter, 19.0f * ProfileScale, ReivStyle::SURFACE.WithAlpha(0.48f));
	Account.VSplitLeft(10.0f * ProfileScale, nullptr, &Account);
	Account.VSplitRight(15.0f * ProfileScale, &Account, &Chevron);
	Icon(Chevron, "\uF054", 10.0f * ProfileScale, ReivStyle::MUTED);
	Account.HMargin((Account.h - 32.0f * ProfileScale) * 0.5f, &TextGroup);
	TextGroup.HSplitTop(18.0f * ProfileScale, &Nick, &Id);
	Label(Nick, Client()->PlayerName(), 15.0f * ProfileScale, ReivStyle::TEXT);
	const auto &LocalProfile = GameClient()->m_LocalProfile;
	char aId[24] = "ID —";
	if(LocalProfile.Sync().PublicId()[0])
		str_format(aId, sizeof(aId), "ID %s", LocalProfile.Sync().PublicId());
	else if(LocalProfile.Id()[0])
		str_format(aId, sizeof(aId), "ID %08u", LocalProfile.PublicNumber());
	Label(Id, aId, 10.0f * ProfileScale, ReivStyle::MINT);
	CTeeRenderInfo Tee;
	Tee.Apply(GameClient()->m_Skins.Find(g_Config.m_ClPlayerSkin));
	Tee.ApplyColors(g_Config.m_ClPlayerUseCustomColor, g_Config.m_ClPlayerColorBody, g_Config.m_ClPlayerColorFeet);
	Tee.m_Size = 34.0f * ProfileScale;
	if(Opacity > 0.01f)
		RenderTools()->RenderIdleTeeAtCenter(&Tee, AvatarCenter, EMOTE_NORMAL, ReivStyle::LookAt(AvatarCenter, Ui()->MousePos()), Opacity);
	if(!Backdrop && Ui()->DoButtonLogic(&s_Profile, 0, &ProfileHit, BUTTONFLAG_LEFT))
		NewPage = CMenus::PAGE_PROFILE;

	const char *pAddress = g_Config.m_ClReivServerAddress;
	NETADDR Addr{};
	const bool HaveServer = pAddress[0] && net_addr_from_str(&Addr, pAddress) == 0;
	if(HaveServer)
	{
		const float Scale = CardScale(ServerHit, &s_Connect, s_ServerScale);
		const CUIRect Server = ScaleRect(ServerHit, Scale);
		DrawCard(Server, Scale, &s_Connect);
		CUIRect Info, Row;
		Server.Margin(
			11.0f * Scale,
			&Info);
		Info.HSplitTop(15.0f * Scale, &Row, &Info);
		Label(Row, Localize("Continue playing"), 10.0f * Scale, ReivStyle::MINT);
		static int64_t s_LastRefresh = 0;
		if(HaveServer && !Backdrop && (!s_LastRefresh || time_get() - s_LastRefresh >= 20 * time_freq()))
		{
			s_LastRefresh = time_get();
			ServerBrowser()->RequestRecentServer(Addr);
		}
		const auto *pEntry = HaveServer ? ServerBrowser()->Find(Addr) : nullptr;
		const auto *pInfo = pEntry && pEntry->m_GotInfo ? &pEntry->m_Info : HaveServer ? ServerBrowser()->RecentServer(Addr) :
												 nullptr;
		const char *pName = pInfo && pInfo->m_aName[0] ? pInfo->m_aName : g_Config.m_ClReivServerName;
		Info.HSplitTop(19.0f * Scale, &Row, &Info);
		// Fit in the unscaled card so hover never changes a line's fit step.
		const char *pServerTitle = pName[0] ? pName : pAddress;
		const float NameWidth = TextRender()->TextWidth(14.0f, pServerTitle);
		const float NameSize = std::clamp(14.0f * (ServerHit.w - 24.0f) / std::max(1.0f, NameWidth), 10.0f, 14.0f);
		Label(Row, pServerTitle, NameSize * Scale, ReivStyle::TEXT);
		Info.HSplitTop(15.0f * Scale, &Row, &Info);
		const char *pMap = pInfo && pInfo->m_aMap[0] ? pInfo->m_aMap : g_Config.m_ClReivServerMap;
		if(pInfo && pInfo->m_aGameType[0])
		{
			CUIRect GameType, Map;
			const float TypeWidth = std::min(Row.w * 0.47f, TextRender()->TextWidth(10.0f * Scale, pInfo->m_aGameType) + 5.0f * Scale);
			Row.VSplitLeft(TypeWidth, &GameType, &Map);
			Map.VSplitLeft(5.0f * Scale, nullptr, &Map);
			Label(GameType, pInfo->m_aGameType, 10.0f * Scale, ReivStyle::MUTED);
			Label(Map, pMap, 10.0f * Scale, ReivStyle::MUTED);
		}
		else
			Label(Row, pMap, 10.0f * Scale, ReivStyle::MUTED);
		char aDetails[64];
		const int Players = pInfo ? pInfo->m_NumPlayers : g_Config.m_ClReivServerPlayers;
		const int Slots = pInfo ? pInfo->m_MaxPlayers : g_Config.m_ClReivServerSlots;
		const int Ping = pInfo ? pInfo->m_Latency : -1;
		str_format(aDetails, sizeof(aDetails), "%d/%d", Players, Slots);
		const auto PopulationLabel = [&](const CUIRect &Rect) {
			Label(Rect, aDetails, 10.0f * Scale, ReivStyle::TEXT);
		};
		if(Ping >= 0 && Ping < 9999)
		{
			CUIRect Population, PingLabel;
			Info.VSplitRight(54.0f * Scale, &Population, &PingLabel);
			PopulationLabel(Population);
			char aPing[24];
			str_format(aPing, sizeof(aPing), "%d ms", Ping);
			Label(PingLabel, aPing, 10.0f * Scale, ReivStyle::TEXT, TEXTALIGN_MR);
		}
		else
			PopulationLabel(Info);
		if(!Backdrop)
		{
			Ui()->DoToolTip(&s_Connect, &ServerHit, Localize("Connect"));
			if(Ui()->DoButtonLogic(&s_Connect, 0, &ServerHit, BUTTONFLAG_LEFT))
				Client()->Connect(pAddress);
		}
	}

	if(NewPage != -1)
	{
		GameClient()->m_Menus.SetShowStart(false);
		GameClient()->m_Menus.SetMenuPage(NewPage);
	}
}

bool CMenusStart::CheckHotKey(int Key) const
{
	return !Input()->ShiftIsPressed() && !Input()->ModifierIsPressed() && !Input()->AltIsPressed() &&
	       Input()->KeyPress(Key) &&
	       !GameClient()->m_GameConsole.IsActive();
}
