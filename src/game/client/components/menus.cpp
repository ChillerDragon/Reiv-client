#include "reiv_island_transition.h"
// Общая навигация, верхние панели, всплывающие окна и экран подключения.

/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */

#include "menus.h"

#include <base/hash.h>

#include <engine/http.h>
#include <engine/shared/json.h>
#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
#include <zlib.h>

#include <filesystem>
#include <fstream>
#include <future>
#include <unordered_set>
#endif

#include <base/color.h>
#include <base/dbg.h>
#include <base/fs.h>
#include <base/log.h>
#include <base/str.h>
#include <base/time.h>
#include <base/vmath.h>

#include <engine/client.h>
#include <engine/client/updater.h>
#include <engine/config.h>
#include <engine/editor.h>
#include <engine/font_icons.h>
#include <engine/friends.h>
#include <engine/gfx/image_manipulation.h>
#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/shared/uuid_manager.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <generated/client_data.h>
#include <generated/protocol.h>

#include <game/client/animstate.h>
#include <game/client/components/binds.h>
#include <game/client/components/console.h>
#include <game/client/components/key_binder.h>
#include <game/client/components/menu_background.h>
#include <game/client/components/sounds.h>
#include <game/client/gameclient.h>
#include <game/client/reiv_bay.h>
#include <game/client/reiv_style.h>
#include <game/client/ui_animation.h>
#include <game/client/ui_listbox.h>
#include <game/client/ui_visibility.h>
#include <game/localization.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <vector>

#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
#include <windows.h>
#undef TEXT
#endif

using namespace std::chrono_literals;

namespace
{
#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
	bool InstallReivUpdate(const std::string &Archive, const std::string &Installation, const std::string &Build, SHA256_DIGEST ExpectedHash)
	{
		namespace fs = std::filesystem;
		struct SFile
		{
			fs::path m_Destination, m_Old, m_New;
			bool m_Saved = false, m_Installed = false;
		};
		std::vector<SFile> vFiles;
		const auto SafePath = [](const fs::path &Path) {
			for(auto Part = Path; !Part.empty();)
			{
				const DWORD Flags = GetFileAttributesW(Part.c_str());
				if(Flags != INVALID_FILE_ATTRIBUTES && (Flags & FILE_ATTRIBUTE_REPARSE_POINT))
					return false;
				const auto Parent = Part.parent_path();
				if(Parent == Part)
					break;
				Part = Parent;
			}
			return true;
		};
		try
		{
			const auto Root = fs::u8path(Installation).lexically_normal();
			char aAttempt[UUID_MAXSTRSIZE];
			FormatUuid(RandomUuid(), aAttempt, sizeof(aAttempt));
			const std::string Attempt = Build + "-" + aAttempt;
			const auto Stage = Root / (".rise-stage-" + Attempt);
			const auto Backup = Root / (".rise-backup-" + Attempt);
			if(!SafePath(Root) || fs::exists(Stage) || fs::exists(Backup))
				return false;

			std::ifstream Input(fs::u8path(Archive), std::ios::binary | std::ios::ate);
			const auto Length = Input.tellg();
			if(Length < 30 || Length > 268435456)
				return false;
			std::vector<unsigned char> vZip(static_cast<size_t>(Length));
			Input.seekg(0);
			if(!Input.read(reinterpret_cast<char *>(vZip.data()), vZip.size()) ||
				sha256_comp(sha256(vZip.data(), vZip.size()), ExpectedHash) != 0)
				return false;
			const auto U16 = [&](size_t At) -> unsigned {
				return static_cast<unsigned>(vZip[At]) | (static_cast<unsigned>(vZip[At + 1]) << 8);
			};
			const auto U32 = [&](size_t At) {
				return U16(At) | (U16(At + 2) << 16);
			};
			std::unordered_set<std::string> Names;
			size_t Total = 0, At = 0;
			for(; At + 4 <= vZip.size() && U32(At) == 0x04034b50u;)
			{
				if(At + 30 > vZip.size() || (U16(At + 6) & ~0x800u))
					return false;
				const unsigned Method = U16(At + 8);
				const unsigned Crc = U32(At + 14), Packed = U32(At + 18), Size = U32(At + 22);
				const size_t NameSize = U16(At + 26);
				const size_t Data = At + 30 + NameSize + U16(At + 28);
				if(!NameSize || NameSize > 240 || Data > vZip.size() || Packed > vZip.size() - Data ||
					Size > 67108864 || Total + Size > 536870912 || Names.size() >= 10000)
					return false;
				Total += Size;
				const std::string Name(reinterpret_cast<const char *>(vZip.data() + At + 30), NameSize);
				std::string Lower = Name;
				for(char &Ch : Lower)
					if(Ch >= 'A' && Ch <= 'Z')
						Ch += 'a' - 'A';
				if(Name.find_first_of("\\:<>|\"?*") != std::string::npos ||
					std::any_of(Name.begin(), Name.end(), [](unsigned char Ch) { return Ch < 32; }) ||
					!Names.insert(Lower).second)
					return false;
				const auto Relative = fs::u8path(Name);
				for(const auto &Part : Relative)
				{
					const auto Encoded = Part.u8string();
					const std::string Component(Encoded.begin(), Encoded.end());
					if(Component.empty() || Component == "." || Component == ".." || Component.back() == '.' || Component.back() == ' ')
						return false;
					const auto Dot = Component.find('.');
					const auto Stem = Component.substr(0, Dot);
					if(str_comp_nocase(Stem.c_str(), "CON") == 0 || str_comp_nocase(Stem.c_str(), "PRN") == 0 ||
						str_comp_nocase(Stem.c_str(), "AUX") == 0 || str_comp_nocase(Stem.c_str(), "NUL") == 0 ||
						(Stem.size() == 4 && (str_startswith_nocase(Stem.c_str(), "COM") || str_startswith_nocase(Stem.c_str(), "LPT")) && Stem.back() >= '0' && Stem.back() <= '9'))
						return false;
				}
				const bool Resource = Lower.starts_with("data/") &&
						      (Lower.ends_with(".png") || Lower.ends_with(".map") || Lower.ends_with(".json") ||
							      Lower.ends_with(".txt") || Lower.ends_with(".cfg") || Lower.ends_with(".spv") ||
							      Lower.ends_with(".vert") || Lower.ends_with(".frag") || Lower.ends_with(".ttf") ||
							      Lower.ends_with(".otf") || Lower.ends_with(".ttc") || Lower.ends_with(".wv") || Lower.ends_with(".rules"));
				if(!Resource && Lower != "ddnet.exe" && Lower != "ddnet-server.exe" &&
					!(Lower.find('/') == std::string::npos && Lower.ends_with(".dll")))
					return false;

				const auto Destination = Root / Relative;
				const auto New = Stage / Relative;
				if(!SafePath(Destination) || (fs::exists(Destination) && !fs::is_regular_file(Destination)))
					return false;
				std::vector<unsigned char> vData(std::max(1u, Size));
				if(Method == 0 && Packed == Size)
					std::copy_n(vZip.begin() + Data, Size, vData.begin());
				else if(Method == 8)
				{
					z_stream Stream{};
					Stream.next_in = vZip.data() + Data;
					Stream.avail_in = Packed;
					Stream.next_out = vData.data();
					Stream.avail_out = vData.size();
					if(inflateInit2(&Stream, -MAX_WBITS) != Z_OK)
						return false;
					const int Result = inflate(&Stream, Z_FINISH);
					inflateEnd(&Stream);
					if(Result != Z_STREAM_END || Stream.total_out != Size || Stream.total_in != Packed)
						return false;
				}
				else
					return false;
				if(crc32(0, vData.data(), Size) != Crc)
					return false;
				// Keep unchanged resources in place, including files used by other processes.
				if(fs::exists(Destination) && fs::file_size(Destination) == Size)
				{
					std::ifstream Existing(Destination, std::ios::binary);
					std::array<unsigned char, 16384> aChunk;
					size_t Offset = 0;
					while(Offset < Size)
					{
						const size_t Count = std::min(aChunk.size(), static_cast<size_t>(Size) - Offset);
						if(!Existing.read(reinterpret_cast<char *>(aChunk.data()), Count) ||
							!std::equal(aChunk.begin(), aChunk.begin() + Count, vData.begin() + Offset))
							break;
						Offset += Count;
					}
					if(Offset == Size)
					{
						At = Data + Packed;
						continue;
					}
				}
				fs::create_directories(New.parent_path());
				std::ofstream Output(New, std::ios::binary | std::ios::trunc);
				Output.write(reinterpret_cast<const char *>(vData.data()), Size);
				Output.close();
				if(!Output)
					return false;
				vFiles.push_back({Destination, Backup / Relative, New});
				At = Data + Packed;
			}
			if(At + 4 > vZip.size() || U32(At) != 0x02014b50u ||
				!Names.contains("ddnet.exe") || !Names.contains("data/rise-release.json"))
				return false;

			for(auto &File : vFiles)
			{
				fs::create_directories(File.m_Destination.parent_path());
				if(fs::exists(File.m_Destination))
				{
					fs::create_directories(File.m_Old.parent_path());
					fs::rename(File.m_Destination, File.m_Old);
					File.m_Saved = true;
				}
				fs::rename(File.m_New, File.m_Destination);
				File.m_Installed = true;
			}
			return true;
		}
		catch(const std::exception &Error)
		{
			log_error("rise/update", "Could not install package: %s", Error.what());
			for(auto It = vFiles.rbegin(); It != vFiles.rend(); ++It)
			{
				std::error_code ErrorCode;
				if(It->m_Installed)
					fs::remove(It->m_Destination, ErrorCode);
				if(It->m_Saved)
				{
					fs::rename(It->m_Old, It->m_Destination, ErrorCode);
					if(ErrorCode)
						log_error("rise/update", "Could not restore a file from the update backup: %s", ErrorCode.message().c_str());
				}
			}
			return false;
		}
	}
#endif

	void DrawReivMenuBackground(IGraphics *pGraphics, const CUIRect &Screen, bool ShadeLeft = false)
	{
		if(pGraphics->IsQuadBufferingEnabled() && pGraphics->IsConfigModernAPI())
		{
			static const auto Start = time_get_nanoseconds();
			const float Seconds = UiAnimation::Enabled() ? std::chrono::duration<float>(time_get_nanoseconds() - Start).count() : 0.0f;
			const unsigned Ticks = static_cast<unsigned>(std::fmod(Seconds, 20.0f) * 256.0f);
			pGraphics->TextureClear();
			pGraphics->QuadsBegin();
			pGraphics->SetColor((Ticks & 255u) / 255.0f, ((Ticks >> 8) & 255u) / 255.0f, ShadeLeft ? 1.0f : 0.5f, 1.0f);
			pGraphics->QuadsSetSubset(-4.0f, 0.0f, -3.0f, 1.0f);
			IGraphics::CQuadItem Quad(Screen.x, Screen.y, Screen.w, Screen.h);
			pGraphics->QuadsDrawTL(&Quad, 1);
			pGraphics->QuadsEnd();
			return;
		}
		const ColorRGBA TopLeft(0.033f, 0.039f, 0.063f), TopRight(0.073f, 0.17f, 0.22f);
		const ColorRGBA BottomLeft(0.10f, 0.087f, 0.17f), BottomRight(0.032f, 0.042f, 0.071f);
		pGraphics->DrawRect4(Screen.x, Screen.y, Screen.w, Screen.h,
			TopLeft, TopRight, BottomLeft, BottomRight, IGraphics::CORNER_NONE, 0.0f);
		if(!ShadeLeft)
			return;
		const auto Shade = [](float T) { return ColorRGBA(0, 0, 0, 0.3744f * (1.0f - T * T * (3.0f - 2.0f * T))); };
		constexpr int Segments = 128;
		const float Width = Screen.w * 0.43f;
		pGraphics->TextureClear();
		pGraphics->QuadsBegin();
		for(int Segment = 0; Segment < Segments; ++Segment)
		{
			const float Left = static_cast<float>(Segment) / Segments;
			const float Right = static_cast<float>(Segment + 1) / Segments;
			pGraphics->SetColor4(Shade(Left), Shade(Right), Shade(Left), Shade(Right));
			const IGraphics::CQuadItem Quad(Screen.x + Width * Left, Screen.y, Width / Segments, Screen.h);
			pGraphics->QuadsDrawTL(&Quad, 1);
		}
		pGraphics->QuadsEnd();
	}

	float ReivSpaceTime()
	{
		static const auto Start = time_get_nanoseconds();
		return UiAnimation::Enabled() ? std::chrono::duration<float>(time_get_nanoseconds() - Start).count() : 0.0f;
	}

}

ColorRGBA CMenus::ms_GuiColor;
ColorRGBA CMenus::ms_ColorTabbarInactiveOutgame;
ColorRGBA CMenus::ms_ColorTabbarActiveOutgame;
ColorRGBA CMenus::ms_ColorTabbarHoverOutgame;
ColorRGBA CMenus::ms_ColorTabbarInactive;
ColorRGBA CMenus::ms_ColorTabbarActive = ColorRGBA(0, 0, 0, 0.5f);
ColorRGBA CMenus::ms_ColorTabbarHover;
ColorRGBA CMenus::ms_ColorTabbarInactiveIngame;
ColorRGBA CMenus::ms_ColorTabbarActiveIngame;
ColorRGBA CMenus::ms_ColorTabbarHoverIngame;

float CMenus::ms_ButtonHeight = 25.0f;
float CMenus::ms_ListheaderHeight = 17.0f;

CMenus::CMenus()
{
	m_Popup = POPUP_NONE;
	m_MenuPage = 0;
	m_GamePage = PAGE_GAME;

	m_NeedRestartGraphics = false;
	m_NeedRestartSound = false;
	m_NeedSendinfo = false;
	m_NeedSendDummyinfo = false;
	m_MenuActive = true;
	m_ShowStart = true;

	str_copy(m_aCurrentDemoFolder, "demos");
	m_DemolistStorageType = IStorage::TYPE_ALL;

	m_DemoPlayerState = DEMOPLAYER_NONE;
	m_Dummy = false;

	for(SUIAnimator &Animator : m_aAnimatorsSettingsTab)
	{
		Animator.m_YOffset = -2.5f;
		Animator.m_HOffset = 5.0f;
		Animator.m_WOffset = 5.0f;
		Animator.m_RepositionLabel = true;
	}

	for(SUIAnimator &Animator : m_aAnimatorsBigPage)
	{
		Animator.m_YOffset = -5.0f;
		Animator.m_HOffset = 5.0f;
	}

	for(SUIAnimator &Animator : m_aAnimatorsSmallPage)
	{
		Animator.m_YOffset = -2.5f;
		Animator.m_HOffset = 2.5f;
	}

	m_PasswordInput.SetBuffer(g_Config.m_Password, sizeof(g_Config.m_Password));
	m_PasswordInput.SetHidden(true);
}

int CMenus::DoButton_Toggle(const void *pId, int Checked, const CUIRect *pRect, bool Active, const unsigned Flags)
{
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_GUIBUTTONS].m_Id);
	Graphics()->QuadsBegin();
	if(!Active)
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 0.5f);
	Graphics()->SelectSprite(Checked ? SPRITE_GUIBUTTON_ON : SPRITE_GUIBUTTON_OFF);
	IGraphics::CQuadItem QuadItem(pRect->x, pRect->y, pRect->w, pRect->h);
	Graphics()->QuadsDrawTL(&QuadItem, 1);
	if(Ui()->HotItem() == pId && Active)
	{
		Graphics()->SelectSprite(SPRITE_GUIBUTTON_HOVER);
		QuadItem = IGraphics::CQuadItem(pRect->x, pRect->y, pRect->w, pRect->h);
		Graphics()->QuadsDrawTL(&QuadItem, 1);
	}
	Graphics()->QuadsEnd();

	return Active ? Ui()->DoButtonLogic(pId, Checked, pRect, Flags) : 0;
}

int CMenus::DoButton_Menu(CButtonContainer *pButtonContainer, const char *pText, int Checked, const CUIRect *pRect, const unsigned Flags, const char *pImageName, int Corners, float Rounding, float FontFactor, ColorRGBA Color, const void *pImageHotId)
{
	CUIRect Animated = g_Config.m_ClReivMenus ? *pRect : Ui()->AnimatedButton(pButtonContainer, *pRect);
	const float PreviewHover =
		Ui()->ButtonHover(pButtonContainer);
	CUIRect Text = Animated;

	if(g_Config.m_ClReivMenus)
	{
		const float Hover = PreviewHover;
		if(Checked)
			Color = ReivStyle::SELECTION.WithAlpha(0.23f + 0.10f * Hover);
		else if(Color.r == 1.0f && Color.g == 1.0f && Color.b == 1.0f)
			Color = ReivStyle::SURFACE.WithAlpha(0.35f + 0.18f * Hover);
	}
	else if(Checked)
		Color = ColorRGBA(0.6f, 0.6f, 0.6f, 0.5f);
	Color.a *= Ui()->ButtonColorMul(pButtonContainer) * Ui()->m_DrawOpacity;

	const float Radius = pRect->h > 0.0f ? Rounding * Animated.h / pRect->h : Rounding;
	if(g_Config.m_ClReivMenus)
	{
		const float Depression = Ui()->ButtonDepression(pButtonContainer);
		if(Corners == IGraphics::CORNER_ALL)
			Animated = ReivStyle::DrawRaisedButton(*pRect, Checked != 0, PreviewHover, Depression, Radius, Ui()->m_DrawOpacity, Corners);
		else
		{
			Animated = ReivStyle::DrawButtonBase(*pRect, Depression, ColorRGBA(Color.r * 0.60f, Color.g * 0.60f, Color.b * 0.67f, Color.a), Radius, Corners);
			Animated.Draw(Color, Corners, Radius);
		}
		Text = Animated;
	}
	else
		Animated.Draw(Color, Corners, Radius);

	if(pImageName)
	{
		CUIRect Image;
		Animated.VSplitRight(Animated.h * BUTTON_IMAGE_WIDTH_FACTOR, &Text, &Image); // always correct ratio for image

		// render image
		const CMenuImage *pImage = FindMenuImage(pImageName);
		if(pImage)
		{
			const bool ImageHot = Ui()->HotItem() == pButtonContainer || (pImageHotId != nullptr && Ui()->HotItem() == pImageHotId);
			Graphics()->TextureSet(ImageHot ? pImage->m_OrgTexture : pImage->m_GreyTexture);
			Graphics()->WrapClamp();
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, Ui()->m_DrawOpacity);
			IGraphics::CQuadItem QuadItem(Image.x, Image.y, Image.w, Image.h);
			Graphics()->QuadsDrawTL(&QuadItem, 1);
			Graphics()->QuadsEnd();
			Graphics()->WrapNormal();
		}
	}

	const float TextScale = g_Config.m_ClReivMenus && pRect->h > 0.0f ? Animated.h / pRect->h : 1.0f;
	Text.HMargin((pRect->h >= 20.0f ? 2.0f : 1.0f) * TextScale, &Text);
	Text.HMargin((Text.h * FontFactor) / 2.0f, &Text);
	float Font = Text.h * CUi::ms_FontmodHeight;
	if(g_Config.m_ClReivMenus)
	{
		SLabelProperties Props;
		Props.m_MaxWidth = std::max(1.0f, Text.w - 5.0f * TextScale);
		Props.m_EllipsisAtEnd = true;
		const unsigned PreviousFlags = TextRender()->GetRenderFlags();
		TextRender()->SetRenderFlags(PreviousFlags | TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | TEXT_RENDER_FLAG_SMOOTH_SCALE);
		Ui()->DoLabel(&Text, pText, Font, TEXTALIGN_MC, Props);
		TextRender()->SetRenderFlags(PreviousFlags);
	}
	else
		Ui()->DoLabel(&Text, pText, Font, TEXTALIGN_MC);

	return Ui()->DoButtonLogic(pButtonContainer, Checked, pRect, Flags);
}

int CMenus::DoButton_MenuTab(CButtonContainer *pButtonContainer, const char *pText, int Checked, const CUIRect *pRect, int Corners, SUIAnimator *pAnimator, const ColorRGBA *pDefaultColor, const ColorRGBA *pActiveColor, const ColorRGBA *pHoverColor, float EdgeRounding, const CCommunityIcon *pCommunityIcon)
{
	const bool MouseInside = Ui()->HotItem() == pButtonContainer;
	CUIRect Rect = pAnimator ? *pRect : Ui()->AnimatedButton(pButtonContainer, *pRect);

	if(pAnimator != nullptr)
	{
		auto Time = time_get_nanoseconds();

		if(pAnimator->m_Time + 100ms < Time)
		{
			pAnimator->m_Value = pAnimator->m_Active ? 1 : 0;
			pAnimator->m_Time = Time;
		}

		pAnimator->m_Active = Checked || MouseInside;

		if(pAnimator->m_Active)
			pAnimator->m_Value = std::clamp<float>(pAnimator->m_Value + (Time - pAnimator->m_Time).count() / (double)std::chrono::nanoseconds(100ms).count(), 0, 1);
		else
			pAnimator->m_Value = std::clamp<float>(pAnimator->m_Value - (Time - pAnimator->m_Time).count() / (double)std::chrono::nanoseconds(100ms).count(), 0, 1);

		Rect.w += pAnimator->m_Value * pAnimator->m_WOffset;
		Rect.h += pAnimator->m_Value * pAnimator->m_HOffset;
		Rect.x += pAnimator->m_Value * pAnimator->m_XOffset;
		Rect.y += pAnimator->m_Value * pAnimator->m_YOffset;

		pAnimator->m_Time = Time;
		if(g_Config.m_ClReivMenus)
		{
			const float Scale = Ui()->ButtonPressScale(pButtonContainer);
			Rect.Margin(vec2(Rect.w, Rect.h) * ((1.0f - Scale) * 0.5f), &Rect);
			EdgeRounding *= Scale;
		}
	}

	ColorRGBA ColorMenuTab = ms_ColorTabbarInactive;
	if(pDefaultColor)
		ColorMenuTab = *pDefaultColor;
	if(Checked)
	{
		ColorMenuTab = ms_ColorTabbarActive;
		if(pActiveColor)
			ColorMenuTab = *pActiveColor;
	}
	else if(MouseInside)
	{
		ColorMenuTab = ms_ColorTabbarHover;
		if(pHoverColor)
			ColorMenuTab = *pHoverColor;
	}

	if(g_Config.m_ClReivMenus)
		ReivStyle::DrawElement(Rect, Checked != 0, MouseInside ? 1.0f : 0.0f, EdgeRounding, ColorMenuTab, 0.64f, ReivStyle::TEXT, 0.10f, Corners);
	else
		Rect.Draw(ColorMenuTab, Corners, EdgeRounding);

	if(pAnimator != nullptr && !g_Config.m_ClReivMenus)
	{
		if(pAnimator->m_RepositionLabel)
		{
			Rect.x += Rect.w - pRect->w + Rect.x - pRect->x;
			Rect.y += Rect.h - pRect->h + Rect.y - pRect->y;
		}

		if(!pAnimator->m_ScaleLabel)
		{
			Rect.w = pRect->w;
			Rect.h = pRect->h;
		}
	}

	if(pCommunityIcon)
	{
		CUIRect CommunityIcon;
		Rect.Margin(2.0f, &CommunityIcon);
		m_CommunityIcons.Render(pCommunityIcon, CommunityIcon, true);
	}
	else
	{
		CUIRect Label;
		Rect.HMargin(2.0f, &Label);
		Ui()->DoLabel(&Label, pText, Label.h * CUi::ms_FontmodHeight, TEXTALIGN_MC);
	}

	return Ui()->DoButtonLogic(pButtonContainer, Checked, pRect, BUTTONFLAG_LEFT);
}

int CMenus::DoButton_GridHeader(const void *pId, const char *pText, int Checked, const CUIRect *pRect, int Align)
{
	const CUIRect Visual = g_Config.m_ClReivMenus ? Ui()->AnimatedButton(pId, *pRect) : *pRect;
	const float Scale = pRect->h > 0.0f ? Visual.h / pRect->h : 1.0f;
	if(Checked == 2)
		Visual.Draw(ColorRGBA(1, 0.98f, 0.5f, 0.55f), IGraphics::CORNER_T, 5.0f * Scale);
	else if(Checked)
		Visual.Draw(ColorRGBA(1, 1, 1, 0.5f), IGraphics::CORNER_T, 5.0f * Scale);

	CUIRect Temp;
	Visual.VMargin(5.0f * Scale, &Temp);
	Ui()->DoLabel(&Temp, pText, Visual.h * CUi::ms_FontmodHeight, Align);
	return Ui()->DoButtonLogic(pId, Checked, pRect, BUTTONFLAG_LEFT);
}

int CMenus::DoButton_Favorite(const void *pButtonId, const void *pParentId, bool Checked, const CUIRect *pRect)
{
	if(Checked || (pParentId != nullptr && Ui()->HotItem() == pParentId) || Ui()->HotItem() == pButtonId)
	{
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
		const float Alpha = Ui()->HotItem() == pButtonId ? 0.2f : 0.0f;
		TextRender()->TextColor(Checked ? ColorRGBA(1.0f, 0.85f, 0.3f, 0.8f + Alpha) : ColorRGBA(0.5f, 0.5f, 0.5f, 0.8f + Alpha));
		SLabelProperties Props;
		Props.m_MaxWidth = pRect->w;
		Ui()->DoLabel(pRect, FontIcon::STAR, 12.0f, TEXTALIGN_MC, Props);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		TextRender()->SetRenderFlags(0);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	return Ui()->DoButtonLogic(pButtonId, 0, pRect, BUTTONFLAG_LEFT);
}

int CMenus::DoButton_CheckBox_Common(const void *pId, const char *pText, const char *pBoxText, const CUIRect *pRect, const unsigned Flags)
{
	if(g_Config.m_ClReivMenus && (*pBoxText == '\0' || *pBoxText == 'X' || *pBoxText == 'O'))
	{
		const bool Checked = *pBoxText == 'X';
		const int Clicked = Ui()->DoButtonLogic(pId, 0, pRect, Flags);
		static std::unordered_map<const void *, UiAnimation::CFloat> s_Switches;
		const float Target = *pBoxText == 'O' ? 0.5f : Checked ? 1.0f :
									 0.0f;
		const float Position = s_Switches[pId].Update(time_get_nanoseconds(), Target, UiAnimation::TAB);
		const bool Labeled = pText && *pText && pRect->w >= 70.0f;
		const float Height = std::clamp(pRect->h - 3.0f, 6.0f, Labeled ? 20.0f : 12.0f);
		CUIRect Track, Label;
		pRect->VSplitRight(Height * 2.0f, &Label, &Track);
		Track.HMargin((Track.h - Height) * 0.5f, &Track);
		if(Labeled)
			Label.VSplitRight(8.0f, &Label, nullptr);
		const float Hover = Ui()->ButtonHover(pId);
		Track = Ui()->AnimatedButton(pId, Track);
		const float Padding = Track.h * 0.125f;
		const float Radius = Track.h * 0.5f;
		Track.Draw(ColorRGBA(0x587388).WithAlpha(0.85f + 0.15f * Hover), IGraphics::CORNER_ALL, Radius);
		if(Position > 0.0f)
			Track.Draw(ReivStyle::Bay::Accent.WithAlpha(Position), IGraphics::CORNER_ALL, Radius);
		CUIRect Knob{Track.x + Padding + (Track.w - Track.h) * Position, Track.y + Padding, Track.h - 2 * Padding, Track.h - 2 * Padding};
		Knob.Draw(ReivStyle::TEXT, IGraphics::CORNER_ALL, Knob.h * 0.5f);
		if(Position > 0.0f)
			Knob.Draw(ReivStyle::Bay::Ink.WithAlpha(Position), IGraphics::CORNER_ALL, Knob.h * 0.5f);
		SLabelProperties Props;
		Props.m_MaxWidth = Label.w;
		Props.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&Label, pText, std::min(14.0f, (pRect->h - 4.0f) * CUi::ms_FontmodHeight), TEXTALIGN_ML, Props);
		return Clicked;
	}
	const CUIRect Visual = g_Config.m_ClReivMenus ? Ui()->AnimatedButton(pId, *pRect) : *pRect;
	const float Scale = pRect->h > 0.0f ? Visual.h / pRect->h : 1.0f;
	CUIRect Box, Label;
	Visual.VSplitLeft(Visual.h, &Box, &Label);
	Label.VSplitLeft(5.0f * Scale, nullptr, &Label);

	Box.Margin(2.0f * Scale, &Box);
	const bool Checkable = *pBoxText == 'X';
	if(g_Config.m_ClReivMenus)
	{
		Box.Draw(ColorRGBA(1, 1, 1, 0.12f), IGraphics::CORNER_ALL, 3.0f * Scale);
		Box.Margin(1.0f * Scale, &Box);
		Box.Draw(Checkable ? ReivStyle::CONTROL : ReivStyle::SURFACE.WithAlpha(0.64f + 0.25f * Ui()->ButtonHover(pId)), IGraphics::CORNER_ALL, 2.0f * Scale);
	}
	else
		Box.Draw(ColorRGBA(1, 1, 1, 0.25f * Ui()->ButtonColorMul(pId)), IGraphics::CORNER_ALL, 3.0f * Scale);
	if(Checkable)
	{
		TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&Box, g_Config.m_ClReivMenus ? "\uF00C" : FontIcon::XMARK, Box.h * CUi::ms_FontmodHeight, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	else
	{
		Ui()->DoLabel(&Box, pBoxText, Box.h * CUi::ms_FontmodHeight, TEXTALIGN_MC);
	}

	TextRender()->SetRenderFlags(0);
	Ui()->DoLabel(&Label, pText, Box.h * CUi::ms_FontmodHeight, TEXTALIGN_ML);

	return Ui()->DoButtonLogic(pId, 0, pRect, Flags);
}

bool CMenus::DoLine_RadioMenu(CUIRect &View, const char *pLabel, std::vector<CButtonContainer> &vButtonContainers, const std::vector<const char *> &vLabels, const std::vector<int> &vValues, int &Value)
{
	dbg_assert(vButtonContainers.size() == vValues.size(), "vButtonContainers and vValues must have the same size");
	dbg_assert(vButtonContainers.size() == vLabels.size(), "vButtonContainers and vLabels must have the same size");
	const int N = vButtonContainers.size();
	const float Spacing = 2.0f;
	const float ButtonHeight = 20.0f;
	CUIRect Label, Buttons;
	View.HSplitTop(Spacing, nullptr, &View);
	View.HSplitTop(ButtonHeight, &Buttons, &View);
	Buttons.VSplitMid(&Label, &Buttons, 10.0f);
	Buttons.HMargin(2.0f, &Buttons);
	Ui()->DoLabel(&Label, pLabel, 13.0f, TEXTALIGN_ML);
	const float W = Buttons.w / N;
	bool Pressed = false;
	for(int i = 0; i < N; ++i)
	{
		CUIRect Button;
		Buttons.VSplitLeft(W, &Button, &Buttons);
		int Corner = IGraphics::CORNER_NONE;
		if(i == 0)
			Corner = IGraphics::CORNER_L;
		if(i == N - 1)
			Corner = IGraphics::CORNER_R;
		if(g_Config.m_ClReivMenus)
			Button.VMargin(2.0f, &Button);
		if(g_Config.m_ClReivMenus ?
				ReivStyle::Bay::Button(Ui(), Graphics(), &vButtonContainers[i], Button, vLabels[i], vValues[i] == Value ? ReivStyle::Bay::ERole::Selected : ReivStyle::Bay::ERole::Segment) :
				DoButton_Menu(&vButtonContainers[i], vLabels[i], vValues[i] == Value, &Button, BUTTONFLAG_LEFT, nullptr, Corner))
		{
			Pressed = true;
			Value = vValues[i];
		}
	}
	return Pressed;
}

ColorHSLA CMenus::DoLine_ColorPicker(CButtonContainer *pResetId, const float LineSize, const float LabelSize, const float BottomMargin, CUIRect *pMainRect, const char *pText, unsigned int *pColorValue, const ColorRGBA DefaultColor, bool CheckBoxSpacing, int *pCheckBoxValue, bool Alpha)
{
	CUIRect Section, ColorPickerButton, ResetButton, Label;

	pMainRect->HSplitTop(LineSize, &Section, pMainRect);
	pMainRect->HSplitTop(BottomMargin, nullptr, pMainRect);

	Section.VSplitRight(60.0f, &Section, &ResetButton);
	Section.VSplitRight(8.0f, &Section, nullptr);
	Section.VSplitRight(Section.h, &Section, &ColorPickerButton);
	Section.VSplitRight(8.0f, &Label, nullptr);

	if(pCheckBoxValue != nullptr)
	{
		Label.Margin(2.0f, &Label);
		if(DoButton_CheckBox(pCheckBoxValue, pText, *pCheckBoxValue, &Label))
			*pCheckBoxValue ^= 1;
	}
	else if(CheckBoxSpacing)
	{
		Label.VSplitLeft(Label.h + 5.0f, nullptr, &Label);
	}
	if(pCheckBoxValue == nullptr)
	{
		Ui()->DoLabel(&Label, pText, LabelSize, TEXTALIGN_ML);
	}

	const ColorHSLA PickedColor = DoButton_ColorPicker(&ColorPickerButton, pColorValue, Alpha);

	ResetButton.HMargin(2.0f, &ResetButton);
	if(DoButton_Menu(pResetId, Localize("Reset"), 0, &ResetButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.1f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f)))
	{
		*pColorValue = color_cast<ColorHSLA>(DefaultColor).Pack(Alpha);
	}

	return PickedColor;
}

ColorHSLA CMenus::DoButton_ColorPicker(const CUIRect *pRect, unsigned int *pHslaColor, bool Alpha)
{
	ColorHSLA HslaColor = ColorHSLA(*pHslaColor, Alpha);

	ColorRGBA Outline = ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f);
	Outline.a *= Ui()->ButtonColorMul(pHslaColor);

	CUIRect Rect;
	pRect->Margin(3.0f, &Rect);

	pRect->Draw(Outline, IGraphics::CORNER_ALL, 4.0f);
	Rect.Draw(color_cast<ColorRGBA>(HslaColor), IGraphics::CORNER_ALL, 4.0f);

	if(Ui()->DoButtonLogic(pHslaColor, 0, pRect, BUTTONFLAG_LEFT))
	{
		m_ColorPickerPopupContext.m_pHslaColor = pHslaColor;
		m_ColorPickerPopupContext.m_HslaColor = HslaColor;
		m_ColorPickerPopupContext.m_HsvaColor = color_cast<ColorHSVA>(HslaColor);
		m_ColorPickerPopupContext.m_RgbaColor = color_cast<ColorRGBA>(m_ColorPickerPopupContext.m_HsvaColor);
		m_ColorPickerPopupContext.m_Alpha = Alpha;
		Ui()->ShowPopupColorPicker(Ui()->MouseX(), Ui()->MouseY(), &m_ColorPickerPopupContext);
	}
	else if(Ui()->IsPopupOpen(&m_ColorPickerPopupContext) && m_ColorPickerPopupContext.m_pHslaColor == pHslaColor)
	{
		HslaColor = color_cast<ColorHSLA>(m_ColorPickerPopupContext.m_HsvaColor);
	}

	return HslaColor;
}

int CMenus::DoButton_CheckBoxAutoVMarginAndSet(const void *pId, const char *pText, int *pValue, CUIRect *pRect, float VMargin)
{
	CUIRect CheckBoxRect;
	if(g_Config.m_ClReivMenus && VMargin == 42.0f)
		CheckBoxRect = ReivStyle::Bay::SettingRow(*pRect);
	else
		pRect->HSplitTop(VMargin, &CheckBoxRect, pRect);

	int Logic = DoButton_CheckBox_Common(pId, pText, *pValue ? "X" : "", &CheckBoxRect, BUTTONFLAG_LEFT);

	if(Logic)
		*pValue ^= 1;

	return Logic;
}

int CMenus::DoButton_CheckBox(const void *pId, const char *pText, int Checked, const CUIRect *pRect)
{
	return DoButton_CheckBox_Common(pId, pText, Checked ? "X" : "", pRect, BUTTONFLAG_LEFT);
}

int CMenus::DoButton_CheckBox_Number(const void *pId, const char *pText, int Checked, const CUIRect *pRect)
{
	char aBuf[16];
	str_format(aBuf, sizeof(aBuf), "%d", Checked);
	if(g_Config.m_ClReivMenus && pRect->w > 130.0f)
	{
		CUIRect Label, Number;
		pRect->VSplitRight(44.0f, &Label, &Number);
		Ui()->DoLabel(&Label, pText, std::min(14.0f, Label.h * 0.65f), TEXTALIGN_ML);
		SLabelProperties Props;
		Props.SetColor(ReivStyle::Bay::Accent);
		Number = Ui()->AnimatedButton(pId, Number);
		Ui()->DoLabel(&Number, aBuf, 14.0f, TEXTALIGN_MR, Props);
		return Ui()->DoButtonLogic(pId, 0, pRect, BUTTONFLAG_LEFT | BUTTONFLAG_RIGHT);
	}
	return DoButton_CheckBox_Common(pId, pText, aBuf, pRect, BUTTONFLAG_LEFT | BUTTONFLAG_RIGHT);
}

void CMenus::RenderReivCommunityLayout(CUIRect View, bool Chat, CUIRect &Sidebar, CUIRect &Main)
{
	namespace Bay = ReivStyle::Bay;
	const bool Modern = g_Config.m_ClReivMenus;
	if(Modern)
	{
		View.VSplitLeft(Bay::RailWidth(View.w), &Sidebar, &Main);
		Main.VSplitLeft(Bay::Medium, nullptr, &Main);
		Bay::Panel(Sidebar, Ui()->m_DrawOpacity);
		Bay::Panel(Main, Ui()->m_DrawOpacity);
		Sidebar.Margin(11, &Sidebar);
		Main.Margin(16, &Main);
		CUIRect Back;
		Sidebar.HSplitBottom(36, &Sidebar, &Back);
		Sidebar.HSplitBottom(8, &Sidebar, nullptr);
		static CButtonContainer s_Back;
		if(Bay::Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), Bay::ERole::Navigation, "\uF060"))
		{
			if(Client()->State() == IClient::STATE_ONLINE)
				m_GamePage = PAGE_GAME;
			else
				SetShowStart(true);
		}
	}
	else
	{
		ReivStyle::DrawProfilePanel(View, 0.46f);
		View.Margin(8.0f, &View);
		View.VSplitLeft(std::min(180.0f, View.w * 0.25f), &Sidebar, &Main);
		Main.VSplitLeft(ReivStyle::GAP, nullptr, &Main);
		ReivStyle::DrawProfilePanel(Sidebar, 0.78f);
		ReivStyle::DrawProfilePanel(Main, 0.78f);
		Sidebar.Margin(8.0f, &Sidebar);
		Main.Margin(8.0f, &Main);
	}

	CUIRect Tabs, FriendsButton, ChatButton;
	Sidebar.HSplitTop(Modern ? 30.0f : 24.0f, &Tabs, &Sidebar);
	Sidebar.HSplitTop(Modern ? 12.0f : ReivStyle::GAP, nullptr, &Sidebar);
	Tabs.VSplitMid(&FriendsButton, &ChatButton, 5.0f);
	static CButtonContainer s_Friends, s_Chat;
	const auto Tab = [&](CButtonContainer &Id, const CUIRect &Rect, const char *pLabel, bool Selected) {
		if(Modern)
			return Bay::Button(Ui(), Graphics(), &Id, Rect, pLabel, Selected ? Bay::ERole::Selected : Bay::ERole::Segment);
		ReivStyle::DrawProfileButton(Rect, Selected, Ui()->MouseHovered(&Rect), 4.0f);
		Ui()->DoLabel(&Rect, pLabel, 12.0f, TEXTALIGN_MC);
		return Ui()->DoButtonLogic(&Id, Selected, &Rect, BUTTONFLAG_LEFT) != 0;
	};
	const bool FriendsPressed = Tab(s_Friends, FriendsButton, Localize("Friends"), !Chat);
	const bool ChatPressed = Tab(s_Chat, ChatButton, Localize("Chat"), Chat);
	if((Chat && FriendsPressed) || (!Chat && ChatPressed))
	{
		const int Page = ChatPressed ? PAGE_REIV_MESSENGER : PAGE_REIV_FRIENDS;
		if(Client()->State() == IClient::STATE_ONLINE)
			m_GamePage = Page;
		else
			SetMenuPage(Page);
	}
}

bool CMenus::DoReivProviderButton(CButtonContainer &Id, const CUIRect &Rect, ELoginProvider Provider, const char *pLabel, bool Interactive, bool Linked)
{
	const float Hover = Interactive ? Ui()->ButtonHover(&Id) : 0.0f;
	const CUIRect Visual = Interactive ? Ui()->AnimatedButton(&Id, Rect) : Rect;
	if(m_Popup == POPUP_REIV_ACCOUNT)
		Visual.Draw(ReivStyle::TEXT.WithAlpha(Interactive ? 0.065f + 0.10f * Hover : 0.025f), IGraphics::CORNER_ALL, ReivStyle::Bay::Small);
	else
		ReivStyle::DrawProfileButton(Visual, Linked, Hover, 6.0f);

	CUIRect Symbol, Caption;
	Visual.VMargin(10.0f, &Caption);
	Caption.VSplitLeft(20.0f, &Symbol, &Caption);
	Caption.VSplitLeft(7.0f, nullptr, &Caption);
	if(Provider == ELoginProvider::GUEST)
	{
		SLabelProperties IconLabel;
		IconLabel.SetColor(ReivStyle::Bay::Accent);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&Symbol, "\uF007", 15, TEXTALIGN_MC, IconLabel);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	else
	{
		static const auto s_Steam = Graphics()->LoadTexture("menuimages/reiv-steam.png", IStorage::TYPE_ALL);
		static const auto s_Discord = Graphics()->LoadTexture("menuimages/reiv-discord.png", IStorage::TYPE_ALL);
		static const auto s_Telegram = Graphics()->LoadTexture("menuimages/reiv-telegram.png", IStorage::TYPE_ALL);
		const auto Texture = Provider == ELoginProvider::STEAM ? s_Steam : Provider == ELoginProvider::DISCORD ? s_Discord :
															 s_Telegram;
		const float BoxSize = std::min(Visual.h * 0.8f, 20.0f);
		const bool Discord = Provider == ELoginProvider::DISCORD;
		if(Discord)
		{
			const vec2 TopLeft = Symbol.Center() - vec2(BoxSize, BoxSize) * 0.5f;
			CUIRect Tile{TopLeft.x, TopLeft.y, BoxSize, BoxSize};
			Tile.Draw(ColorRGBA(0x5865F2), IGraphics::CORNER_ALL, BoxSize * 0.28f);
		}
		Graphics()->TextureSet(Texture);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1, 1, 1, 1);
		const float Size = Discord ? BoxSize * 0.72f : BoxSize;
		IGraphics::CQuadItem Quad(Symbol.Center(), vec2(Size, Size));
		Graphics()->QuadsDraw(&Quad, 1);
		Graphics()->QuadsEnd();
		Graphics()->SetColor(1, 1, 1, 1);
	}
	if(Linked)
	{
		CUIRect Marker;
		Caption.VSplitRight(13.0f, &Caption, &Marker);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&Marker, "\uF00C", 10.0f, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	Ui()->DoLabel(&Caption, pLabel, 13.0f, TEXTALIGN_ML, {.m_MaxWidth = Caption.w, .m_StopAtEnd = true});
	return Interactive && Ui()->DoButtonLogic(&Id, 0, &Rect, BUTTONFLAG_LEFT);
}

bool CMenus::DoReivGameButton(CButtonContainer &Id, const CUIRect &Rect, const char *pText, const char *pIcon, bool Active, bool Primary, bool Danger)
{
	namespace Bay = ReivStyle::Bay;
	const ColorRGBA Ink = Danger ? ColorRGBA(1.0f, 0.60f, 0.61f) : Primary ? Bay::Ink :
							       Active          ? Bay::Accent :
										 ReivStyle::TEXT;
	const CUIRect Visual = Bay::Face(Ui(), Graphics(), &Id, Rect, Primary ? Bay::ERole::Primary : Active ? Bay::ERole::Selected :
													       Bay::ERole::Navigation);
	SLabelProperties Props;
	Props.SetColor(Ink.WithMultipliedAlpha(Ui()->m_DrawOpacity));
	CUIRect Caption = Visual;
	if(*pIcon)
	{
		CUIRect Icon;
		if(*pText)
		{
			const float GroupWidth = std::min(Rect.w - 4.0f, TextRender()->TextWidth(11.5f, pText) + 15.0f);
			Rect.VMargin(std::max(0.0f, (Rect.w - GroupWidth) * 0.5f), &Caption);
			Caption.VSplitLeft(12.0f, &Icon, &Caption);
			Caption.VSplitLeft(3.0f, nullptr, &Caption);
		}
		else
			Icon = Rect;
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&Icon, pIcon, *pText ? 10.0f : 11.0f, TEXTALIGN_MC, Props);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	if(*pText)
	{
		Props.m_MaxWidth = Caption.w;
		Props.m_StopAtEnd = true;
		const float NaturalWidth = TextRender()->TextWidth(11.5f, pText);
		const float FontSize = 11.5f * std::min(1.0f, std::max(0.0f, Caption.w - 2.0f) / std::max(1.0f, NaturalWidth));
		Ui()->DoLabel(&Caption, pText, FontSize, TEXTALIGN_MC, Props);
	}
	return Ui()->DoButtonLogic(&Id, 0, &Rect, BUTTONFLAG_LEFT);
}

void CMenus::RenderMenubar(CUIRect Box, IClient::EClientState ClientState)
{
	CUIRect Button;
	if(ClientState == IClient::STATE_ONLINE && g_Config.m_ClReivMenus)
	{
		Box.Margin(7.0f, &Box);
		CUIRect Brand, Divider;
		Box.VSplitLeft(58.0f, &Brand, &Box);
		Box.VSplitLeft(1.0f, &Divider, &Box);
		Divider.HMargin(4.0f, &Divider);
		Divider.Draw(ReivStyle::MUTED.WithAlpha(0.24f), IGraphics::CORNER_NONE, 0.0f);
		static const auto s_Wordmark = Graphics()->LoadTexture("menuimages/reiv-wordmark.png", IStorage::TYPE_ALL);
		if(s_Wordmark.IsValid())
		{
			const float Width = std::min(46.0f, Brand.w);
			const float Height = Width / 3.7f;
			Graphics()->TextureSet(s_Wordmark);
			Graphics()->QuadsBegin();
			Graphics()->SetColor(1.0f, 1.0f, 1.0f, Ui()->m_DrawOpacity);
			const IGraphics::CQuadItem Logo(Brand.Center().x - Width * 0.5f, Brand.Center().y - Height * 0.5f, Width, Height);
			Graphics()->QuadsDrawTL(&Logo, 1);
			Graphics()->QuadsEnd();
		}
		else
			Ui()->DoLabel(&Brand, "REIV", 14.0f, TEXTALIGN_MC);
		Box.VSplitLeft(5.0f, nullptr, &Box);

		static CButtonContainer s_aTools[4], s_aTabs[8];
		const char *apToolIcons[] = {FontIcon::POWER_OFF, FontIcon::GEAR, FontIcon::PEN_TO_SQUARE, FontIcon::CLAPPERBOARD};
		const char *apToolLabels[] = {Localize("Quit"), Localize("Settings"), Localize("Editor"), Localize("Demos")};
		for(int Index = 0; Index < 4; ++Index)
		{
			Box.VSplitRight(Box.h, &Box, &Button);
			if(DoReivGameButton(s_aTools[Index], Button, "", apToolIcons[Index],
				   (Index == 1 && m_GamePage == PAGE_SETTINGS) || (Index == 3 && m_GamePage == PAGE_DEMOS), false, Index == 0))
			{
				if(Index == 0)
				{
					if(GameClient()->Editor()->HasUnsavedData() || (g_Config.m_ClConfirmQuitTime >= 0 && GameClient()->CurrentRaceTime() / 60 >= g_Config.m_ClConfirmQuitTime) ||
						m_MenusIngameTouchControls.UnsavedChanges() || GameClient()->m_TouchControls.HasEditingChanges())
						m_Popup = POPUP_QUIT;
					else
						Client()->Quit();
				}
				else if(Index == 1)
					m_GamePage = PAGE_SETTINGS;
				else if(Index == 2)
					g_Config.m_ClEditor = 1;
				else
					m_GamePage = PAGE_DEMOS;
			}
			Ui()->DoToolTip(&s_aTools[Index], &Button, apToolLabels[Index]);
			Box.VSplitRight(2.0f, &Box, nullptr);
		}
		Box.VSplitRight(4.0f, &Box, nullptr);
		Box.VSplitRight(1.0f, &Box, &Divider);
		Divider.HMargin(4.0f, &Divider);
		Divider.Draw(ReivStyle::MUTED.WithAlpha(0.24f), IGraphics::CORNER_NONE, 0.0f);
		const int aPages[] = {PAGE_GAME, PAGE_PLAYERS, PAGE_SERVER_INFO, PAGE_NETWORK, PAGE_GHOST, PAGE_CALLVOTE, PAGE_PROFILE, PAGE_REIV_MESSENGER};
		const char *apTabs[] = {Localize("Game"), Localize("Players"), Localize("Server info"), Localize("Servers"), Localize("Ghost"), Localize("Call vote"), Localize("Profile"), Localize("Community")};
		const float MaxWidth = Box.w / (GameClient()->m_GameInfo.m_Race ? 8.0f : 7.0f);
		for(size_t Index = 0; Index < std::size(aPages); ++Index)
		{
			if(aPages[Index] == PAGE_GHOST && !GameClient()->m_GameInfo.m_Race)
				continue;
			const float Width = MaxWidth;
			Box.VSplitLeft(Width, &Button, &Box);
			Button.VMargin(1.0f, &Button);
			const bool Active = m_GamePage == aPages[Index] || (m_GamePage == PAGE_REIV_FRIENDS && aPages[Index] == PAGE_REIV_MESSENGER);
			if(DoReivGameButton(s_aTabs[Index], Button, apTabs[Index], "", Active))
			{
				m_GamePage = aPages[Index];
				if(m_GamePage == PAGE_CALLVOTE)
					m_ControlPageOpening = true;
			}
		}
		return;
	}

	int NewPage = -1;
	int ActivePage = -1;
	if(ClientState == IClient::STATE_OFFLINE)
	{
		ActivePage = m_MenuPage;
	}
	else if(ClientState == IClient::STATE_ONLINE)
	{
		ActivePage = m_GamePage;
	}
	else
	{
		dbg_assert_failed("Client state %d is invalid for RenderMenubar", ClientState);
	}

	// First render buttons aligned from right side so remaining
	// width is known when rendering buttons from left side.
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);

	Box.VSplitRight(33.0f, &Box, &Button);
	static CButtonContainer s_QuitButton;
	ColorRGBA QuitColor(1, 0, 0, 0.5f);
	if(DoButton_MenuTab(&s_QuitButton, FontIcon::POWER_OFF, 0, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_QUIT], nullptr, nullptr, &QuitColor, 10.0f))
	{
		if(GameClient()->Editor()->HasUnsavedData() || (GameClient()->CurrentRaceTime() / 60 >= g_Config.m_ClConfirmQuitTime && g_Config.m_ClConfirmQuitTime >= 0) || m_MenusIngameTouchControls.UnsavedChanges() || GameClient()->m_TouchControls.HasEditingChanges())
		{
			m_Popup = POPUP_QUIT;
		}
		else
		{
			Client()->Quit();
		}
	}
	Ui()->DoToolTip(&s_QuitButton, &Button, Localize("Quit"));

	Box.VSplitRight(10.0f, &Box, nullptr);
	Box.VSplitRight(33.0f, &Box, &Button);
	static CButtonContainer s_SettingsButton;
	if(DoButton_MenuTab(&s_SettingsButton, FontIcon::GEAR, ActivePage == PAGE_SETTINGS, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_SETTINGS]))
	{
		NewPage = PAGE_SETTINGS;
	}
	Ui()->DoToolTip(&s_SettingsButton, &Button, Localize("Settings"));

	Box.VSplitRight(10.0f, &Box, nullptr);
	Box.VSplitRight(33.0f, &Box, &Button);
	static CButtonContainer s_EditorButton;
	if(DoButton_MenuTab(&s_EditorButton, FontIcon::PEN_TO_SQUARE, 0, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_EDITOR]))
	{
		g_Config.m_ClEditor = 1;
	}
	Ui()->DoToolTip(&s_EditorButton, &Button, Localize("Editor"));

	if(ClientState == IClient::STATE_OFFLINE)
	{
		Box.VSplitRight(10.0f, &Box, nullptr);
		Box.VSplitRight(33.0f, &Box, &Button);
		static CButtonContainer s_DemoButton;
		if(DoButton_MenuTab(&s_DemoButton, FontIcon::CLAPPERBOARD, ActivePage == PAGE_DEMOS, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_DEMOBUTTON]))
		{
			NewPage = PAGE_DEMOS;
		}
		Ui()->DoToolTip(&s_DemoButton, &Button, Localize("Demos"));
		Box.VSplitRight(10.0f, &Box, nullptr);

		Box.VSplitLeft(33.0f, &Button, &Box);

		bool GotNewsOrUpdate = false;

#if defined(CONF_AUTOUPDATE)
		int State = Updater()->GetCurrentState();
		bool NeedUpdate = str_comp(Client()->LatestVersion(), "0");
		if(State == IUpdater::CLEAN && NeedUpdate)
		{
			GotNewsOrUpdate = true;
		}
#endif

		GotNewsOrUpdate |= (bool)g_Config.m_UiUnreadNews;

		ColorRGBA HomeButtonColorAlert(0, 1, 0, 0.25f);
		ColorRGBA HomeButtonColorAlertHover(0, 1, 0, 0.5f);
		ColorRGBA *pHomeButtonColor = nullptr;
		ColorRGBA *pHomeButtonColorHover = nullptr;

		const char *pHomeScreenButtonLabel = FontIcon::HOUSE;
		if(GotNewsOrUpdate)
		{
			pHomeScreenButtonLabel = FontIcon::NEWSPAPER;
			pHomeButtonColor = &HomeButtonColorAlert;
			pHomeButtonColorHover = &HomeButtonColorAlertHover;
		}

		static CButtonContainer s_StartButton;
		if(DoButton_MenuTab(&s_StartButton, pHomeScreenButtonLabel, false, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_HOME], pHomeButtonColor, pHomeButtonColor, pHomeButtonColorHover, 10.0f))
		{
			m_ShowStart = true;
		}
		Ui()->DoToolTip(&s_StartButton, &Button, Localize("Main menu"));

		const float BrowserButtonWidth = 75.0f;
		Box.VSplitLeft(10.0f, nullptr, &Box);
		Box.VSplitLeft(BrowserButtonWidth, &Button, &Box);
		static CButtonContainer s_InternetButton;
		if(DoButton_MenuTab(&s_InternetButton, FontIcon::EARTH_AMERICAS, ActivePage == PAGE_INTERNET, &Button, IGraphics::CORNER_T, &m_aAnimatorsBigPage[BIG_TAB_INTERNET]))
		{
			NewPage = PAGE_INTERNET;
		}
		Ui()->DoToolTip(&s_InternetButton, &Button, Localize("Internet"));

		Box.VSplitLeft(BrowserButtonWidth, &Button, &Box);
		static CButtonContainer s_LanButton;
		if(DoButton_MenuTab(&s_LanButton, FontIcon::NETWORK_WIRED, ActivePage == PAGE_LAN, &Button, IGraphics::CORNER_T, &m_aAnimatorsBigPage[BIG_TAB_LAN]))
		{
			NewPage = PAGE_LAN;
		}
		Ui()->DoToolTip(&s_LanButton, &Button, Localize("LAN"));

		Box.VSplitLeft(BrowserButtonWidth, &Button, &Box);
		static CButtonContainer s_FavoritesButton;
		if(DoButton_MenuTab(&s_FavoritesButton, FontIcon::STAR, ActivePage == PAGE_FAVORITES, &Button, IGraphics::CORNER_T, &m_aAnimatorsBigPage[BIG_TAB_FAVORITES]))
		{
			NewPage = PAGE_FAVORITES;
		}
		Ui()->DoToolTip(&s_FavoritesButton, &Button, Localize("Favorites"));

		const std::vector<const CCommunity *> vpFavoriteCommunities = ServerBrowser()->FavoriteCommunities();
		const int MaxPage = PAGE_FAVORITES + vpFavoriteCommunities.size();
		if(
			!Ui()->IsPopupOpen() &&
			CLineInput::GetActiveInput() == nullptr &&
			(g_Config.m_UiPage >= PAGE_INTERNET && g_Config.m_UiPage <= MaxPage) &&
			(m_MenuPage >= PAGE_INTERNET && m_MenuPage <= PAGE_FAVORITE_COMMUNITY_5))
		{
			if(Input()->KeyPress(KEY_RIGHT))
			{
				NewPage = g_Config.m_UiPage + 1;
				if(NewPage > MaxPage)
					NewPage = PAGE_INTERNET;
			}
			if(Input()->KeyPress(KEY_LEFT))
			{
				NewPage = g_Config.m_UiPage - 1;
				if(NewPage < PAGE_INTERNET)
					NewPage = MaxPage;
			}
		}

		size_t FavoriteCommunityIndex = 0;
		static CButtonContainer s_aFavoriteCommunityButtons[5];
		static_assert(std::size(s_aFavoriteCommunityButtons) == (size_t)PAGE_FAVORITE_COMMUNITY_5 - PAGE_FAVORITE_COMMUNITY_1 + 1);
		static_assert(std::size(s_aFavoriteCommunityButtons) == (size_t)BIT_TAB_FAVORITE_COMMUNITY_5 - BIT_TAB_FAVORITE_COMMUNITY_1 + 1);
		static_assert(std::size(s_aFavoriteCommunityButtons) == (size_t)IServerBrowser::TYPE_FAVORITE_COMMUNITY_5 - IServerBrowser::TYPE_FAVORITE_COMMUNITY_1 + 1);
		for(const CCommunity *pCommunity : vpFavoriteCommunities)
		{
			if(Box.w < BrowserButtonWidth + 82.0f)
				break;
			Box.VSplitLeft(BrowserButtonWidth, &Button, &Box);
			const int Page = PAGE_FAVORITE_COMMUNITY_1 + FavoriteCommunityIndex;
			if(DoButton_MenuTab(&s_aFavoriteCommunityButtons[FavoriteCommunityIndex], FontIcon::ELLIPSIS, ActivePage == Page, &Button, IGraphics::CORNER_T, &m_aAnimatorsBigPage[BIT_TAB_FAVORITE_COMMUNITY_1 + FavoriteCommunityIndex], nullptr, nullptr, nullptr, 10.0f, m_CommunityIcons.Find(pCommunity->Id())))
			{
				NewPage = Page;
			}
			Ui()->DoToolTip(&s_aFavoriteCommunityButtons[FavoriteCommunityIndex], &Button, pCommunity->Name());

			++FavoriteCommunityIndex;
			if(FavoriteCommunityIndex >= std::size(s_aFavoriteCommunityButtons))
				break;
		}
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		Box.VSplitLeft(std::min(82.0f, Box.w), &Button, &Box);
		static CButtonContainer s_ProfileTab;
		if(DoButton_MenuTab(&s_ProfileTab, Localize("Profile"), ActivePage == PAGE_PROFILE, &Button, IGraphics::CORNER_T))
			NewPage = PAGE_PROFILE;

		TextRender()->SetRenderFlags(0);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}
	else
	{
		TextRender()->SetRenderFlags(0);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);

		// online menus
		if(g_Config.m_ClReivMenus)
		{
			CUIRect Brand, Divider;
			Box.VSplitLeft(51.0f, &Brand, &Box);
			Box.VSplitLeft(1.0f, &Divider, &Box);
			Divider.HMargin(7.0f, &Divider);
			Divider.Draw(ReivStyle::MUTED.WithAlpha(0.35f), IGraphics::CORNER_NONE, 0.0f);
			SLabelProperties BrandStyle;
			BrandStyle.SetColor(ReivStyle::BLUE);
			Ui()->DoLabel(&Brand, "REIV", 12.0f, TEXTALIGN_MC, BrandStyle);
			Box.VSplitLeft(5.0f, nullptr, &Box);
		}
		const float TabScale = g_Config.m_ClReivMenus ? std::clamp((Box.w - 47.0f) / 610.0f, 0.4f, 0.78f) : 1.0f;
		Box.VSplitLeft(90.0f * TabScale, &Button, &Box);
		static CButtonContainer s_GameButton;
		static SUIAnimator s_aGameTabAnimators[6]{};
		for(auto &Animator : s_aGameTabAnimators)
		{
			Animator.m_YOffset = -2.5f;
			Animator.m_HOffset = 2.5f;
		}
		if(DoButton_MenuTab(&s_GameButton, Localize("Game"), ActivePage == PAGE_GAME, &Button, IGraphics::CORNER_TL, &s_aGameTabAnimators[0]))
			NewPage = PAGE_GAME;

		Box.VSplitLeft(90.0f * TabScale, &Button, &Box);
		static CButtonContainer s_PlayersButton;
		if(DoButton_MenuTab(&s_PlayersButton, Localize("Players"), ActivePage == PAGE_PLAYERS, &Button, IGraphics::CORNER_NONE, &s_aGameTabAnimators[1]))
			NewPage = PAGE_PLAYERS;

		Box.VSplitLeft(130.0f * TabScale, &Button, &Box);
		static CButtonContainer s_ServerInfoButton;
		if(DoButton_MenuTab(&s_ServerInfoButton, Localize("Server info"), ActivePage == PAGE_SERVER_INFO, &Button, IGraphics::CORNER_NONE, &s_aGameTabAnimators[2]))
			NewPage = PAGE_SERVER_INFO;

		Box.VSplitLeft(90.0f * TabScale, &Button, &Box);
		static CButtonContainer s_NetworkButton;
		if(DoButton_MenuTab(&s_NetworkButton, Localize("Servers"), ActivePage == PAGE_NETWORK, &Button, IGraphics::CORNER_NONE, &s_aGameTabAnimators[3]))
			NewPage = PAGE_NETWORK;

		if(GameClient()->m_GameInfo.m_Race)
		{
			Box.VSplitLeft(90.0f * TabScale, &Button, &Box);
			static CButtonContainer s_GhostButton;
			if(DoButton_MenuTab(&s_GhostButton, Localize("Ghost"), ActivePage == PAGE_GHOST, &Button, IGraphics::CORNER_NONE, &s_aGameTabAnimators[4]))
				NewPage = PAGE_GHOST;
		}

		Box.VSplitLeft(100.0f * TabScale, &Button, &Box);
		Box.VSplitLeft(4.0f, nullptr, &Box);
		static CButtonContainer s_CallVoteButton;
		if(DoButton_MenuTab(&s_CallVoteButton, Localize("Call vote"), ActivePage == PAGE_CALLVOTE, &Button, IGraphics::CORNER_TR, &s_aGameTabAnimators[5]))
		{
			NewPage = PAGE_CALLVOTE;
			m_ControlPageOpening = true;
		}
		static CButtonContainer s_MessengerTab;
		Box.VSplitLeft(std::min(73.0f, std::max(24.0f, Box.w - 53.0f)), &Button, &Box);
		if(DoButton_MenuTab(&s_MessengerTab, Localize("Community"), ActivePage == PAGE_REIV_MESSENGER || ActivePage == PAGE_REIV_FRIENDS, &Button, IGraphics::CORNER_T))
			NewPage = PAGE_REIV_MESSENGER;
		{
			static float s_IngameMsgBadgeAnim = 0.0f;
			RenderNotificationBadge(Button, MessengerUnreadCount(), s_IngameMsgBadgeAnim, 0.80f, 1.0f);
		}

		if(Box.w >= 10.0f + 33.0f + 10.0f)
		{
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);

			Box.VSplitRight(10.0f, &Box, nullptr);
			Box.VSplitRight(33.0f, &Box, &Button);
			static CButtonContainer s_DemoButton;
			if(DoButton_MenuTab(&s_DemoButton, FontIcon::CLAPPERBOARD, ActivePage == PAGE_DEMOS, &Button, IGraphics::CORNER_T, &m_aAnimatorsSmallPage[SMALL_TAB_DEMOBUTTON]))
			{
				NewPage = PAGE_DEMOS;
			}
			Ui()->DoToolTip(&s_DemoButton, &Button, Localize("Demos"));
			Box.VSplitRight(10.0f, &Box, nullptr);

			TextRender()->SetRenderFlags(0);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}
	}

	if(NewPage != -1)
	{
		if(ClientState == IClient::STATE_OFFLINE)
			SetMenuPage(NewPage);
		else
			m_GamePage = NewPage;
	}
}

void CMenus::RenderLoadingDirect(const char *pCaption, const char *pContent, std::optional<float> Progress)
{
	// TODO: not supported right now due to separate render thread

	// make sure that we don't render for each little thing we load
	// because that will slow down loading if we have vsync
	// make sure we otherwise update the progressbar if we have one for a smoother animation
	const std::chrono::nanoseconds Now = time_get_nanoseconds();

	/* Limit FPS to something reasonable. Ideally the values would just be stored and the rendering would be on a **consistent** timer with 60Hz
	 * Waiting for calls of this function makes the rendering stutter, which you can notice with the background
	 */
	int RefreshRate = g_Config.m_GfxVsync || !Progress.has_value() ? 60 : (in_range(g_Config.m_GfxRefreshRate, 1, 300) ? g_Config.m_GfxRefreshRate : 300);
	if(RefreshRate > 0 && Now - m_LoadingState.m_LastRender < std::chrono::nanoseconds(1s) / RefreshRate)
		return;

	// need up date this here to get correct
	ms_GuiColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));

	Ui()->MapScreen();

	if(Client()->IsServerConnection() && (Client()->State() == IClient::STATE_CONNECTING || Client()->State() == IClient::STATE_LOADING))
	{
		m_LoadingState.m_LastRender = Now;
		RenderReivConnection(pContent && pContent[0] ? pContent : pCaption);
		Client()->UpdateAndSwap();
		return;
	}

	if(g_Config.m_ClReivMenus)
	{
		m_LoadingState.m_LastRender = Now;
		const CUIRect Screen = *Ui()->Screen();
		DrawReivMenuBackground(Graphics(), Screen);
		if(g_Config.m_ClIslandSnow)
		{
			const auto Snowflake = Graphics()->IsConfigModernAPI() ? IGraphics::CTextureHandle{} : GameClient()->m_Effects.WeatherSprite(1);
			const auto SnowTime = time_get();
			for(int Layer = 0; Layer < 5; ++Layer)
				ReivStyle::DrawIslandSnow(Graphics(), *Ui()->Screen(), 0.0f, 0.55f + 0.21f * Layer,
					0.44f + 0.055f * Layer, SnowTime, Snowflake, 17 + Layer, false);
		}
		using namespace ReivStyle::Bay;
		const float Width = std::min(398.0f, Screen.w - 32.0f);
		CUIRect Card{Screen.Center().x - Width * 0.5f, Screen.Center().y - 62, Width, 124};
		SoftShadow(Graphics(), Card, Large, 1);
		Panel(Card, 1, Large);
		Card.Margin(20, &Card);
		CUIRect Title, Stage, Bar, Percent;
		Card.HSplitTop(29, &Title, &Card);
		Card.HSplitTop(4, nullptr, &Card);
		Card.HSplitTop(22, &Stage, &Card);
		SLabelProperties Props;
		Props.m_EllipsisAtEnd = true;
		if(Progress)
		{
			Title.VSplitRight(62, &Title, &Percent);
			char aProgress[16];
			str_format(aProgress, sizeof(aProgress), "%d%%", round_to_int(std::clamp(*Progress, 0.0f, 1.0f) * 100));
			Props.SetColor(Accent);
			Ui()->DoLabel(&Percent, aProgress, 16, TEXTALIGN_MR, Props);
		}
		Props.SetColor(ReivStyle::TEXT);
		Props.m_MaxWidth = Title.w;
		Ui()->DoLabel(&Title, pCaption, 18, TEXTALIGN_ML, Props);
		Props.SetColor(ReivStyle::MUTED);
		Props.m_MaxWidth = Stage.w;
		Ui()->DoLabel(&Stage, pContent ? pContent : "", 12, TEXTALIGN_ML, Props);
		Card.HSplitBottom(5, nullptr, &Bar);
		Bar.Draw(ReivStyle::TEXT.WithAlpha(0.13f), IGraphics::CORNER_ALL, 3.0f);
		if(Progress)
			Bar.w *= std::clamp(*Progress, 0.0f, 1.0f);
		else
		{
			const float Phase = 0.5f + 0.5f * std::sin(ReivSpaceTime() * 2.5f);
			Bar.x += Bar.w * 0.72f * Phase;
			Bar.w *= 0.28f;
		}
		if(Bar.w > 0)
			ReivStyle::DrawGradient(Graphics(), Bar, 1, std::min(2.5f, Bar.w * 0.5f));
		Client()->UpdateAndSwap();
		return;
	}

	if(GameClient()->m_MenuBackground.IsLoading())
	{
		// Avoid rendering while loading the menu background as this would otherwise
		// cause the regular menu background to be rendered for a few frames while
		// the menu background is not loaded yet.
		return;
	}
	if(!GameClient()->m_MenuBackground.Render())
	{
		RenderBackground();
	}

	m_LoadingState.m_LastRender = Now;

	CUIRect Box;
	Ui()->Screen()->Margin(160.0f, &Box);

	Graphics()->TextureClear();
	Box.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.5f), IGraphics::CORNER_ALL, 15.0f);
	Box.Margin(20.0f, &Box);

	CUIRect Label;
	Box.HSplitTop(24.0f, &Label, &Box);
	Ui()->DoLabel(&Label, pCaption, 24.0f, TEXTALIGN_MC);

	Box.HSplitTop(20.0f, nullptr, &Box);
	Box.HSplitTop(24.0f, &Label, &Box);
	Ui()->DoLabel(&Label, pContent, 20.0f, TEXTALIGN_MC);

	if(Progress.has_value())
	{
		CUIRect ProgressBar;
		Box.HSplitBottom(30.0f, &Box, nullptr);
		Box.HSplitBottom(25.0f, &Box, &ProgressBar);
		ProgressBar.VMargin(20.0f, &ProgressBar);
		Ui()->RenderProgressBar(ProgressBar, std::clamp(Progress.value(), 0.0f, 1.0f));
	}

	Graphics()->SetColor(1.0, 1.0, 1.0, 1.0);

	Client()->UpdateAndSwap();
}

void CMenus::RenderLoading(const char *pCaption, const char *pContent, int IncreaseCounter)
{
	// does not support multithreading

	const int CurLoadRenderCount = m_LoadingState.m_Current;
	m_LoadingState.m_Current += IncreaseCounter;
	dbg_assert(m_LoadingState.m_Current <= m_LoadingState.m_Total, "Invalid progress for RenderLoading");
	RenderLoadingDirect(pCaption, pContent, m_LoadingState.m_Total > 0 ? std::make_optional(CurLoadRenderCount / (float)m_LoadingState.m_Total) : std::nullopt);
}

void CMenus::FinishLoading()
{
	m_LoadingState.m_Current = 0;
	m_LoadingState.m_Total = 0;
}

void CMenus::RenderNews(CUIRect MainView)
{
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_NEWS);

	g_Config.m_UiUnreadNews = false;

	MainView.Draw(ms_ColorTabbarActive, IGraphics::CORNER_B, 10.0f);

	MainView.HSplitTop(10.0f, nullptr, &MainView);
	MainView.VSplitLeft(15.0f, nullptr, &MainView);

	CUIRect Label;

	const char *pStr = Client()->News();
	char aLine[256];
	while((pStr = str_next_token(pStr, "\n", aLine, sizeof(aLine))))
	{
		const int Len = str_length(aLine);
		if(Len > 0 && aLine[0] == '|' && aLine[Len - 1] == '|')
		{
			MainView.HSplitTop(30.0f, &Label, &MainView);
			aLine[Len - 1] = '\0';
			Ui()->DoLabel(&Label, aLine + 1, 20.0f, TEXTALIGN_ML);
		}
		else
		{
			MainView.HSplitTop(20.0f, &Label, &MainView);
			Ui()->DoLabel(&Label, aLine, 15.f, TEXTALIGN_ML);
		}
	}
}

void CMenus::OnInterfacesInit(CGameClient *pClient)
{
	CComponentInterfaces::OnInterfacesInit(pClient);
	m_MenusIngameTouchControls.OnInterfacesInit(pClient);
	m_MenusSettingsControls.OnInterfacesInit(pClient);
	m_MenusStart.OnInterfacesInit(pClient);
	m_CommunityIcons.OnInterfacesInit(pClient);
}

void CMenus::OnInit()
{
	m_aMenuCursorTextures[0] = Graphics()->LoadTexture("menuimages/ui_pointer.png", IStorage::TYPE_ALL);
	if(g_Config.m_ClShowWelcome)
	{
		m_Popup = POPUP_LANGUAGE;
		m_CreateDefaultFavoriteCommunities = true;
	}

	if(g_Config.m_UiPage >= PAGE_FAVORITE_COMMUNITY_1 && g_Config.m_UiPage <= PAGE_FAVORITE_COMMUNITY_5 &&
		(size_t)(g_Config.m_UiPage - PAGE_FAVORITE_COMMUNITY_1) >= ServerBrowser()->FavoriteCommunities().size())
	{
		// Reset page to internet when there is no favorite community for this page.
		g_Config.m_UiPage = PAGE_INTERNET;
	}

	if(g_Config.m_ClSkipStartMenu)
	{
		m_ShowStart = false;
	}
	m_MenuPage = g_Config.m_UiPage;

	m_RefreshButton.Init(Ui(), -1);
	m_ConnectButton.Init(Ui(), -1);

	Console()->Chain("add_favorite", ConchainFavoritesUpdate, this);
	Console()->Chain("remove_favorite", ConchainFavoritesUpdate, this);
	Console()->Chain("add_friend", ConchainFriendlistUpdate, this);
	Console()->Chain("remove_friend", ConchainFriendlistUpdate, this);

	Console()->Chain("add_excluded_community", ConchainCommunitiesUpdate, this);
	Console()->Chain("remove_excluded_community", ConchainCommunitiesUpdate, this);
	Console()->Chain("add_excluded_country", ConchainCommunitiesUpdate, this);
	Console()->Chain("remove_excluded_country", ConchainCommunitiesUpdate, this);
	Console()->Chain("add_excluded_type", ConchainCommunitiesUpdate, this);
	Console()->Chain("remove_excluded_type", ConchainCommunitiesUpdate, this);

	Console()->Chain("ui_page", ConchainUiPageUpdate, this);

	Console()->Chain("snd_enable", ConchainUpdateMusicState, this);
	Console()->Chain("snd_enable_music", ConchainUpdateMusicState, this);
	Console()->Chain("cl_background_entities", ConchainBackgroundEntities, this);

	Console()->Chain("cl_assets_entities", ConchainAssetsEntities, this);
	Console()->Chain("cl_asset_game", ConchainAssetGame, this);
	Console()->Chain("cl_asset_emoticons", ConchainAssetEmoticons, this);
	Console()->Chain("cl_asset_particles", ConchainAssetParticles, this);
	Console()->Chain("cl_asset_hud", ConchainAssetHud, this);
	Console()->Chain("cl_asset_extras", ConchainAssetExtras, this);

	Console()->Chain("demo_play", ConchainDemoPlay, this);
	Console()->Chain("demo_speed", ConchainDemoSpeed, this);

	m_TextureBlob = Graphics()->LoadTexture("blob.png", IStorage::TYPE_ALL);

	// setup load amount
	m_LoadingState.m_Current = 0;
	m_LoadingState.m_Total = g_pData->m_NumImages + GameClient()->ComponentCount();
	if(!g_Config.m_ClThreadsoundloading)
		m_LoadingState.m_Total += g_pData->m_NumSounds;

	m_IsInit = true;

	// load menu images
	m_vMenuImages.clear();
	Storage()->ListDirectory(IStorage::TYPE_ALL, "menuimages", MenuImageScan, this);

	m_CommunityIcons.Load();

	// Quad for the direction arrows above the player
	m_DirectionQuadContainerIndex = Graphics()->CreateQuadContainer(false);
	Graphics()->QuadContainerAddSprite(m_DirectionQuadContainerIndex, 0.f, 0.f, 22.f);
	Graphics()->QuadContainerUpload(m_DirectionQuadContainerIndex);
}

void CMenus::ConchainBackgroundEntities(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	if(pResult->NumArguments())
	{
		CMenus *pSelf = (CMenus *)pUserData;
		if(str_comp(g_Config.m_ClBackgroundEntities, pSelf->GameClient()->m_Background.MapName()) != 0)
			pSelf->GameClient()->m_Background.LoadBackground();
	}
}

void CMenus::ConchainUpdateMusicState(IConsole::IResult *pResult, void *pUserData, IConsole::FCommandCallback pfnCallback, void *pCallbackUserData)
{
	pfnCallback(pResult, pCallbackUserData);
	auto *pSelf = (CMenus *)pUserData;
	if(pResult->NumArguments())
		pSelf->UpdateMusicState();
}

void CMenus::UpdateMusicState()
{
	const bool ShouldPlay = Client()->State() == IClient::STATE_OFFLINE && g_Config.m_SndEnable && g_Config.m_SndMusic;
	if(ShouldPlay && !GameClient()->m_Sounds.IsPlaying(SOUND_MENU))
		GameClient()->m_Sounds.Enqueue(CSounds::CHN_MUSIC, SOUND_MENU);
	else if(!ShouldPlay && GameClient()->m_Sounds.IsPlaying(SOUND_MENU))
		GameClient()->m_Sounds.Stop(SOUND_MENU);
	if(!ShouldPlay)
		GameClient()->m_MapSounds.StopAll();
}

void CMenus::PopupMessage(const char *pTitle, const char *pMessage, const char *pButtonLabel, int NextPopup, FPopupButtonCallback pfnButtonCallback)
{
	// reset active item
	Ui()->SetActiveItem(nullptr);

	str_copy(m_aPopupTitle, pTitle);
	str_copy(m_aPopupMessage, pMessage);
	str_copy(m_aPopupButtons[BUTTON_CONFIRM].m_aLabel, pButtonLabel);
	m_aPopupButtons[BUTTON_CONFIRM].m_NextPopup = NextPopup;
	m_aPopupButtons[BUTTON_CONFIRM].m_pfnCallback = pfnButtonCallback;
	m_Popup = POPUP_MESSAGE;
}

void CMenus::PopupConfirm(const char *pTitle, const char *pMessage, const char *pConfirmButtonLabel, const char *pCancelButtonLabel,
	FPopupButtonCallback pfnConfirmButtonCallback, int ConfirmNextPopup, FPopupButtonCallback pfnCancelButtonCallback, int CancelNextPopup)
{
	// reset active item
	Ui()->SetActiveItem(nullptr);

	str_copy(m_aPopupTitle, pTitle);
	str_copy(m_aPopupMessage, pMessage);
	str_copy(m_aPopupButtons[BUTTON_CONFIRM].m_aLabel, pConfirmButtonLabel);
	m_aPopupButtons[BUTTON_CONFIRM].m_NextPopup = ConfirmNextPopup;
	m_aPopupButtons[BUTTON_CONFIRM].m_pfnCallback = pfnConfirmButtonCallback;
	str_copy(m_aPopupButtons[BUTTON_CANCEL].m_aLabel, pCancelButtonLabel);
	m_aPopupButtons[BUTTON_CANCEL].m_NextPopup = CancelNextPopup;
	m_aPopupButtons[BUTTON_CANCEL].m_pfnCallback = pfnCancelButtonCallback;
	m_Popup = POPUP_CONFIRM;
}

void CMenus::PopupWarning(const char *pTopic, const char *pBody, const char *pButton, std::chrono::nanoseconds Duration)
{
	// no multiline support for console
	std::string BodyStr = pBody;
	std::replace(BodyStr.begin(), BodyStr.end(), '\n', ' ');
	log_warn("client", "%s: %s", pTopic, BodyStr.c_str());

	Ui()->SetActiveItem(nullptr);

	str_copy(m_aMessageTopic, pTopic);
	str_copy(m_aMessageBody, pBody);
	str_copy(m_aMessageButton, pButton);
	m_Popup = POPUP_WARNING;
	SetActive(true);

	m_PopupWarningDuration = Duration;
	m_PopupWarningLastTime = time_get_nanoseconds();
}

bool CMenus::CanDisplayWarning() const
{
	return m_Popup == POPUP_NONE;
}

void CMenus::Render()
{
	Ui()->MapScreen();
	Ui()->SetMouseSlow(false);
	if(Client()->State() == IClient::STATE_OFFLINE && m_Popup == POPUP_NONE && !g_Config.m_ClReivAccountChoice && !m_JoinTutorial.m_Queued)
		m_Popup = POPUP_REIV_ACCOUNT;

	static int s_Frame = 0;
	if(s_Frame == 0)
	{
		RefreshBrowserTab(true);
		s_Frame++;
	}
	else if(s_Frame == 1)
	{
		UpdateMusicState();
		s_Frame++;
	}
	else
	{
		m_CommunityIcons.Update();
	}

	// Initially add DDNet as favorite community and select its tab.
	// This must be delayed until the DDNet info is available.
	if(m_CreateDefaultFavoriteCommunities &&
		ServerBrowser()->DDNetInfoAvailable())
	{
		m_CreateDefaultFavoriteCommunities = false;
		if(!g_Config.m_ClReivMenus && ServerBrowser()->Community(IServerBrowser::COMMUNITY_DDNET) != nullptr)
		{
			ServerBrowser()->FavoriteCommunitiesFilter().Clear();
			ServerBrowser()->FavoriteCommunitiesFilter().Add(IServerBrowser::COMMUNITY_DDNET);
			SetMenuPage(PAGE_FAVORITE_COMMUNITY_1);
			ServerBrowser()->Refresh(IServerBrowser::TYPE_FAVORITE_COMMUNITY_1);
		}
	}
	if(m_JoinTutorial.m_Queued && m_Popup == POPUP_NONE)
	{
		const char *pAddr = ServerBrowser()->GetTutorialServer();
		if(pAddr)
		{
			Client()->Connect(pAddr);
		}
		else
		{
			m_Popup = POPUP_JOIN_TUTORIAL;
		}
		m_JoinTutorial.m_Queued = false;
	}

	// Determine the client state once before rendering because it can change
	// while rendering which causes frames with broken user interface.
	const IClient::EClientState ClientState = Client()->State();
	if(ClientState == IClient::STATE_CONNECTING || (ClientState == IClient::STATE_LOADING && Client()->IsServerConnection()))
	{
		RenderReivConnection();
		return;
	}

	if(ClientState == IClient::STATE_ONLINE || ClientState == IClient::STATE_DEMOPLAYBACK)
	{
		ms_ColorTabbarInactive = ms_ColorTabbarInactiveIngame;
		ms_ColorTabbarActive = ms_ColorTabbarActiveIngame;
		ms_ColorTabbarHover = ms_ColorTabbarHoverIngame;
	}
	else
	{
		if(g_Config.m_ClReivMenus || m_Popup == POPUP_REIV_ACCOUNT || m_Popup == POPUP_REIV_GUEST)
		{
			Ui()->MapScreen();
			DrawReivMenuBackground(Graphics(), *Ui()->Screen(), m_ShowStart);
			if(g_Config.m_ClIslandSnow)
			{
				const auto Snowflake = Graphics()->IsConfigModernAPI() ? IGraphics::CTextureHandle{} : GameClient()->m_Effects.WeatherSprite(1);
				const auto Now = time_get();
				for(int Layer = 0; Layer < 5; ++Layer)
					ReivStyle::DrawIslandSnow(Graphics(), *Ui()->Screen(), 0.0f, 0.55f + 0.21f * Layer,
						0.44f + 0.055f * Layer, Now, Snowflake, 17 + Layer, false);
			}
		}
		else if(!GameClient()->m_MenuBackground.Render())
		{
			RenderBackground();
		}
		Ui()->MapScreen();

		ms_ColorTabbarInactive = ms_ColorTabbarInactiveOutgame;
		ms_ColorTabbarActive = g_Config.m_ClReivMenus ? ms_ColorTabbarActiveOutgame : ColorRGBA(0, 0, 0, 0.5f);
		ms_ColorTabbarHover = ms_ColorTabbarHoverOutgame;
	}

	CUIRect Screen = *Ui()->Screen();
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK || m_Popup != POPUP_NONE)
	{
		Screen.Margin(10.0f, &Screen);
	}

	if(m_QuitClosingAt && (m_Popup != POPUP_QUIT || time_get() - m_QuitClosingAt >= 16 * time_freq() / 100))
	{
		if(m_Popup == POPUP_QUIT)
			m_Popup = POPUP_NONE;
		m_QuitClosingAt = 0;
	}
	const int Window = ClientState * 1000 + (m_Popup != POPUP_NONE                       ? 400 + m_Popup :
							ClientState == IClient::STATE_ONLINE ? 100 :
							m_ShowStart                          ? 50 :
											       100 + (m_MenuPage == PAGE_REIV_MESSENGER ? PAGE_REIV_FRIENDS : m_MenuPage));
	if(m_TransitionWindow != Window)
	{
		m_TransitionWindow = Window;
		m_WindowTransition = time_get();
	}
	const float Motion = 1.0f - std::clamp((time_get() - m_WindowTransition) / (0.17f * time_freq()), 0.0f, 1.0f);
	if(m_Popup != POPUP_NONE || !g_Config.m_ClReivMenus)
	{
		Screen.y += 7.0f * Motion * Motion;
		Screen.h -= 7.0f * Motion * Motion;
	}

	switch(ClientState)
	{
	case IClient::STATE_QUITTING:
	case IClient::STATE_RESTARTING:
		// Render nothing except menu background. This should not happen for more than one frame.
		return;

	case IClient::STATE_LOADING:
		RenderDemoLoading(Screen);
		break;

	case IClient::STATE_OFFLINE:
		if(m_Popup != POPUP_NONE)
		{
			if(g_Config.m_ClReivMenus && m_ShowStart && m_Popup == POPUP_QUIT && (Motion > 0.0f || m_QuitClosingAt))
			{
				const bool Enabled = Ui()->Enabled();
				Ui()->SetEnabled(false);
				const float T = m_QuitClosingAt ? std::clamp((time_get() - m_QuitClosingAt) / (0.16f * time_freq()), 0.0f, 1.0f) : Motion;
				Ui()->m_DrawOpacity = m_QuitClosingAt ? UiAnimation::EaseIn(T) : 1.0f - UiAnimation::EaseIn(1.0f - T);
				m_MenusStart.RenderStartMenu(Screen, true);
				Ui()->m_DrawOpacity = 1.0f;
				Ui()->SetEnabled(Enabled);
			}
			RenderPopupFullscreen(Screen);
		}
		else if(m_ShowStart)
		{
			m_MenusStart.RenderStartMenu(Screen);
		}
		else
		{
			const bool MessengerPage = m_MenuPage == PAGE_REIV_MESSENGER;
			const bool CustomPage = m_MenuPage == PAGE_PROFILE || m_MenuPage == PAGE_REIV_FRIENDS || m_MenuPage == PAGE_REIV_WORKSHOP || MessengerPage || (g_Config.m_ClReivMenus && (m_MenuPage == PAGE_DEMOS || m_MenuPage == PAGE_SETTINGS || (m_MenuPage >= PAGE_INTERNET && m_MenuPage <= PAGE_FAVORITE_COMMUNITY_5)));
			const bool OwnProfile = g_Config.m_ClReivMenus && m_MenuPage == PAGE_PROFILE && m_FriendProfileId.empty();
			const bool Community = g_Config.m_ClReivMenus && (MessengerPage || (m_MenuPage == PAGE_REIV_FRIENDS && m_FriendProfileId.empty()));
			const bool Workshop = g_Config.m_ClReivMenus && m_MenuPage == PAGE_REIV_WORKSHOP;
			const bool SidebarSettings = OwnProfile || Community || Workshop || (g_Config.m_ClReivMenus && m_MenuPage == PAGE_DEMOS) ||
						     (CustomPage && (m_MenuPage == PAGE_SETTINGS || (m_MenuPage >= PAGE_INTERNET && m_MenuPage <= PAGE_FAVORITE_COMMUNITY_5)));
			const bool ReivHeaderVisible = !SidebarSettings && CustomPage && (g_Config.m_ClReivMenus || m_MenuPage == PAGE_REIV_FRIENDS || MessengerPage);
			CUIRect TabBar, MainView;
			Screen.HSplitTop(CustomPage ? 0.0f : 24.0f, &TabBar, &MainView);
			CUIRect ReivHeader;
			if(SidebarSettings)
				MainView.Margin(16.0f, &MainView);
			else if(ReivHeaderVisible)
			{
				MainView.Margin(12.0f, &MainView);
				MainView.HSplitTop(39.0f, &ReivHeader, &MainView);
				MainView.HSplitTop(ReivStyle::GAP, nullptr, &MainView);
			}

			if(m_MenuPage == PAGE_NEWS)
			{
				RenderNews(MainView);
			}
			else if(m_MenuPage >= PAGE_INTERNET && m_MenuPage <= PAGE_FAVORITE_COMMUNITY_5)
			{
				RenderServerbrowser(MainView);
			}
			else if(m_MenuPage == PAGE_DEMOS)
			{
				RenderDemoBrowser(MainView);
			}
			else if(m_MenuPage == PAGE_SETTINGS)
			{
				RenderSettings(MainView);
			}
			else if(m_MenuPage != PAGE_PROFILE && m_MenuPage != PAGE_REIV_FRIENDS && m_MenuPage != PAGE_REIV_WORKSHOP && !MessengerPage)
			{
				dbg_assert_failed("Invalid m_MenuPage: %d", m_MenuPage);
			}

			if(!CustomPage)
				RenderMenubar(TabBar, ClientState);
			else if(Community)
			{
				if(MessengerPage)
					RenderReivMessenger(MainView);
				else
					RenderReivFriends(MainView);
			}
			else if(Workshop)
			{
				ReivStyle::Bay::Panel(MainView, Ui()->m_DrawOpacity);
				MainView.Margin(11, &MainView);
				CUIRect Back;
				MainView.HSplitBottom(36, nullptr, &Back);
				Back.VSplitLeft(168, &Back, nullptr);
				static CButtonContainer s_Back;
				if(ReivStyle::Bay::Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ReivStyle::Bay::ERole::Navigation, "\uF060"))
					SetShowStart(true);
			}
			else if(OwnProfile)
				RenderLocalProfile(MainView, nullptr);
			else if(!SidebarSettings)
			{
				CUIRect Tools, Close, Settings;
				const bool ViewingFriend = (m_MenuPage == PAGE_REIV_FRIENDS || m_MenuPage == PAGE_PROFILE) && !m_FriendProfileId.empty();
				if(ReivHeaderVisible)
				{
					if(m_MenuPage == PAGE_PROFILE)
						ReivStyle::DrawShadow(ReivHeader, ReivStyle::PANEL_RADIUS);
					ReivStyle::DrawProfilePanel(ReivHeader, 0.84f);
					if(g_Config.m_ClIslandSnow)
					{
						const auto Snowflake = Graphics()->IsConfigModernAPI() ? IGraphics::CTextureHandle{} : GameClient()->m_Effects.WeatherSprite(1);
						const float SnowScale = Ui()->Screen()->h / ReivStyle::ISLAND_REFERENCE_HEIGHT * (g_Config.m_ClIslandSize / 100.0f);
						ReivStyle::DrawIslandSnow(Graphics(), ReivHeader, ReivStyle::PANEL_RADIUS, SnowScale, Ui()->m_DrawOpacity, time_get(), Snowflake);
					}
					ReivHeader.Margin(8.0f, &Tools);
					CUIRect Title, Accent;
					Tools.VSplitLeft(3.0f, &Accent, &Title);
					Accent.HMargin((Accent.h - 15.0f) * 0.5f, &Accent);
					ReivStyle::DrawVerticalGradient(Graphics(), Accent, 0.95f, 1.0f);
					Title.VSplitLeft(10.0f, nullptr, &Title);
					Title.VSplitRight((m_MenuPage == PAGE_PROFILE || ViewingFriend) ? 163.0f : 58.0f, &Title, nullptr);
					const char *pTitle = (m_MenuPage == PAGE_PROFILE || ViewingFriend) ? Localize("Profile") :
							     m_MenuPage == PAGE_REIV_FRIENDS               ? Localize("Community") :
							     MessengerPage                                 ? Localize("Community") :
							     m_MenuPage == PAGE_REIV_WORKSHOP              ? Localize("Workshop") :
							     m_MenuPage == PAGE_SETTINGS                   ? Localize("Settings") :
							     m_MenuPage == PAGE_DEMOS                      ? Localize("Demos") :
													     Localize("Servers");
					Ui()->DoLabel(&Title, pTitle, 17.0f, TEXTALIGN_ML);
				}
				else
				{
					Screen.HSplitTop(23.0f, &Tools, nullptr);
					Tools.VSplitRight(4.0f, &Tools, nullptr);
				}
				Tools.VSplitRight(23.0f, &Tools, &Close);
				Tools.VSplitRight(4.0f, &Tools, nullptr);
				Tools.VSplitRight(23.0f, nullptr, &Settings);
				static CButtonContainer s_ClosePage, s_PageSettings;
				TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
				const bool ClosePressed = DoButton_Menu(&s_ClosePage, FontIcon::XMARK, 0, &Close, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.12f, 0.12f, 0.17f, 0.92f));
				const bool SettingsPressed = m_MenuPage != PAGE_SETTINGS && m_MenuPage != PAGE_DEMOS && m_MenuPage != PAGE_PROFILE && m_MenuPage != PAGE_REIV_FRIENDS && !MessengerPage && DoButton_Menu(&s_PageSettings, FontIcon::GEAR, 0, &Settings, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.12f, 0.12f, 0.17f, 0.92f));
				TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
				Ui()->DoToolTip(&s_ClosePage, &Close, Localize("Close"));
				if(m_MenuPage != PAGE_SETTINGS && m_MenuPage != PAGE_DEMOS && m_MenuPage != PAGE_PROFILE && m_MenuPage != PAGE_REIV_FRIENDS && !MessengerPage)
					Ui()->DoToolTip(&s_PageSettings, &Settings, Localize("Settings"));
				if(m_MenuPage == PAGE_PROFILE && g_Config.m_ClReivMenus && !ViewingFriend)
				{
					CUIRect Source;
					ReivHeader.Margin(8.0f, &Source);
					Source.VSplitRight(23.0f + ReivStyle::GAP, &Source, nullptr);
					Source.VSplitRight(124.0f, nullptr, &Source);
					RenderProfileSourceSwitch(Source);
				}
				if(m_MenuPage == PAGE_REIV_WORKSHOP)
					ReivStyle::DrawProfilePanel(MainView, 0.84f);
				if(m_MenuPage == PAGE_PROFILE)
					RenderLocalProfile(MainView, ViewingFriend ? m_FriendProfileId.c_str() : nullptr);
				if(m_MenuPage == PAGE_REIV_FRIENDS)
					RenderReivFriends(MainView);
				if(MessengerPage)
					RenderReivMessenger(MainView);
				const bool BackPressed = ClosePressed || (ViewingFriend && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE));
				if(BackPressed && !ReturnToMessengerFromProfile())
				{
					if(ViewingFriend)
					{
						m_FriendProfileId.clear();
						GameClient()->m_LocalProfile.Sync().ViewFriendProfile("");
					}
					else
						SetShowStart(true);
				}
				else if(SettingsPressed)
					SetMenuPage(PAGE_SETTINGS);
			}
		}
		break;

	case IClient::STATE_ONLINE:
		if(m_Popup != POPUP_NONE)
		{
			RenderPopupFullscreen(Screen);
		}
		else
		{
			CUIRect TabBar, MainView;
			const bool ReivMenu = g_Config.m_ClReivMenus;
			if(ReivMenu)
			{
				Screen.VMargin(16.0f, &Screen);
				Screen.HMargin(8.0f, &Screen);
			}
			Screen.HSplitTop(ReivMenu ? 38.0f : 24.0f, &TabBar, &MainView);
			if(ReivMenu)
				MainView.HSplitTop(5.0f, nullptr, &MainView);

			const float MorphT = std::clamp((time_get() - m_IslandMenuOpened) / (0.20f * time_freq()), 0.0f, 1.0f);
			const float Scale = Ui()->Screen()->h / 300.0f;
			if(ReivMenu)
			{
				const float Height = m_GamePage == PAGE_GAME ? (g_Config.m_ClTouchControls ? 116.0f : 81.0f) : Screen.h;
				ReivIsland::Expanded = {Screen.x / Scale, Screen.y / Scale, Screen.w / Scale, Height / Scale};
				if(m_MenuOpenedFromIsland && UiAnimation::Enabled() && MorphT < 1 && ReivIsland::Rest.w > 0)
				{
					ReivIsland::Draw(mix(ReivIsland::From, 1.0f, UiAnimation::EaseIn(MorphT)), Scale);
					break;
				}
				ReivIsland::Fraction = 1;
			}
			const bool Community = m_GamePage == PAGE_REIV_FRIENDS || m_GamePage == PAGE_REIV_MESSENGER;
			const bool Morph = !ReivMenu && !Community && UiAnimation::Enabled() && MorphT < 1.0f;
			if(Morph)
			{
				const float Ease = UiAnimation::EaseIn(MorphT);
				const float StartWidth = m_MenuOpenedFromIsland ? std::min(GameClient()->m_Hud.IslandWidth() * Scale, Screen.w) : Screen.w;
				const float StartHeight = m_MenuOpenedFromIsland ? GameClient()->m_Hud.IslandHeight() * Scale : 2.0f;
				const float Width = mix(StartWidth, Screen.w, Ease);
				const float FullHeight = m_GamePage == PAGE_GAME ? (ReivMenu ? (g_Config.m_ClTouchControls ? 114.0f : 79.0f) : (g_Config.m_ClTouchControls ? 104.0f : 69.0f)) : Screen.h;
				CUIRect Reveal{Screen.x + (Screen.w - Width) * 0.5f, Screen.y, Width, mix(StartHeight, FullHeight, Ease)};
				const ColorRGBA Top(0.075f, 0.19f, 0.22f, (1.0f - Ease) * 0.83f);
				const ColorRGBA Bottom(0.055f, 0.07f, 0.09f, (1.0f - Ease) * 0.83f);
				if(m_MenuOpenedFromIsland)
					Graphics()->DrawRect4(Reveal.x, Reveal.y, Reveal.w, Reveal.h, Top, Top, Bottom, Bottom, IGraphics::CORNER_ALL, mix(15.0f, 8.0f, Ease));
				CUIRect Clip = Reveal;
				Clip.y -= 5.0f;
				Clip.h += 5.0f;
				Ui()->ClipEnable(&Clip);
				Ui()->m_DrawOpacity = Ease;
			}
			if(ReivMenu)
			{
				const bool OwnPanels = Community || m_GamePage == PAGE_PLAYERS || m_GamePage == PAGE_SERVER_INFO || m_GamePage == PAGE_SETTINGS || m_GamePage == PAGE_NETWORK ||
						       m_GamePage == PAGE_DEMOS || (m_GamePage == PAGE_PROFILE && m_FriendProfileId.empty());
				CUIRect Reveal = MainView;
				if(m_GamePage == PAGE_GAME)
					Reveal.h = g_Config.m_ClTouchControls ? 73.0f : 38.0f;
				if(!OwnPanels)
					ReivStyle::Bay::Panel(Reveal, Ui()->m_DrawOpacity, ReivStyle::Bay::Medium);
				Ui()->ClipEnable(&Reveal);
			}
			if(m_GamePage == PAGE_GAME)
				RenderGame(MainView);
			else if(m_GamePage == PAGE_PLAYERS)
			{
				RenderPlayers(MainView);
			}
			else if(m_GamePage == PAGE_SERVER_INFO)
			{
				RenderServerInfo(MainView);
			}
			else if(m_GamePage == PAGE_NETWORK)
			{
				RenderInGameNetwork(MainView);
			}
			else if(m_GamePage == PAGE_GHOST)
			{
				RenderGhost(MainView);
			}
			else if(m_GamePage == PAGE_CALLVOTE)
			{
				RenderServerControl(MainView);
			}
			else if(m_GamePage == PAGE_DEMOS)
			{
				RenderDemoBrowser(MainView);
			}
			else if(m_GamePage == PAGE_PROFILE)
			{
				RenderLocalProfile(MainView, m_FriendProfileId.empty() ? nullptr : m_FriendProfileId.c_str());
			}
			else if(m_GamePage == PAGE_REIV_MESSENGER)
			{
				RenderReivMessenger(MainView);
			}
			else if(m_GamePage == PAGE_REIV_FRIENDS)
			{
				RenderReivFriends(MainView);
			}
			else if(m_GamePage == PAGE_SETTINGS)
			{
				RenderSettings(MainView);
			}
			else
			{
				dbg_assert_failed("Invalid m_GamePage: %d", m_GamePage);
			}

			if(ReivMenu)
			{
				Ui()->ClipDisable();
				ReivStyle::Bay::Panel(TabBar, Ui()->m_DrawOpacity, ReivStyle::Bay::Medium);
			}
			RenderMenubar(TabBar, ClientState);
			if(Morph)
			{
				Ui()->m_DrawOpacity = 1.0f;
				Ui()->ClipDisable();
			}
		}
		break;

	case IClient::STATE_DEMOPLAYBACK:
		if(m_Popup != POPUP_NONE)
		{
			RenderPopupFullscreen(Screen);
		}
		else
		{
			RenderDemoPlayer(Screen);
		}
		break;
	}

	Ui()->RenderPopupMenus();

	// Prevent UI elements from being hovered while a key reader is active
	if(GameClient()->m_KeyBinder.IsActive())
	{
		Ui()->SetHotItem(nullptr);
	}

	// Handle this escape hotkey after popup menus
	if(!m_ShowStart && ClientState == IClient::STATE_OFFLINE && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
	{
		m_ShowStart = true;
	}
}

namespace
{
	constexpr const char *DEFAULT_ONBOARDING_NICKNAME = "nameless tee";
}

void CMenus::RenderReivOnboarding(CUIRect Screen)
{
	using namespace ReivStyle::Bay;
	static bool s_Credits = false;
	const int Page = m_Popup;
	if(Page == POPUP_LANGUAGE)
		s_Credits = false;
	const bool Language = Page == POPUP_LANGUAGE;
	const bool Welcome = Page == POPUP_FIRST_LAUNCH;
	const bool Nickname = Page == POPUP_REIV_NAME;
	const bool Existing = Page == POPUP_POINTS;
	const bool Account = Page == POPUP_REIV_ACCOUNT;
	// These steps have no Back action. Do not toggle the underlying main menu.
	if(Language || Account)
		Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE);
	const bool Taken = Existing && Client()->InfoState() == IClient::EInfoState::SUCCESS && Client()->Points() > 50;
	if(Existing && Client()->InfoState() == IClient::EInfoState::SUCCESS && !Taken)
	{
		m_Popup = POPUP_NONE;
		return;
	}

	const float Width = std::min(Screen.w - 40, 510.0f);
	const float Height = std::min(Screen.h - 40, Language || (Welcome && s_Credits) ? 470.0f : Welcome ? 315.0f :
											   Account         ? 392.0f :
													     286.0f);
	CUIRect Card{Screen.Center().x - Width * 0.5f, Screen.Center().y - Height * 0.5f, Width, Height};
	SoftShadow(Graphics(), Card, Large, 1);
	Panel(Card, 1, Large);
	CUIRect Content, Step, Title, Caption, Actions;
	Card.Margin(22, &Content);
	Content.HSplitTop(4, &Step, &Content);
	const int Current = Language ? 0 : Welcome      ? (s_Credits ? 2 : 1) :
				   Nickname || Existing ? 3 :
							  4;
	const float Segment = (Step.w - 24) / 5;
	for(int Index = 0; Index < 5; ++Index)
	{
		CUIRect Part{Step.x + (Segment + 6) * Index, Step.y, Segment, Step.h};
		Part.Draw(Index <= Current ? Accent : ReivStyle::TEXT.WithAlpha(0.10f), IGraphics::CORNER_ALL, 2);
	}
	Content.HSplitTop(14, nullptr, &Content);
	Content.HSplitTop(32, &Title, &Content);
	Content.HSplitTop(9, nullptr, &Content);
	Content.HSplitTop(Language || (Welcome && s_Credits) ? 0 : 32, &Caption, &Content);
	Content.HSplitBottom(36, &Content, &Actions);
	Content.HSplitBottom(14, &Content, nullptr);

	const char *pTitle = Language ? Localize("Language") :
			     Welcome  ? (s_Credits ? Localize("Credits") : Localize("Welcome to DDNet")) :
			     Nickname ? Localize("Nickname") :
			     Existing ? Localize("Existing Player") :
			     Account  ? Localize("Reiv account") :
					Localize("Guest account");
	Ui()->DoLabel(&Title, pTitle, 23.0f, TEXTALIGN_ML, {.m_MaxWidth = Title.w});
	const auto BodyText = [&](CUIRect Row, const char *pText, float Size = 13.0f) {
		SLabelProperties Props;
		Props.m_MaxWidth = Row.w;
		Props.SetColor(ReivStyle::MUTED);
		Ui()->DoLabel(&Row, pText, Size, TEXTALIGN_TL, Props);
	};
	static CButtonContainer s_Continue, s_Back;
	CUIRect Back, Next;
	Actions.VSplitMid(&Back, &Next, 8.0f);
	const auto Finish = [&] {
		m_Popup = POPUP_NONE;
	};
	const auto Primary = [&](CButtonContainer &Id, const CUIRect &Rect, const char *pLabel) {
		const auto Outline = TextRender()->GetTextOutlineColor();
		TextRender()->TextOutlineColor(Outline.WithAlpha(0));
		const bool Clicked = Button(Ui(), Graphics(), &Id, Rect, pLabel, ERole::Primary);
		TextRender()->TextOutlineColor(Outline);
		return Clicked;
	};
	if(Language)
	{
		Content.HSplitTop(4, nullptr, &Content);
		CUIRect Continue;
		Continue = Next;
		if(RenderLanguageSelection(Content) || Primary(s_Continue, Continue, Localize("Continue")) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			m_Popup = POPUP_FIRST_LAUNCH;
	}
	else if(Welcome && s_Credits)
	{
		RenderSettingsCredits(Content);
		if(Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Segment) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			s_Credits = false;
		else if(Primary(s_Continue, Next, Localize("Continue")) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			m_Popup = POPUP_REIV_NAME;
	}
	else if(Welcome)
	{
		BodyText(Caption, Localize("DDraceNetwork is a cooperative online game where the goal is for you and your group of tees to reach the finish line of the map. As a newcomer you should start on Novice servers, which host the easiest maps. Consider the ping to choose a server close to you."));
		Content.HSplitTop(58.0f, nullptr, &Content);
		BodyText(Content, Localize("Use k key to kill (restart), q to pause and watch other players. See settings for other key binds."));
		if(Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Segment) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_LANGUAGE;
		else if(Primary(s_Continue, Next, Localize("Continue")) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			s_Credits = true;
	}
	else if(Nickname)
	{
		BodyText(Caption, Localize("Please enter your nickname below."));
		CUIRect Field, Option;
		Content.HSplitTop(34.0f, &Field, &Content);
		Content.HSplitTop(9.0f, nullptr, &Content);
		Content.HSplitTop(26.0f, &Option, &Content);
		static CLineInput s_PlayerNameInput(g_Config.m_PlayerName, sizeof(g_Config.m_PlayerName));
		s_PlayerNameInput.SetEmptyText(DEFAULT_ONBOARDING_NICKNAME);
		Ui()->DoEditBox(&s_PlayerNameInput, &Field, 14.0f);
		if(DoButton_CheckBox(&g_Config.m_BrIndicateFinished, Localize("Show DDNet map finishes in server browser"), g_Config.m_BrIndicateFinished, &Option))
			g_Config.m_BrIndicateFinished ^= 1;
		BodyText(Content, Localize("transmits your player name to info.ddnet.org"), 10.0f);
		if(Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Segment) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_FIRST_LAUNCH;
		else if(Primary(s_Continue, Next, Localize("Continue")) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			if(!g_Config.m_PlayerName[0])
				s_PlayerNameInput.Set(DEFAULT_ONBOARDING_NICKNAME);
			Client()->RequestDDNetInfo();
			if(g_Config.m_BrIndicateFinished)
				m_Popup = POPUP_POINTS;
			else
				Finish();
		}
	}
	else if(Existing)
	{
		char aMessage[256];
		if(Taken)
			str_format(aMessage, sizeof(aMessage), Localize("Your nickname '%s' is already used (%d points). Do you still want to use it?"), Client()->PlayerName(), Client()->Points());
		else
			str_copy(aMessage, Client()->InfoState() == IClient::EInfoState::ERROR ? Localize("Could not check for existing player with your name. Check your internet connection.") : Localize("Checking for existing player with your name"));
		BodyText(Caption, aMessage);
		if(Client()->InfoState() == IClient::EInfoState::LOADING)
			Ui()->RenderProgressSpinner(Content.Center(), 12.0f, {});
		if(Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Segment) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_REIV_NAME;
		else if((Taken || Client()->InfoState() == IClient::EInfoState::ERROR) &&
			(Primary(s_Continue, Next, Localize("Use nickname")) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER)))
			Finish();
	}
	else if(Account)
	{
		auto &Sync = GameClient()->m_LocalProfile.Sync();
		BodyText(Caption, Localize("Choose how to sign in or continue as a guest."));
		CUIRect Steam, Discord, Telegram, Guest;
		for(CUIRect *pRow : {&Steam, &Discord, &Telegram, &Guest})
		{
			Content.HSplitTop(44, pRow, &Content);
			if(pRow != &Guest)
				Content.HSplitTop(8, nullptr, &Content);
		}
		static CButtonContainer s_Steam, s_Discord, s_Telegram, s_Guest;
		const bool Ready = !Sync.ProviderFlowBusy();
		if(DoReivProviderButton(s_Steam, Steam, ELoginProvider::STEAM, "Steam", Ready))
			Sync.RequestSteamLogin();
		if(DoReivProviderButton(s_Discord, Discord, ELoginProvider::DISCORD, "Discord", Ready))
			Sync.RequestDiscordLogin();
		DoReivProviderButton(s_Telegram, Telegram, ELoginProvider::TELEGRAM, "Telegram", false);
		if(DoReivProviderButton(s_Guest, Guest, ELoginProvider::GUEST, Localize("Continue as guest")))
			m_Popup = POPUP_REIV_GUEST;
		Actions.HMargin(3.0f, &Actions);
		BodyText(Actions, Localize(Sync.Status()), 11.0f);
		if(g_Config.m_ClReivIdentity || str_comp(Sync.Status(), "Discord account linked") == 0)
		{
			g_Config.m_ClReivAccountChoice = 1;
			Finish();
		}
	}
	else
	{
		BodyText(Caption, Localize("A guest account will be created."));
		BodyText(Content, Localize("You may lose access to your profile after reinstalling the client or changing devices unless you save your recovery key."));
		if(Button(Ui(), Graphics(), &s_Back, Back, Localize("Back"), ERole::Segment) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_REIV_ACCOUNT;
		else if(Primary(s_Continue, Next, Localize("Continue as guest")))
		{
			GameClient()->m_LocalProfile.Sync().UseGuestProfile();
			g_Config.m_ClReivAccountChoice = 1;
			Finish();
		}
	}
}

void CMenus::RenderPopupFullscreen(CUIRect Screen)
{
	if(m_Popup == POPUP_REIV_ACCOUNT || m_Popup == POPUP_REIV_GUEST ||
		(g_Config.m_ClReivMenus && (m_Popup == POPUP_LANGUAGE || m_Popup == POPUP_FIRST_LAUNCH ||
						   m_Popup == POPUP_REIV_NAME || m_Popup == POPUP_POINTS)))
	{
		RenderReivOnboarding(Screen);
		return;
	}

	char aBuf[1536];
	const char *pTitle = "";
	const char *pExtraText = "";
	const char *pButtonText = "";
	bool TopAlign = false;

	ColorRGBA BgColor = ColorRGBA(0.0f, 0.0f, 0.0f, 0.5f);
	if(m_Popup == POPUP_MESSAGE || m_Popup == POPUP_CONFIRM)
	{
		pTitle = m_aPopupTitle;
		pExtraText = m_aPopupMessage;
		TopAlign = true;
	}
	else if(m_Popup == POPUP_DISCONNECTED)
	{
		pTitle = Localize("Disconnected");
		pExtraText = Client()->ErrorString();
		pButtonText = Localize("Ok");
		if(Client()->ReconnectTime() > 0)
		{
			str_format(aBuf, sizeof(aBuf), Localize("Reconnect in %d sec"), (int)((Client()->ReconnectTime() - time_get()) / time_freq()) + 1);
			pTitle = Client()->ErrorString();
			pExtraText = aBuf;
			pButtonText = Localize("Abort");
		}
	}
	else if(m_Popup == POPUP_RENAME_DEMO)
	{
		dbg_assert(m_DemolistSelectedIndex >= 0, "m_DemolistSelectedIndex invalid for POPUP_RENAME_DEMO");
		pTitle = m_vpFilteredDemos[m_DemolistSelectedIndex]->m_IsDir ? Localize("Rename folder") : Localize("Rename demo");
	}
#if defined(CONF_VIDEORECORDER)
	else if(m_Popup == POPUP_RENDER_DEMO)
	{
		pTitle = Localize("Render demo");
	}
	else if(m_Popup == POPUP_RENDER_DONE)
	{
		pTitle = Localize("Render complete");
	}
#endif
	else if(m_Popup == POPUP_PASSWORD)
	{
		pTitle = Localize("Password incorrect");
		pButtonText = Localize("Try again");
	}
	else if(m_Popup == POPUP_RESTART)
	{
		pTitle = Localize("Restart");
		pExtraText = Localize("Are you sure that you want to restart?");
	}
	else if(m_Popup == POPUP_QUIT)
	{
		pTitle = Localize("Quit");
		pExtraText = Localize("Are you sure that you want to quit?");
	}
	else if(m_Popup == POPUP_FIRST_LAUNCH)
	{
		pTitle = Localize("Welcome to DDNet");
		str_format(aBuf, sizeof(aBuf), "%s\n\n%s\n\n%s\n\n%s",
			Localize("DDraceNetwork is a cooperative online game where the goal is for you and your group of tees to reach the finish line of the map. As a newcomer you should start on Novice servers, which host the easiest maps. Consider the ping to choose a server close to you."),
			Localize("Use k key to kill (restart), q to pause and watch other players. See settings for other key binds."),
			Localize("It's recommended that you check the settings to adjust them to your liking before joining a server."),
			Localize("Please enter your nickname below."));
		pExtraText = aBuf;
		pButtonText = Localize("Ok");
		TopAlign = true;
	}
	else if(m_Popup == POPUP_JOIN_TUTORIAL)
	{
		pTitle = Localize("Joining Tutorial server");
	}
	else if(m_Popup == POPUP_POINTS)
	{
		pTitle = Localize("Existing Player");
		if(Client()->InfoState() == IClient::EInfoState::SUCCESS && Client()->Points() > 50)
		{
			str_format(aBuf, sizeof(aBuf), Localize("Your nickname '%s' is already used (%d points). Do you still want to use it?"), Client()->PlayerName(), Client()->Points());
			pExtraText = aBuf;
			TopAlign = true;
		}
		else
		{
			pExtraText = Localize("Checking for existing player with your name");
		}
	}
	else if(m_Popup == POPUP_WARNING)
	{
		BgColor = ColorRGBA(0.5f, 0.0f, 0.0f, 0.7f);
		pTitle = m_aMessageTopic;
		pExtraText = m_aMessageBody;
		pButtonText = m_aMessageButton;
		TopAlign = true;
	}
	else if(m_Popup == POPUP_SAVE_SKIN)
	{
		pTitle = Localize("Save skin");
		pExtraText = Localize("Are you sure you want to save your skin? If a skin with this name already exists, it will be replaced.");
	}

	CUIRect Box, Part;
	Box = Screen;
	if(m_Popup != POPUP_FIRST_LAUNCH)
	{
		Box.Margin(150.0f, &Box);
		const float Progress = m_QuitClosingAt ?
					       1.0f - std::clamp((time_get() - m_QuitClosingAt) / (0.16f * time_freq()), 0.0f, 1.0f) :
					       std::clamp((time_get() - m_WindowTransition) / (0.18f * time_freq()), 0.0f, 1.0f);
		const float Ease = m_QuitClosingAt ? 1.0f - UiAnimation::EaseIn(1.0f - Progress) : UiAnimation::EaseIn(Progress);
		const float Scale = 0.73f + 0.27f * Ease;
		Box.x += Box.w * (1.0f - Scale) * 0.5f;
		Box.y += Box.h * (1.0f - Scale) * 0.5f;
		Box.w *= Scale;
		Box.h *= Scale;
		BgColor.a *= Ease;
		Ui()->m_DrawOpacity = Ease;
	}

	// Background
	if(g_Config.m_ClReivMenus && m_Popup == POPUP_QUIT)
	{
		ReivStyle::DrawPanel(Box, 0.88f * Ui()->m_DrawOpacity);
	}
	else
		Box.Draw(BgColor, IGraphics::CORNER_ALL, 15.0f);

	// Title
	{
		CUIRect Title;
		Box.HSplitTop(20.0f, nullptr, &Box);
		Box.HSplitTop(24.0f, &Title, &Box);
		Box.HSplitTop(20.0f, nullptr, &Box);
		Title.VMargin(20.0f, &Title);

		const float TitleFontSize = 24.0f;
		if(TextRender()->TextWidth(TitleFontSize, pTitle) > Title.w)
			Ui()->DoLabel(&Title, pTitle, TitleFontSize, TEXTALIGN_ML, {.m_MaxWidth = Title.w});
		else
			Ui()->DoLabel(&Title, pTitle, TitleFontSize, TEXTALIGN_MC);
	}

	// Extra text (optional)
	if(m_Popup != POPUP_JOIN_TUTORIAL)
	{
		CUIRect ExtraText;
		Box.HSplitTop(24.0f, &ExtraText, &Box);
		ExtraText.VMargin(20.0f, &ExtraText);
		if(pExtraText[0] != '\0')
		{
			const float ExtraTextFontSize = m_Popup == POPUP_FIRST_LAUNCH ? 16.0f : 20.0f;

			if(TopAlign)
				Ui()->DoLabel(&ExtraText, pExtraText, ExtraTextFontSize, TEXTALIGN_TL, {.m_MaxWidth = ExtraText.w});
			else if(TextRender()->TextWidth(ExtraTextFontSize, pExtraText) > ExtraText.w)
				Ui()->DoLabel(&ExtraText, pExtraText, ExtraTextFontSize, TEXTALIGN_ML, {.m_MaxWidth = ExtraText.w});
			else
				Ui()->DoLabel(&ExtraText, pExtraText, ExtraTextFontSize, TEXTALIGN_MC);
		}
	}

	if(m_Popup == POPUP_MESSAGE || m_Popup == POPUP_CONFIRM)
	{
		CUIRect ButtonBar;
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &ButtonBar);
		ButtonBar.VMargin(100.0f, &ButtonBar);

		if(m_Popup == POPUP_MESSAGE)
		{
			static CButtonContainer s_ButtonConfirm;
			if(DoButton_Menu(&s_ButtonConfirm, m_aPopupButtons[BUTTON_CONFIRM].m_aLabel, 0, &ButtonBar) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			{
				m_Popup = m_aPopupButtons[BUTTON_CONFIRM].m_NextPopup;
				(this->*m_aPopupButtons[BUTTON_CONFIRM].m_pfnCallback)();
			}
		}
		else if(m_Popup == POPUP_CONFIRM)
		{
			CUIRect CancelButton, ConfirmButton;
			ButtonBar.VSplitMid(&CancelButton, &ConfirmButton, 40.0f);

			static CButtonContainer s_ButtonCancel;
			if(DoButton_Menu(&s_ButtonCancel, m_aPopupButtons[BUTTON_CANCEL].m_aLabel, 0, &CancelButton) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			{
				m_Popup = m_aPopupButtons[BUTTON_CANCEL].m_NextPopup;
				(this->*m_aPopupButtons[BUTTON_CANCEL].m_pfnCallback)();
			}

			static CButtonContainer s_ButtonConfirm;
			if(DoButton_Menu(&s_ButtonConfirm, m_aPopupButtons[BUTTON_CONFIRM].m_aLabel, 0, &ConfirmButton) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			{
				m_Popup = m_aPopupButtons[BUTTON_CONFIRM].m_NextPopup;
				(this->*m_aPopupButtons[BUTTON_CONFIRM].m_pfnCallback)();
			}
		}
	}
	else if(m_Popup == POPUP_QUIT || m_Popup == POPUP_RESTART)
	{
		CUIRect Yes, No;
		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);

		// additional info
		Box.VMargin(20.f, &Box);
		if(GameClient()->Editor()->HasUnsavedData())
		{
			str_format(aBuf, sizeof(aBuf), "%s\n\n%s", Localize("There's an unsaved map in the editor, you might want to save it."), Localize("Continue anyway?"));
			Ui()->DoLabel(&Box, aBuf, 20.0f, TEXTALIGN_ML, {.m_MaxWidth = Part.w - 20.0f});
		}
		else if(GameClient()->m_TouchControls.HasEditingChanges() || m_MenusIngameTouchControls.UnsavedChanges())
		{
			str_format(aBuf, sizeof(aBuf), "%s\n\n%s", Localize("There's an unsaved change in the touch controls editor, you might want to save it."), Localize("Continue anyway?"));
			Ui()->DoLabel(&Box, aBuf, 20.0f, TEXTALIGN_ML, {.m_MaxWidth = Part.w - 20.0f});
		}

		// buttons
		Part.VMargin(80.0f, &Part);
		Part.VSplitMid(&No, &Yes);
		Yes.VMargin(20.0f, &Yes);
		No.VMargin(20.0f, &No);

		static CButtonContainer s_ButtonAbort;
		if(DoButton_Menu(&s_ButtonAbort, Localize("No"), 0, &No) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			if(m_Popup == POPUP_QUIT)
				m_QuitClosingAt = time_get();
			else
				m_Popup = POPUP_NONE;
		}

		static CButtonContainer s_ButtonTryAgain;
		if(DoButton_Menu(&s_ButtonTryAgain, Localize("Yes"), 0, &Yes) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			if(m_Popup == POPUP_RESTART)
			{
				m_Popup = POPUP_NONE;
				Client()->Restart();
			}
			else
			{
				m_Popup = POPUP_NONE;
				Client()->Quit();
			}
		}
	}
	else if(m_Popup == POPUP_PASSWORD)
	{
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Part);
		Part.VMargin(100.0f, &Part);

		CUIRect TryAgain, Abort;
		Part.VSplitMid(&Abort, &TryAgain, 40.0f);

		static CButtonContainer s_ButtonAbort;
		if(DoButton_Menu(&s_ButtonAbort, Localize("Abort"), 0, &Abort) ||
			Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			m_Popup = POPUP_NONE;
		}

		char aAddr[NETADDR_MAXSTRSIZE];
		net_addr_str(&Client()->ServerAddress(), aAddr, sizeof(aAddr), true);

		static CButtonContainer s_ButtonTryAgain;
		if(DoButton_Menu(&s_ButtonTryAgain, Localize("Try again"), 0, &TryAgain) ||
			Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			Client()->Connect(aAddr, g_Config.m_Password);
		}

		Box.VMargin(60.0f, &Box);
		Box.HSplitBottom(32.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Part);

		CUIRect Label, TextBox;
		Part.VSplitLeft(100.0f, &Label, &TextBox);
		TextBox.VSplitLeft(20.0f, nullptr, &TextBox);
		Ui()->DoLabel(&Label, Localize("Password"), 18.0f, TEXTALIGN_ML);
		Ui()->DoClearableEditBox(&m_PasswordInput, &TextBox, 12.0f);

		Box.HSplitBottom(32.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Part);

		CUIRect Address;
		Part.VSplitLeft(100.0f, &Label, &Address);
		Address.VSplitLeft(20.0f, nullptr, &Address);
		Ui()->DoLabel(&Label, Localize("Address"), 18.0f, TEXTALIGN_ML);
		Ui()->DoLabel(&Address, aAddr, 18.0f, TEXTALIGN_ML);

		const CServerBrowser::CServerEntry *pEntry = ServerBrowser()->Find(Client()->ServerAddress());
		if(pEntry != nullptr && pEntry->m_GotInfo)
		{
			const CCommunity *pCommunity = ServerBrowser()->Community(pEntry->m_Info.m_aCommunityId);
			const CCommunityIcon *pIcon = pCommunity == nullptr ? nullptr : m_CommunityIcons.Find(pCommunity->Id());

			Box.HSplitBottom(32.0f, &Box, nullptr);
			Box.HSplitBottom(24.0f, &Box, &Part);

			CUIRect Name;
			Part.VSplitLeft(100.0f, &Label, &Name);
			Name.VSplitLeft(20.0f, nullptr, &Name);
			if(pIcon != nullptr)
			{
				CUIRect Icon;
				static char s_CommunityTooltipButtonId;
				Name.VSplitLeft(2.5f * Name.h, &Icon, &Name);
				m_CommunityIcons.Render(pIcon, Icon, true);
				Ui()->DoButtonLogic(&s_CommunityTooltipButtonId, 0, &Icon, BUTTONFLAG_NONE);
				Ui()->DoToolTip(&s_CommunityTooltipButtonId, &Icon, pCommunity->Name());
			}

			Ui()->DoLabel(&Label, Localize("Name"), 18.0f, TEXTALIGN_ML);
			Ui()->DoLabel(&Name, pEntry->m_Info.m_aName, 18.0f, TEXTALIGN_ML);
		}
	}
	else if(m_Popup == POPUP_LANGUAGE)
	{
		CUIRect Button;
		Screen.Margin(150.0f, &Box);
		Box.HSplitTop(20.0f, nullptr, &Box);
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Button);
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.VMargin(20.0f, &Box);
		const bool Activated = RenderLanguageSelection(Box);
		Button.VMargin(120.0f, &Button);

		static CButtonContainer s_Button;
		if(DoButton_Menu(&s_Button, Localize("Ok"), 0, &Button) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || Activated)
			m_Popup = POPUP_FIRST_LAUNCH;
	}
	else if(m_Popup == POPUP_RENAME_DEMO)
	{
		CUIRect Label, TextBox, Ok, Abort;

		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);
		Part.VMargin(80.0f, &Part);

		Part.VSplitMid(&Abort, &Ok);

		Ok.VMargin(20.0f, &Ok);
		Abort.VMargin(20.0f, &Abort);

		static CButtonContainer s_ButtonAbort;
		if(DoButton_Menu(&s_ButtonAbort, Localize("Abort"), 0, &Abort) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_NONE;

		static CButtonContainer s_ButtonOk;
		if(DoButton_Menu(&s_ButtonOk, Localize("Ok"), 0, &Ok) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			m_Popup = POPUP_NONE;
			// rename demo
			char aBufOld[IO_MAX_PATH_LENGTH];
			str_format(aBufOld, sizeof(aBufOld), "%s/%s", m_aCurrentDemoFolder, m_vpFilteredDemos[m_DemolistSelectedIndex]->m_aFilename);
			char aBufNew[IO_MAX_PATH_LENGTH];
			const size_t ParentLength = fs_filename(aBufOld) - aBufOld;
			str_format(aBufNew, sizeof(aBufNew), "%.*s%s", static_cast<int>(ParentLength), aBufOld, m_DemoRenameInput.GetString());
			if(!m_vpFilteredDemos[m_DemolistSelectedIndex]->m_IsDir && !str_endswith(aBufNew, ".demo"))
				str_append(aBufNew, ".demo");

			if(str_comp(aBufOld, aBufNew) == 0)
			{
				// Nothing to rename, also same capitalization
			}
			else if(!str_valid_filename(m_DemoRenameInput.GetString()))
			{
				PopupMessage(Localize("Error"), Localize("This name cannot be used for files and folders"), Localize("Ok"), POPUP_RENAME_DEMO);
			}
			else if(str_utf8_comp_nocase(aBufOld, aBufNew) != 0 && // Allow renaming if it only changes capitalization to support case-insensitive filesystems
				Storage()->FileExists(aBufNew, m_vpFilteredDemos[m_DemolistSelectedIndex]->m_StorageType))
			{
				PopupMessage(Localize("Error"), Localize("A demo with this name already exists"), Localize("Ok"), POPUP_RENAME_DEMO);
			}
			else if(Storage()->FolderExists(aBufNew, m_vpFilteredDemos[m_DemolistSelectedIndex]->m_StorageType))
			{
				PopupMessage(Localize("Error"), Localize("A folder with this name already exists"), Localize("Ok"), POPUP_RENAME_DEMO);
			}
			else if(Storage()->RenameFile(aBufOld, aBufNew, m_vpFilteredDemos[m_DemolistSelectedIndex]->m_StorageType))
			{
				str_copy(m_aCurrentDemoSelectionName, m_DemoRenameInput.GetString());
				if(!m_vpFilteredDemos[m_DemolistSelectedIndex]->m_IsDir)
					fs_split_file_extension(m_DemoRenameInput.GetString(), m_aCurrentDemoSelectionName, sizeof(m_aCurrentDemoSelectionName));
				DemolistPopulate();
				DemolistOnUpdate(false);
			}
			else
			{
				PopupMessage(Localize("Error"), m_vpFilteredDemos[m_DemolistSelectedIndex]->m_IsDir ? Localize("Unable to rename the folder") : Localize("Unable to rename the demo"), Localize("Ok"), POPUP_RENAME_DEMO);
			}
		}

		Box.HSplitBottom(60.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);

		Part.VSplitLeft(60.0f, nullptr, &Label);
		Label.VSplitLeft(120.0f, nullptr, &TextBox);
		TextBox.VSplitLeft(20.0f, nullptr, &TextBox);
		TextBox.VSplitRight(60.0f, &TextBox, nullptr);
		Ui()->DoLabel(&Label, Localize("New name:"), 18.0f, TEXTALIGN_ML);
		Ui()->DoEditBox(&m_DemoRenameInput, &TextBox, 12.0f);
	}
#if defined(CONF_VIDEORECORDER)
	else if(m_Popup == POPUP_RENDER_DEMO)
	{
		CUIRect Row, Ok, Abort;
		Box.VMargin(60.0f, &Box);
		Box.HMargin(20.0f, &Box);
		Box.HSplitBottom(24.0f, &Box, &Row);
		Box.HSplitBottom(40.0f, &Box, nullptr);
		Row.VMargin(40.0f, &Row);
		Row.VSplitMid(&Abort, &Ok, 40.0f);

		static CButtonContainer s_ButtonAbort;
		if(DoButton_Menu(&s_ButtonAbort, Localize("Abort"), 0, &Abort) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			m_DemoRenderInput.Clear();
			m_Popup = POPUP_NONE;
		}

		static CButtonContainer s_ButtonOk;
		if(DoButton_Menu(&s_ButtonOk, Localize("Ok"), 0, &Ok) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			m_Popup = POPUP_NONE;
			// render video
			char aVideoPath[IO_MAX_PATH_LENGTH];
			str_format(aVideoPath, sizeof(aVideoPath), "videos/%s", m_DemoRenderInput.GetString());
			if(!str_endswith(aVideoPath, ".mp4"))
				str_append(aVideoPath, ".mp4");

			if(!str_valid_filename(m_DemoRenderInput.GetString()))
			{
				PopupMessage(Localize("Error"), Localize("This name cannot be used for files and folders"), Localize("Ok"), POPUP_RENDER_DEMO);
			}
			else if(Storage()->FolderExists(aVideoPath, IStorage::TYPE_SAVE))
			{
				PopupMessage(Localize("Error"), Localize("A folder with this name already exists"), Localize("Ok"), POPUP_RENDER_DEMO);
			}
			else if(Storage()->FileExists(aVideoPath, IStorage::TYPE_SAVE))
			{
				char aMessage[128 + IO_MAX_PATH_LENGTH];
				str_format(aMessage, sizeof(aMessage), Localize("File '%s' already exists, do you want to overwrite it?"), m_DemoRenderInput.GetString());
				PopupConfirm(Localize("Replace video"), aMessage, Localize("Yes"), Localize("No"), &CMenus::PopupConfirmDemoReplaceVideo, POPUP_NONE, &CMenus::DefaultButtonCallback, POPUP_RENDER_DEMO);
			}
			else
			{
				PopupConfirmDemoReplaceVideo();
			}
		}

		CUIRect ShowChatCheckbox, UseSoundsCheckbox;
		Box.HSplitBottom(20.0f, &Box, &Row);
		Box.HSplitBottom(10.0f, &Box, nullptr);
		Row.VSplitMid(&ShowChatCheckbox, &UseSoundsCheckbox, 20.0f);

		if(DoButton_CheckBox(&g_Config.m_ClVideoShowChat, Localize("Show chat"), g_Config.m_ClVideoShowChat, &ShowChatCheckbox))
			g_Config.m_ClVideoShowChat ^= 1;

		if(DoButton_CheckBox(&g_Config.m_ClVideoSndEnable, Localize("Use sounds"), g_Config.m_ClVideoSndEnable, &UseSoundsCheckbox))
			g_Config.m_ClVideoSndEnable ^= 1;

		CUIRect ShowHudButton;
		Box.HSplitBottom(20.0f, &Box, &Row);
		Row.VSplitMid(&Row, &ShowHudButton, 20.0f);

		if(DoButton_CheckBox(&g_Config.m_ClVideoShowhud, Localize("Show ingame HUD"), g_Config.m_ClVideoShowhud, &ShowHudButton))
			g_Config.m_ClVideoShowhud ^= 1;

		// slowdown
		CUIRect SlowDownButton;
		Row.VSplitLeft(20.0f, &SlowDownButton, &Row);
		Row.VSplitLeft(5.0f, nullptr, &Row);
		static CButtonContainer s_SlowDownButton;
		if(Ui()->DoButton_FontIcon(&s_SlowDownButton, FontIcon::BACKWARD, 0, &SlowDownButton, BUTTONFLAG_LEFT))
			m_Speed = std::clamp(m_Speed - 1, 0, (int)(std::size(DEMO_SPEEDS) - 1));

		// paused
		CUIRect PausedButton;
		Row.VSplitLeft(20.0f, &PausedButton, &Row);
		Row.VSplitLeft(5.0f, nullptr, &Row);
		static CButtonContainer s_PausedButton;
		if(Ui()->DoButton_FontIcon(&s_PausedButton, FontIcon::PAUSE, 0, &PausedButton, BUTTONFLAG_LEFT))
			m_StartPaused ^= 1;

		// fastforward
		CUIRect FastForwardButton;
		Row.VSplitLeft(20.0f, &FastForwardButton, &Row);
		Row.VSplitLeft(8.0f, nullptr, &Row);
		static CButtonContainer s_FastForwardButton;
		if(Ui()->DoButton_FontIcon(&s_FastForwardButton, FontIcon::FORWARD, 0, &FastForwardButton, BUTTONFLAG_LEFT))
			m_Speed = std::clamp(m_Speed + 1, 0, (int)(std::size(DEMO_SPEEDS) - 1));

		// speed meter
		char aBuffer[128];
		const char *pPaused = m_StartPaused ? Localize("(paused)") : "";
		str_format(aBuffer, sizeof(aBuffer), "%s: Г—%g %s", Localize("Speed"), DEMO_SPEEDS[m_Speed], pPaused);
		Ui()->DoLabel(&Row, aBuffer, 12.8f, TEXTALIGN_ML);
		Box.HSplitBottom(16.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Row);

		CUIRect Label, TextBox;
		Row.VSplitLeft(110.0f, &Label, &TextBox);
		TextBox.VSplitLeft(10.0f, nullptr, &TextBox);
		Ui()->DoLabel(&Label, Localize("Video name:"), 12.8f, TEXTALIGN_ML);
		Ui()->DoEditBox(&m_DemoRenderInput, &TextBox, 12.8f);

		// Warn about disconnect if online
		if(Client()->State() == IClient::STATE_ONLINE)
		{
			Box.HSplitBottom(10.0f, &Box, nullptr);
			Box.HSplitBottom(20.0f, &Box, &Row);
			SLabelProperties LabelProperties;
			LabelProperties.SetColor(ColorRGBA(1.0f, 0.0f, 0.0f));
			Ui()->DoLabel(&Row, Localize("You will be disconnected from the server."), 12.8f, TEXTALIGN_MC, LabelProperties);
		}
	}
	else if(m_Popup == POPUP_RENDER_DONE)
	{
		CUIRect Ok, OpenFolder;

		char aFilePath[IO_MAX_PATH_LENGTH];
		char aSaveFolder[IO_MAX_PATH_LENGTH];
		Storage()->GetCompletePath(IStorage::TYPE_SAVE, "videos", aSaveFolder, sizeof(aSaveFolder));
		str_format(aFilePath, sizeof(aFilePath), "%s/%s.mp4", aSaveFolder, m_DemoRenderInput.GetString());

		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);
		Part.VMargin(80.0f, &Part);

		Part.VSplitMid(&OpenFolder, &Ok);

		Ok.VMargin(20.0f, &Ok);
		OpenFolder.VMargin(20.0f, &OpenFolder);

		static CButtonContainer s_ButtonOpenFolder;
		if(DoButton_Menu(&s_ButtonOpenFolder, Localize("Videos directory"), 0, &OpenFolder))
		{
			Client()->ViewFile(aSaveFolder);
		}

		static CButtonContainer s_ButtonOk;
		if(DoButton_Menu(&s_ButtonOk, Localize("Ok"), 0, &Ok) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			m_Popup = POPUP_NONE;
			m_DemoRenderInput.Clear();
		}

		Box.HSplitBottom(160.f, &Box, &Part);
		Part.VMargin(20.0f, &Part);

		str_format(aBuf, sizeof(aBuf), Localize("Video was saved to '%s'"), aFilePath);

		SLabelProperties MessageProps;
		MessageProps.m_MaxWidth = (int)Part.w;
		Ui()->DoLabel(&Part, aBuf, 18.0f, TEXTALIGN_TL, MessageProps);
	}
#endif
	else if(m_Popup == POPUP_FIRST_LAUNCH)
	{
		CUIRect Label, TextBox, Continue;
		Box.HSplitBottom(20.0f, &Box, &Part);
		Box.HSplitBottom(24.0f, &Box, &Continue);
		Continue.VMargin(100.0f, &Continue);
		static CLineInput s_PlayerNameInput(g_Config.m_PlayerName, sizeof(g_Config.m_PlayerName));
		static CButtonContainer s_Continue;
		if(DoButton_Menu(&s_Continue, Localize("Continue"), 0, &Continue) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			if(!g_Config.m_PlayerName[0])
				s_PlayerNameInput.Set(DEFAULT_ONBOARDING_NICKNAME);
			Client()->RequestDDNetInfo();
			m_Popup = g_Config.m_BrIndicateFinished ? POPUP_POINTS : POPUP_NONE;
		}

		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);

		Part.VSplitLeft(30.0f, nullptr, &Part);
		str_format(aBuf, sizeof(aBuf), "%s\n(%s)",
			Localize("Show DDNet map finishes in server browser"),
			Localize("transmits your player name to info.ddnet.org"));

		if(DoButton_CheckBox(&g_Config.m_BrIndicateFinished, aBuf, g_Config.m_BrIndicateFinished, &Part))
			g_Config.m_BrIndicateFinished ^= 1;

		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);

		Part.VSplitLeft(60.0f, nullptr, &Label);
		Label.VSplitLeft(100.0f, nullptr, &TextBox);
		TextBox.VSplitLeft(20.0f, nullptr, &TextBox);
		TextBox.VSplitRight(60.0f, &TextBox, nullptr);
		Ui()->DoLabel(&Label, Localize("Nickname"), 16.0f, TEXTALIGN_ML);
		s_PlayerNameInput.SetEmptyText(DEFAULT_ONBOARDING_NICKNAME);
		Ui()->DoEditBox(&s_PlayerNameInput, &TextBox, 12.0f);
	}
	else if(m_Popup == POPUP_JOIN_TUTORIAL)
	{
		CUIRect ButtonBar, StatusLabel, ProgressLabel, ProgressIndicator;
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &ButtonBar);
		ButtonBar.VMargin(120.0f, &ButtonBar);
		Box.HSplitBottom(20.0f, &StatusLabel, nullptr);
		StatusLabel.VMargin(20.0f, &StatusLabel);
		StatusLabel.HSplitMid(&StatusLabel, &ProgressLabel);
		ProgressLabel.VSplitLeft(50.0f, &ProgressIndicator, &ProgressLabel);

		if(m_JoinTutorial.m_Status == CJoinTutorial::EStatus::REFRESHING)
		{
			if(ServerBrowser()->IsGettingServerlist() ||
				Client()->InfoState() == IClient::EInfoState::LOADING)
			{
				// Still refreshing
			}
			else if(ServerBrowser()->IsServerlistError() ||
				Client()->InfoState() == IClient::EInfoState::ERROR)
			{
				m_JoinTutorial.m_Status = CJoinTutorial::EStatus::SERVER_LIST_ERROR;
			}
			else
			{
				const char *pAddr = ServerBrowser()->GetTutorialServer();
				if(pAddr)
				{
					Client()->Connect(pAddr);
				}
				else
				{
					m_JoinTutorial.m_Status = CJoinTutorial::EStatus::NO_TUTORIAL_AVAILABLE;
				}
			}
		}

		const char *pStatusLabel = nullptr;
		switch(m_JoinTutorial.m_Status)
		{
		case CJoinTutorial::EStatus::REFRESHING:
			pStatusLabel = Localize("Getting server list from master server");
			break;
		case CJoinTutorial::EStatus::SERVER_LIST_ERROR:
			pStatusLabel = Localize("Could not get server list from master server");
			break;
		case CJoinTutorial::EStatus::NO_TUTORIAL_AVAILABLE:
			pStatusLabel = Localize("There are no Tutorial servers available");
			break;
		}
		if(pStatusLabel != nullptr)
		{
			Ui()->DoLabel(&StatusLabel, pStatusLabel, 20.0f, TEXTALIGN_ML);
		}

		const char *pProgressLabel = nullptr;
		bool ProgressDeterminate = true;
		const float LastStateChangeSeconds = std::chrono::duration_cast<std::chrono::duration<float>>(time_get_nanoseconds() - m_JoinTutorial.m_StateChange).count();
		constexpr float RefreshDelay = 5.0f;

		if(m_JoinTutorial.m_Status == CJoinTutorial::EStatus::REFRESHING)
		{
			pProgressLabel = Localize("Please wait…");
			ProgressDeterminate = false;
		}
		else if(!m_JoinTutorial.m_TryRefresh)
		{
			if(!m_JoinTutorial.m_TriedRefresh)
			{
				m_JoinTutorial.m_TryRefresh = true;
				m_JoinTutorial.m_StateChange = time_get_nanoseconds();
			}
			else if(m_JoinTutorial.m_LocalServerState == CJoinTutorial::ELocalServerState::NOT_TRIED)
			{
				m_JoinTutorial.m_LocalServerState = CJoinTutorial::ELocalServerState::TRY;
				m_JoinTutorial.m_StateChange = time_get_nanoseconds();
			}
		}

		if(m_JoinTutorial.m_TryRefresh)
		{
			if(LastStateChangeSeconds >= RefreshDelay)
			{
				// Activate internet tab before joining tutorial to make sure the server info
				// for the tutorial servers is available.
				GameClient()->m_Menus.SetMenuPage(CMenus::PAGE_INTERNET);
				GameClient()->m_Menus.RefreshBrowserTab(true);
				m_JoinTutorial.m_Status = CJoinTutorial::EStatus::REFRESHING;
				m_JoinTutorial.m_TryRefresh = false;
				m_JoinTutorial.m_TriedRefresh = true;
				m_JoinTutorial.m_StateChange = time_get_nanoseconds();
			}
			else
			{
				pProgressLabel = Localize("Retrying…");
			}
		}

		const auto &&ShowFinalErrorMessage = [&]() {
			PopupMessage(Localize("Error joining Tutorial server"), Localize("Could not find a Tutorial server. Check your internet connection."), Localize("Ok"));
		};
		const auto &&RunServer = [&]() {
			char aMotd[256];
			str_copy(aMotd, "sv_motd \"");
			char *pDst = aMotd + str_length(aMotd);
			str_escape(&pDst, Localize("You're playing on a local server because no online Tutorial server could be found.\n\nYour record will only be saved locally."), aMotd + sizeof(aMotd) - 1);
			str_append(aMotd, "\"");
			if(GameClient()->m_LocalServer.RunServer({"sv_register 0", "sv_map Tutorial", aMotd}))
			{
				m_JoinTutorial.m_LocalServerState = CJoinTutorial::ELocalServerState::WAITING_START;
				m_JoinTutorial.m_StateChange = time_get_nanoseconds();
			}
			else
			{
				ShowFinalErrorMessage();
			}
		};
		if(m_JoinTutorial.m_LocalServerState == CJoinTutorial::ELocalServerState::TRY)
		{
			if(LastStateChangeSeconds >= RefreshDelay)
			{
				if(GameClient()->m_LocalServer.IsServerRunning())
				{
					GameClient()->m_LocalServer.KillServer();
					m_JoinTutorial.m_LocalServerState = CJoinTutorial::ELocalServerState::WAITING_STOP;
					m_JoinTutorial.m_StateChange = time_get_nanoseconds();
				}
				else
				{
					RunServer();
				}
			}
			else
			{
				pProgressLabel = Localize("Could not find online Tutorial server.\nStarting and connecting to local server…");
			}
		}
		else if(m_JoinTutorial.m_LocalServerState == CJoinTutorial::ELocalServerState::WAITING_STOP)
		{
			if(LastStateChangeSeconds >= 5.0f)
			{
				ShowFinalErrorMessage();
			}
			else
			{
				if(!GameClient()->m_LocalServer.IsServerRunning())
				{
					RunServer();
				}

				pProgressLabel = Localize("Waiting for local server to stop…");
				ProgressDeterminate = false;
			}
		}
		else if(m_JoinTutorial.m_LocalServerState == CJoinTutorial::ELocalServerState::WAITING_START)
		{
			if(LastStateChangeSeconds >= 5.0f && !GameClient()->m_LocalServer.IsStarting())
			{
				ShowFinalErrorMessage();
			}
			else
			{
				if(LastStateChangeSeconds >= 2.0f &&
					GameClient()->m_LocalServer.IsServerRunning())
				{
					GameClient()->m_LocalServer.Connect();
				}

				pProgressLabel = Localize("Waiting for local server to start…");
				ProgressDeterminate = false;
			}
		}

		if(pProgressLabel != nullptr)
		{
			Ui()->RenderProgressSpinner(ProgressIndicator.Center(), 12.0f, {.m_Progress = ProgressDeterminate ? (LastStateChangeSeconds / RefreshDelay) : -1.0f});
			Ui()->DoLabel(&ProgressLabel, pProgressLabel, 20.0f, TEXTALIGN_ML);
		}

		static CButtonContainer s_Button;
		if(DoButton_Menu(&s_Button, Localize("Cancel"), 0, &ButtonBar) ||
			Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) ||
			Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			GameClient()->m_LocalServer.CancelConnect();
			m_Popup = POPUP_NONE;
		}
	}
	else if(m_Popup == POPUP_POINTS)
	{
		Box.HSplitBottom(20.0f, &Box, nullptr);
		Box.HSplitBottom(24.0f, &Box, &Part);
		Part.VMargin(120.0f, &Part);

		if(Client()->InfoState() == IClient::EInfoState::SUCCESS && Client()->Points() > 50)
		{
			CUIRect Yes, No;
			Part.VSplitMid(&No, &Yes, 40.0f);
			static CButtonContainer s_ButtonNo;
			if(DoButton_Menu(&s_ButtonNo, Localize("No"), 0, &No) ||
				Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			{
				m_Popup = POPUP_FIRST_LAUNCH;
			}

			static CButtonContainer s_ButtonYes;
			if(DoButton_Menu(&s_ButtonYes, Localize("Yes"), 0, &Yes) ||
				Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
			{
				m_Popup = POPUP_NONE;
			}
		}
		else
		{
			static CButtonContainer s_Button;
			if(DoButton_Menu(&s_Button, Localize("Cancel"), 0, &Part) ||
				Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) ||
				Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) ||
				Client()->InfoState() == IClient::EInfoState::SUCCESS)
			{
				m_Popup = POPUP_NONE;
			}
			if(Client()->InfoState() == IClient::EInfoState::ERROR)
			{
				PopupMessage(Localize("Error checking player name"), Localize("Could not check for existing player with your name. Check your internet connection."), Localize("Ok"));
			}
		}
	}
	else if(m_Popup == POPUP_WARNING)
	{
		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);
		Part.VMargin(120.0f, &Part);

		static CButtonContainer s_Button;
		if(DoButton_Menu(&s_Button, pButtonText, 0, &Part) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || (m_PopupWarningDuration > 0s && time_get_nanoseconds() - m_PopupWarningLastTime >= m_PopupWarningDuration))
		{
			m_Popup = POPUP_NONE;
			SetActive(false);
		}
	}
	else if(m_Popup == POPUP_SAVE_SKIN)
	{
		CUIRect Label, TextBox, Yes, No;

		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);
		Part.VMargin(80.0f, &Part);

		Part.VSplitMid(&No, &Yes);

		Yes.VMargin(20.0f, &Yes);
		No.VMargin(20.0f, &No);

		static CButtonContainer s_ButtonNo;
		if(DoButton_Menu(&s_ButtonNo, Localize("No"), 0, &No) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
			m_Popup = POPUP_NONE;

		static CButtonContainer s_ButtonYes;
		if(DoButton_Menu(&s_ButtonYes, Localize("Yes"), m_SkinNameInput.IsEmpty() ? 1 : 0, &Yes) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			if(!str_valid_filename(m_SkinNameInput.GetString()))
			{
				PopupMessage(Localize("Error"), Localize("This name cannot be used for files and folders"), Localize("Ok"), POPUP_SAVE_SKIN);
			}
			else if(CSkins7::IsSpecialSkin(m_SkinNameInput.GetString()))
			{
				PopupMessage(Localize("Error"), Localize("Unable to save the skin with a reserved name"), Localize("Ok"), POPUP_SAVE_SKIN);
			}
			else if(!GameClient()->m_Skins7.SaveSkinfile(m_SkinNameInput.GetString(), m_Dummy))
			{
				PopupMessage(Localize("Error"), Localize("Unable to save the skin"), Localize("Ok"), POPUP_SAVE_SKIN);
			}
			else
			{
				m_Popup = POPUP_NONE;
				m_SkinList7LastRefreshTime = std::nullopt;
			}
		}

		Box.HSplitBottom(60.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);

		Part.VMargin(60.0f, &Label);
		Label.VSplitLeft(100.0f, &Label, &TextBox);
		TextBox.VSplitLeft(20.0f, nullptr, &TextBox);
		Ui()->DoLabel(&Label, Localize("Name"), 18.0f, TEXTALIGN_ML);
		Ui()->DoClearableEditBox(&m_SkinNameInput, &TextBox, 12.0f);
	}
	else
	{
		Box.HSplitBottom(20.f, &Box, &Part);
		Box.HSplitBottom(24.f, &Box, &Part);
		Part.VMargin(120.0f, &Part);

		static CButtonContainer s_Button;
		if(DoButton_Menu(&s_Button, pButtonText, 0, &Part) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER))
		{
			if(m_Popup == POPUP_DISCONNECTED && Client()->ReconnectTime() > 0)
				Client()->SetReconnectTime(0);
			m_Popup = POPUP_NONE;
		}
	}

	if(m_Popup == POPUP_NONE)
		Ui()->SetActiveItem(nullptr);
	Ui()->m_DrawOpacity = 1.0f;
}

// Экран подключения, текущий этап и состояние загрузки.
void CMenus::RenderReivConnection(const char *pDirectStage)
{
	const CUIRect Screen = *Ui()->Screen();
	const auto Now = time_get_nanoseconds();
	const bool Direct = pDirectStage != nullptr;
	const bool Connecting = Client()->State() == IClient::STATE_CONNECTING;
	const int Total = Direct ? 0 : Client()->MapDownloadTotalsize();
	const int Received = Total > 0 ? std::clamp(Client()->MapDownloadAmount(), 0, Total) : 0;
	const bool HasProgress = Total > 0;

	const char *pStage = pDirectStage;
	if(!Direct)
	{
		if(Connecting)
			pStage = Localize("Connecting…");
		else if(HasProgress)
			pStage = Localize("Downloading map");
		else
		{
			switch(Client()->LoadingStateDetail())
			{
			case IClient::ELoadingStateDetail::LOADING_MAP: pStage = Localize("Loading map file from storage"); break;
			case IClient::ELoadingStateDetail::SENDING_READY: pStage = Localize("Requesting to join the game"); break;
			case IClient::ELoadingStateDetail::GETTING_READY: pStage = Localize("Sending initial client info"); break;
			default: pStage = Localize("Getting game info"); break;
			}
		}
	}

	auto &Visual = m_ConnectionVisual;
	// A synchronous callback may present only one frame for its actual stage.
	if(Direct && str_comp(Visual.m_aStage, pStage) != 0)
		Visual.m_StageOpacity = {};
	if(Direct || !Visual.m_aStage[0])
		str_copy(Visual.m_aStage, pStage);
	const bool StageChanged = str_comp(Visual.m_aStage, pStage) != 0;
	float StageOpacity = Visual.m_StageOpacity.Update(Now, StageChanged ? 0.0f : 1.0f, UiAnimation::TAB);
	if(StageChanged && StageOpacity <= 0.01f)
	{
		str_copy(Visual.m_aStage, pStage);
		StageOpacity = Visual.m_StageOpacity.Update(Now, 1.0f, UiAnimation::TAB);
	}

	if(HasProgress)
	{
		if(Total != Visual.m_Total || Received < Visual.m_SampleBytes)
		{
			Visual.m_Total = Total;
			Visual.m_SampleBytes = Received;
			Visual.m_SampleAt = Now;
			Visual.m_BytesPerSecond = -1.0f;
			Visual.m_Fill = {};
			Visual.m_Fill.Update(Now, 0.0f, UiAnimation::PROGRESS);
		}
		const auto Elapsed = Now - Visual.m_SampleAt;
		if(Elapsed >= std::chrono::seconds(1))
		{
			Visual.m_BytesPerSecond = (Received - Visual.m_SampleBytes) / std::chrono::duration<float>(Elapsed).count();
			Visual.m_SampleAt = Now;
			Visual.m_SampleBytes = Received;
		}
	}
	// Direct draws do not dispatch input. The regular connection and loading
	// screens both support abort, including while waiting for the first snapshot.
	const float CancelSpace = Visual.m_CancelSpace.Update(Now, Direct ? 0.0f : 1.0f, UiAnimation::WINDOW_CLOSE);
	const float Known = Visual.m_Known.Update(Now, HasProgress ? 1.0f : 0.0f, UiAnimation::TAB);
	const float Fill = Visual.m_Fill.Update(Now, HasProgress ? Received / static_cast<float>(Total) : 0.0f, UiAnimation::PROGRESS);
	const float Width = std::min(Screen.w - 24.0f, std::max(Screen.w * 0.60f, 300.0f));
	const float Height = 224.0f + 70.0f * CancelSpace;
	const float Top = Screen.y + (Screen.h - 294.0f) * 0.5f + 19.0f;

	Ui()->MapScreen();
	DrawReivMenuBackground(Graphics(), Screen, true);
	CUIRect Card{Screen.Center().x - Width * 0.5f, Top, Width, Height};
	ReivStyle::DrawPanel(Card, 0.94f, ReivStyle::PANEL_RADIUS);

	const auto Label = [&](const CUIRect &Rect, const char *pText, float Size, const ColorRGBA &Color, int Align = TEXTALIGN_ML) {
		SLabelProperties Props;
		Props.SetColor(Color);
		Props.m_MaxWidth = Rect.w;
		Props.m_EllipsisAtEnd = true;
		Ui()->DoLabel(&Rect, pText, Size, Align, Props);
	};
	const CUIRect Wordmark{Screen.Center().x - 63.0f, Top - 65.0f, 126.0f, 126.0f / 3.7f};
	static IGraphics::CTextureHandle s_Logo = Graphics()->LoadTexture("menuimages/reiv-wordmark.png", IStorage::TYPE_ALL);
	if(s_Logo.IsValid())
	{
		Graphics()->TextureSet(s_Logo);
		Graphics()->QuadsBegin();
		Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		const IGraphics::CQuadItem Quad(Wordmark.x, Wordmark.y, Wordmark.w, Wordmark.h);
		Graphics()->QuadsDrawTL(&Quad, 1);
		Graphics()->QuadsEnd();
	}
	else
		Label(Wordmark, "REIV", 28.0f, ReivStyle::MINT, TEXTALIGN_MC);
	ReivStyle::DrawGradient(Graphics(), {Screen.Center().x - 28.0f, Top - 19.0f, 56.0f, 2.5f}, 0.93f, 1.2f);

	Card.Margin(22.0f, &Card);
	CUIRect Row, Heading, Stripe;
	Card.HSplitTop(34.0f, &Row, &Card);
	Row.VSplitLeft(4.0f, &Stripe, &Heading);
	Heading.VSplitLeft(9.0f, nullptr, &Heading);
	const char *pTitle = Localize("Connecting to server");
	constexpr float TITLE_SIZE = 23.0f;
	float GlyphHeight = TITLE_SIZE;
	STextSizeProperties TextMetrics;
	TextMetrics.m_pMaxCharacterHeightInLine = &GlyphHeight;
	TextRender()->TextWidth(TITLE_SIZE, pTitle, -1, -1.0f, 0, TextMetrics);
	GlyphHeight = std::clamp(GlyphHeight, 4.0f, Heading.h);
	Stripe.HMargin((Stripe.h - GlyphHeight) * 0.5f, &Stripe);
	CUIRect Upper, Lower;
	Stripe.HSplitMid(&Upper, &Lower);
	Graphics()->DrawRect4(Upper.x, Upper.y, Upper.w, Upper.h, ReivStyle::MINT, ReivStyle::MINT, ReivStyle::BLUE, ReivStyle::BLUE, IGraphics::CORNER_T, 2.0f);
	Graphics()->DrawRect4(Lower.x, Lower.y, Lower.w, Lower.h, ReivStyle::BLUE, ReivStyle::BLUE, ReivStyle::VIOLET, ReivStyle::VIOLET, IGraphics::CORNER_B, 2.0f);
	Label(Heading, pTitle, TITLE_SIZE, ReivStyle::TEXT);

	Card.HSplitTop(28.0f, &Row, &Card);
	const auto &Server = Client()->ServerInfo();
	const auto *pEntry = ServerBrowser()->Find(Client()->ServerAddress());
	const char *pServer = Server.m_aName[0]                                        ? Server.m_aName :
			      pEntry && pEntry->m_GotInfo && pEntry->m_Info.m_aName[0] ? pEntry->m_Info.m_aName :
											 Client()->ConnectAddressString();
	Label(Row, *pServer ? pServer : "—", 15.0f, ReivStyle::TEXT);

	Card.HSplitTop(16.0f, nullptr, &Card);
	Card.HSplitTop(22.0f, &Row, &Card);
	CUIRect Status, Percent;
	Row.VSplitRight(51.0f, &Status, &Percent);
	Label(Status, Visual.m_aStage, 12.0f, ReivStyle::TEXT.WithAlpha(StageOpacity));
	if(HasProgress)
	{
		char aPercent[16];
		str_format(aPercent, sizeof(aPercent), "%d%%", static_cast<int>(100LL * Received / Total));
		Label(Percent, aPercent, 12.0f, ReivStyle::MINT.WithAlpha(Known), TEXTALIGN_MR);
	}

	CUIRect Track;
	Card.HSplitTop(8.0f, &Track, &Card);
	Track.Draw(ColorRGBA(0.08f, 0.085f, 0.12f), IGraphics::CORNER_ALL, 4.0f);
	if(Fill > 0.0f && Known > 0.0f)
	{
		CUIRect Filled = Track;
		Filled.w *= Fill;
		ReivStyle::DrawGradient(Graphics(), Filled, Known, std::min(4.0f, Filled.w * 0.25f));
	}
	if(Known < 1.0f)
	{
		constexpr auto SWEEP = std::chrono::milliseconds(1600);
		const auto Period = std::chrono::duration_cast<std::chrono::nanoseconds>(SWEEP);
		const auto Position = Now % (Period * 2);
		const auto Half = Position < Period ? Position : Period * 2 - Position;
		const float Sweep = UiAnimation::Enabled() ? UiAnimation::EaseIn(UiAnimation::Progress(Half, SWEEP)) : 0.5f;
		CUIRect Segment = Track;
		Segment.w *= 0.24f;
		Segment.x += (Track.w - Segment.w) * Sweep;
		ReivStyle::DrawGradient(Graphics(), Segment, 1.0f - Known, 4.0f);
	}

	Card.HSplitTop(24.0f, &Row, &Card);
	if(HasProgress)
	{
		CUIRect Amount, Speed;
		Row.VSplitMid(&Amount, &Speed, 6.0f);
		char aAmount[96], aSpeed[64];
		const float Unit = Total >= 1024 * 1024 ? 1024.0f * 1024.0f : 1024.0f;
		str_format(aAmount, sizeof(aAmount), Unit > 1024.0f ? Localize("%.1f / %.1f MiB") : Localize("%.1f / %.1f KiB"), Received / Unit, Total / Unit);
		Label(Amount, aAmount, 10.0f, ReivStyle::MUTED.WithAlpha(Known));
		if(Visual.m_BytesPerSecond >= 0.0f)
		{
			const bool Large = Visual.m_BytesPerSecond >= 1024.0f * 1024.0f;
			str_format(aSpeed, sizeof(aSpeed), Large ? Localize("%.1f MiB/s") : Localize("%.1f KiB/s"),
				Visual.m_BytesPerSecond / (Large ? 1024.0f * 1024.0f : 1024.0f));
			Label(Speed, aSpeed, 10.0f, ReivStyle::MUTED.WithAlpha(Known), TEXTALIGN_MR);
		}
	}
	else if(Connecting && time_get() - Client()->StateStartTime() > time_freq())
	{
		const char *pHint = "";
		switch(Client()->UdpConnectivity(Client()->ConnectNetTypes()))
		{
		case IClient::EConnectivity::CHECKING: pHint = Localize("Trying to determine UDP connectivity…"); break;
		case IClient::EConnectivity::UNREACHABLE: pHint = Localize("UDP seems to be filtered."); break;
		case IClient::EConnectivity::DIFFERING_UDP_TCP_IP_ADDRESSES: pHint = Localize("UDP and TCP IP addresses seem to be different. Try disabling VPN, proxy or network accelerators."); break;
		case IClient::EConnectivity::REACHABLE: pHint = Localize("No answer from server yet."); break;
		default: break;
		}
		SLabelProperties Props;
		Props.m_MaxWidth = Row.w;
		Props.m_EllipsisAtEnd = true;
		static int s_Hint;
		if(!Direct)
			Props.m_pTooltipId = &s_Hint;
		Props.SetColor(ReivStyle::MUTED);
		Ui()->DoLabel(&Row, pHint, 9.0f, TEXTALIGN_ML, Props);
	}

	Card.HSplitTop(9.0f, nullptr, &Card);
	Card.HSplitTop(1.0f, &Row, &Card);
	Row.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.11f), IGraphics::CORNER_NONE, 0.0f);
	Card.HSplitTop(8.0f, nullptr, &Card);
	Card.HSplitTop(25.0f, &Row, &Card);
	CUIRect MapLabel, MapValue;
	Row.VSplitLeft(Row.w * 0.27f, &MapLabel, &MapValue);
	Label(MapLabel, Localize("Map"), 12.0f, ReivStyle::MUTED);
	const char *pMap = HasProgress && Client()->MapDownloadName()[0] ? Client()->MapDownloadName() : Client()->LoadingMapName();
	Label(MapValue, *pMap ? pMap : "—", 13.0f, ReivStyle::TEXT, TEXTALIGN_MR);

	if(!Direct)
	{
		const float ButtonWidth = std::min(155.0f, Card.w);
		const float ButtonHeight = 27.0f * CancelSpace;
		CUIRect Cancel{Card.Center().x - ButtonWidth * 0.5f, Card.y + Card.h - ButtonHeight, ButtonWidth, ButtonHeight};
		static CButtonContainer s_Cancel;
		if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE) ||
			(ButtonHeight >= 1.0f && DoButton_Menu(&s_Cancel, Localize("Cancel"), 0, &Cancel, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f,
							 0.16f, ReivStyle::VIOLET.WithAlpha(0.20f + 0.13f * Ui()->ButtonHover(&s_Cancel)))))
		{
			Client()->Disconnect();
			Ui()->SetActiveItem(nullptr);
			RefreshBrowserTab(true);
		}
	}
}

void CMenus::RenderDemoLoading(CUIRect Screen)
{
	CUIRect Box, Label, Button;
	Screen.Margin(150.0f, &Box);
	Box.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.5f), IGraphics::CORNER_ALL, 15.0f);
	Box.Margin(20.0f, &Box);
	Box.HSplitTop(24.0f, &Label, &Box);
	Ui()->DoLabel(&Label, Localize("Preparing demo playback"), 24.0f, TEXTALIGN_MC);
	Box.HSplitTop(20.0f, nullptr, &Box);
	Box.HSplitTop(24.0f, &Label, &Box);
	const char *pStage = Client()->LoadingStateDetail() == IClient::ELoadingStateDetail::LOADING_MAP ?
				     Localize("Loading map file from storage") :
				     Localize("Loading demo file from storage");
	Ui()->DoLabel(&Label, pStage, 20.0f, TEXTALIGN_MC);
	Box.HSplitBottom(24.0f, nullptr, &Button);
	Button.VMargin(100.0f, &Button);
	static CButtonContainer s_Button;
	if(DoButton_Menu(&s_Button, Localize("Abort"), 0, &Button) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
	{
		Client()->Disconnect();
		Ui()->SetActiveItem(nullptr);
		RefreshBrowserTab(true);
	}
}

#if defined(CONF_VIDEORECORDER)
void CMenus::PopupConfirmDemoReplaceVideo()
{
	char aBuf[IO_MAX_PATH_LENGTH];
	str_format(aBuf, sizeof(aBuf), "%s/%s.demo", m_aCurrentDemoFolder, m_aCurrentDemoSelectionName);
	char aVideoName[IO_MAX_PATH_LENGTH];
	str_copy(aVideoName, m_DemoRenderInput.GetString());
	const char *pError = Client()->DemoPlayer_Render(aBuf, m_DemolistStorageType, aVideoName, m_Speed, m_StartPaused);
	m_Speed = DEMO_SPEED_INDEX_DEFAULT;
	m_StartPaused = false;
	m_LastPauseChange = -1.0f;
	m_LastSpeedChange = -1.0f;
	if(pError)
	{
		m_DemoRenderInput.Clear();
		PopupMessage(Localize("Error loading demo"), pError, Localize("Ok"));
	}
}
#endif

void CMenus::OpenScoreboardProfile(const char *pId, const char *pName)
{
	if(!pId || !pId[0])
		return;
	m_ProfileReturnToMessenger = false;
	m_FriendProfileId = pId;
	m_FriendProfileFallbackName = pName ? pName : "";
	m_FriendProfileShowReiv = true;
	GameClient()->m_LocalProfile.Sync().ViewFriendProfile(m_FriendProfileId.c_str());
	if(Client()->State() == IClient::STATE_ONLINE)
		m_GamePage = PAGE_PROFILE;
	else
	{
		SetShowStart(false);
		SetMenuPage(PAGE_REIV_FRIENDS);
	}
	SetActive(true);
}

void CMenus::OpenMessengerProfile(const char *pId, const char *pName)
{
	if(!pId || !pId[0])
		return;
	auto &Sync = GameClient()->m_LocalProfile.Sync();
	m_FriendProfileId = str_comp(Sync.PublicId(), pId) == 0 ? "" : pId;
	m_FriendProfileFallbackName = pName ? pName : "";
	m_FriendProfileShowReiv = true;
	Sync.ViewFriendProfile(m_FriendProfileId.c_str());
	m_ProfileReturnToMessenger = true;
	if(Client()->State() == IClient::STATE_ONLINE)
		m_GamePage = PAGE_PROFILE;
	else
		SetMenuPage(PAGE_PROFILE);
}

bool CMenus::ReturnToMessengerFromProfile()
{
	const bool Online = Client()->State() == IClient::STATE_ONLINE;
	if(!m_ProfileReturnToMessenger || (Online ? m_GamePage : m_MenuPage) != PAGE_PROFILE)
		return false;
	m_ProfileReturnToMessenger = false;
	m_FriendProfileId.clear();
	m_FriendProfileFallbackName.clear();
	GameClient()->m_LocalProfile.Sync().ViewFriendProfile("");
	if(Online)
		m_GamePage = PAGE_REIV_MESSENGER;
	else
		SetMenuPage(PAGE_REIV_MESSENGER);
	return true;
}

void CMenus::SetActive(bool Active)
{
	if(!Active && IsActive() && !m_FriendProfileId.empty() && Client()->State() == IClient::STATE_ONLINE)
	{
		m_FriendProfileId.clear();
		GameClient()->m_LocalProfile.Sync().ViewFriendProfile("");
	}
	if(Active != IsActive() && Client()->State() == IClient::STATE_ONLINE)
	{
		ReivIsland::Begin();
		if(Active)
		{
			m_MenuOpenedFromIsland = g_Config.m_ClStatusIsland && GameClient()->m_Hud.IslandVisible();
			m_IslandMenuOpened = time_get();
		}
		else
			m_IslandMenuClosed = time_get();
	}
	if(Active != m_MenuActive)
	{
		m_TransitionWindow = -1;
		Ui()->SetHotItem(nullptr);
		Ui()->SetActiveItem(nullptr);
	}
	m_MenuActive = Active;
	if(!m_MenuActive)
	{
		if(m_NeedSendinfo)
		{
			GameClient()->SendInfo(false);
			m_NeedSendinfo = false;
		}

		if(m_NeedSendDummyinfo)
		{
			GameClient()->SendDummyInfo(false);
			m_NeedSendDummyinfo = false;
		}

		if(Client()->State() == IClient::STATE_ONLINE)
		{
			GameClient()->OnRelease();
		}
	}
	else if(Client()->State() == IClient::STATE_DEMOPLAYBACK)
	{
		GameClient()->OnRelease();
	}
}

void CMenus::OnShutdown()
{
	SaveMessengerUnreadCache();
	SaveStickerUsage();
	for(auto &Texture : m_aEmojiTextures)
		Graphics()->UnloadTexture(&Texture);
	for(auto &Texture : m_aMenuCursorTextures)
		Graphics()->UnloadTexture(&Texture);
	m_CommunityIcons.Shutdown();
}

bool CMenus::OnCursorMove(float x, float y, IInput::ECursorType CursorType)
{
	if(!m_MenuActive)
		return false;

	Ui()->ConvertMouseMove(&x, &y, CursorType);
	Ui()->OnCursorMove(x, y);

	return true;
}

bool CMenus::OnInput(const IInput::CEvent &Event)
{
	// Escape key is always handled to activate/deactivate menu
	if((Event.m_Flags & IInput::FLAG_PRESS && Event.m_Key == KEY_ESCAPE) || IsActive())
	{
		Ui()->OnInput(Event);
		return true;
	}
	return false;
}

void CMenus::OnStateChange(int NewState, int OldState)
{
	m_ReivOnlineSince = NewState == IClient::STATE_ONLINE ? std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() : 0;
	m_ReivUpdateUntil = 0;
	m_ReivUpdateNextCheck = 0;
	// reset active item
	Ui()->SetActiveItem(nullptr);
	if(NewState == IClient::STATE_CONNECTING || NewState == IClient::STATE_OFFLINE || OldState == IClient::STATE_ONLINE)
		m_ConnectionVisual = {};

	if(OldState == IClient::STATE_ONLINE || OldState == IClient::STATE_OFFLINE)
		TextRender()->DeleteTextContainer(m_MotdTextContainerIndex);

	if(NewState == IClient::STATE_OFFLINE)
	{
		if(OldState >= IClient::STATE_ONLINE && NewState < IClient::STATE_QUITTING)
			UpdateMusicState();
		m_Popup = POPUP_NONE;
		if(Client()->ErrorString() && Client()->ErrorString()[0] != 0)
		{
			if(str_find(Client()->ErrorString(), "password"))
			{
				m_Popup = POPUP_PASSWORD;
				m_PasswordInput.SelectAll();
				Ui()->SetActiveItem(&m_PasswordInput);
			}
			else
			{
				m_Popup = POPUP_DISCONNECTED;
			}
		}
	}

	else if(NewState == IClient::STATE_ONLINE || NewState == IClient::STATE_DEMOPLAYBACK)
	{
		if(m_Popup != POPUP_WARNING)
		{
			m_Popup = POPUP_NONE;
			SetActive(false);
		}
	}
}

void CMenus::OnWindowResize()
{
	TextRender()->DeleteTextContainer(m_MotdTextContainerIndex);
}

void CMenus::PollReivUpdate()
{
#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
	static const auto s_Installed = [&] {
		void *pData = nullptr;
		unsigned Size = 0;
		char aPath[IO_MAX_PATH_LENGTH];
		if(!Storage()->ReadFile(Storage()->GetBinaryPathAbsolute("data/rise-release.json", aPath, sizeof(aPath)), IStorage::TYPE_ABSOLUTE, &pData, &Size))
			return std::array<std::string, 2>{};
		const std::unique_ptr<json_value, decltype(&json_value_free)> Manifest(JsonParse(static_cast<const json_char *>(pData), Size), json_value_free);
		free(pData);
		const char *pBuild = Manifest ? json_string_get(json_object_get(Manifest.get(), "build_id")) : nullptr;
		const char *pPrevious = Manifest ? json_string_get(json_object_get(Manifest.get(), "previous_public_build")) : nullptr;
		return std::array<std::string, 2>{pBuild ? pBuild : "", pPrevious ? pPrevious : ""};
	}();

	if(s_Installed[0].empty())
		return;
	if(m_pReivUpdateCheck && m_pReivUpdateCheck->Done())
	{
		const std::unique_ptr<json_value, decltype(&json_value_free)> Release(
			m_pReivUpdateCheck->State() == EHttpState::DONE ? m_pReivUpdateCheck->ResultJson() : nullptr, json_value_free);
		m_pReivUpdateCheck.reset();
		if(Release && (*Release)["build_id"].type == json_string && (*Release)["sha256"].type == json_string)
		{
			const std::string Build = static_cast<const char *>((*Release)["build_id"]);
			const std::string Hash = static_cast<const char *>((*Release)["sha256"]);
			SHA256_DIGEST Digest;
			if(Build.size() == 36 && Build.find_first_not_of("0123456789abcdef-") == std::string::npos &&
				Build != s_Installed[0] && Build != s_Installed[1] && Hash.size() == 64 && sha256_from_str(&Digest, Hash.c_str()) == 0)
			{
				if(g_Config.m_ClReivUpdateNotify && Client()->State() == IClient::STATE_ONLINE &&
					m_ReivOnlineSince && (*Release)["published_at"].type == json_integer &&
					static_cast<int64_t>((*Release)["published_at"]) > m_ReivOnlineSince &&
					Build != m_ReivObservedRelease)
					m_ReivUpdateUntil = time_get() + 15 * time_freq();
				m_ReivUpdateBuild = Build;
				m_ReivUpdateHash = Hash;
			}
			else
				m_ReivUpdateBuild.clear();
			m_ReivObservedRelease = Build;
		}
	}
	const int64_t Now = time_timestamp();
	if(!m_pReivUpdateCheck && Now >= m_ReivUpdateNextCheck)
	{
		m_ReivUpdateNextCheck = Now + 15;
		const std::string Origin = CReivSync::ResolveOrigin(g_Config.m_ClReivApiUrl);
		if(!Origin.starts_with("https://"))
			return;
		m_pReivUpdateCheck = HttpGet((Origin + "/v1/updates/windows-x64").c_str());
		m_pReivUpdateCheck->MaxResponseSize(4096);
		Http()->Run(m_pReivUpdateCheck);
	}
#endif
}

void CMenus::PollTestNotice()
{
	const int64_t Now = time_get();
	if(m_pTestNotice && m_pTestNotice->Done())
	{
		const std::unique_ptr<json_value, decltype(&json_value_free)> Notice(
			m_pTestNotice->State() == EHttpState::DONE ? m_pTestNotice->ResultJson() : nullptr, json_value_free);
		m_pTestNotice.reset();
		if(Notice && (*Notice)["id"].type == json_string && (*Notice)["message"].type == json_string && (*Notice)["seconds"].type == json_integer)
		{
			const std::string Id = static_cast<const char *>((*Notice)["id"]);
			const std::string Message = static_cast<const char *>((*Notice)["message"]);
			const auto Seconds = (*Notice)["seconds"].u.integer;
			if(Id.size() == 32 && Id.find_first_not_of("0123456789abcdef") == std::string::npos &&
				Id != m_TestNoticeId && !Message.empty() && Message.size() <= 640 &&
				str_utf8_check(Message.c_str()) && Seconds > 0 && Seconds <= 300)
			{
				m_TestNoticeId = Id;
				m_TestNoticeText = Message;
				m_TestNoticeUpdate = (*Notice)["kind"].type == json_string &&
						     str_comp(static_cast<const char *>((*Notice)["kind"]), "update") == 0;
				m_TestNoticeGameUntil = Now + std::min<int64_t>(Seconds, m_TestNoticeUpdate ? 15 : g_Config.m_ClIslandDuration) * time_freq();
				m_TestNoticeUntil = Now + Seconds * time_freq();
				m_TestNoticeStarted = 0;
			}
		}
	}
	if(!g_Config.m_ClReivUpdateNotify || m_pTestNotice || Now < m_TestNoticeNextPoll)
		return;
	m_TestNoticeNextPoll = Now + 2 * time_freq();
	const std::string Origin = CReivSync::ResolveOrigin(g_Config.m_ClReivApiUrl);
	if(!Origin.starts_with("https://"))
		return;
	m_pTestNotice = HttpGet((Origin + "/v1/test-notice").c_str());
	m_pTestNotice->MaxResponseSize(4096);
	m_pTestNotice->Timeout(CTimeout{1500, 4000, 0, 0});
	Http()->Run(m_pTestNotice);
}

const char *CMenus::OnlineNoticeIslandText() const
{
#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
	const auto Now = time_get();
	if(g_Config.m_ClReivUpdateNotify)
	{
		if(Now < m_ReivUpdateUntil)
			return Localize("Reiv update available");
		if(!m_TestNoticeStarted && Now < m_TestNoticeGameUntil)
			return m_TestNoticeUpdate ? Localize("Reiv update available") : m_TestNoticeText.c_str();
	}
#endif
	return nullptr;
}

void CMenus::RenderNoticeIsland(bool Interactive)
{
	// In active gameplay the HUD owns the whole group, including the race timer.
	if(Client()->State() == IClient::STATE_ONLINE && !IsActive())
	{
		m_NoticeIslandVisibility = 0.0f;
		return;
	}
	bool TransferActive = false;
#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)
	static std::shared_ptr<IHttpRequest> s_pPackage;
	static std::future<bool> s_Install;
	TransferActive = s_pPackage != nullptr || s_Install.valid();
#endif
	const bool OfflineOrMenu = Client()->State() == IClient::STATE_OFFLINE || Client()->State() == IClient::STATE_CONNECTING ||
				   Client()->State() == IClient::STATE_LOADING || (Client()->State() == IClient::STATE_ONLINE && IsActive());
	if(OfflineOrMenu && g_Config.m_ClStatusIsland)
	{
		static std::string s_RequestName;
		static bool s_IsMessage = false;
		static int64_t s_Expires = 0;
		static float s_Visibility = 0.0f;
		const auto Now = time_get();
		const bool Online = Client()->State() == IClient::STATE_ONLINE;
		const bool UpdateVisible = g_Config.m_ClReivUpdateNotify &&
					   ((Online && Now < m_ReivUpdateUntil) || (!Online && TransferActive) ||
						   Now < (Online ? m_TestNoticeGameUntil : m_TestNoticeUntil));
		if(!UpdateVisible && s_Visibility < 0.01f && Now >= s_Expires)
		{
			s_RequestName = GameClient()->m_LocalProfile.Sync().TakeFriendRequestNotice();
			s_IsMessage = s_RequestName.empty();
			if(s_IsMessage)
				s_RequestName = TakeMessengerNotice();
			if(!s_RequestName.empty())
				s_Expires = Now + time_freq() * g_Config.m_ClIslandDuration;
		}
		const float Frame = std::clamp(Client()->RenderFrameTime(), 0.0f, 0.1f);
		s_Visibility = UiAnimation::Visibility(s_Visibility, !UpdateVisible && Now < s_Expires, Frame);
		if(s_Visibility >= 0.01f && !s_RequestName.empty() && !UpdateVisible)
		{
			Ui()->MapScreen();
			const CUIRect Screen = *Ui()->Screen();
			const float Projection = Screen.h / ReivStyle::ISLAND_REFERENCE_HEIGHT;
			const float Scale = Projection * g_Config.m_ClIslandSize / 100.0f;
			const float Font = ReivStyle::ISLAND_FONT * Scale;
			char aText[128];
			str_format(aText, sizeof(aText), s_IsMessage ? Localize("New message from %s") : Localize("Friend request from %s"), s_RequestName.c_str());
			const float Width = std::min(Screen.w - 12.0f, TextRender()->TextWidth(Font, aText) + 28.0f * Scale);
			const CUIRect Body{Screen.Center().x - Width * 0.5f, Screen.y + mix(-21.0f, static_cast<float>(g_Config.m_ClIslandTopOffset), s_Visibility) * Projection,
				Width, ReivStyle::ISLAND_HEIGHT * Scale};
			const ColorRGBA Accent = ReivStyle::IslandColor(g_Config.m_ClIslandFriendRequestColor, DefaultConfig::ClIslandFriendRequestColor, ReivStyle::MINT);
			const float Radius = ReivStyle::Bay::IslandRadius(Body);
			const float Opacity = s_Visibility * g_Config.m_ClIslandOpacity / 100.0f;
			ReivStyle::Bay::Island(Graphics(), Body, Radius, Opacity, g_Config.m_ClReivIslandMinimal,
				Accent, ColorRGBA(Accent.r * 0.32f, Accent.g * 0.32f, Accent.b * 0.32f), Accent);
			if(g_Config.m_ClIslandSnow)
			{
				const auto Atlas = !Graphics()->IsConfigModernAPI() ? GameClient()->m_Effects.WeatherSprite(1) : IGraphics::CTextureHandle{};
				ReivStyle::DrawIslandSnow(Graphics(), Body, Radius, Scale, Opacity, Now, Atlas);
			}
			CUIRect Icon, Text;
			Body.VMargin(8.0f * Scale, &Text);
			Text.VSplitLeft(12.0f * Scale, &Icon, &Text);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			Ui()->DoLabel(&Icon, "\uF0E0", Font, TEXTALIGN_ML);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Ui()->DoLabel(&Text, aText, Font, TEXTALIGN_ML, {.m_MaxWidth = Text.w, .m_EllipsisAtEnd = true});
			return;
		}
	}

#if defined(CONF_FAMILY_WINDOWS) && defined(CONF_ARCH_AMD64)

	if(!g_Config.m_ClReivUpdateNotify || !g_Config.m_ClStatusIsland)
		m_NoticeIslandVisibility = 0.0f;
	else
	{
		const auto &s_Build = m_ReivUpdateBuild;
		const auto &s_Hash = m_ReivUpdateHash;
		static std::string s_DownloadBuild;
		static SHA256_DIGEST s_DownloadDigest;
		static bool s_Failed = false;
		static std::string s_DisplayedId, s_Status, s_ProgressText;
		static bool s_Busy = false, s_HasButton = false, s_TextNotice = false;
		static float s_ProgressAmount = 0.0f;
		static UiAnimation::CFloat s_Expansion, s_Progress;
		static std::chrono::nanoseconds s_DownloadStarted{};
		static int64_t s_SpeedSampleTime = 0;
		static double s_SpeedSampleBytes = 0.0, s_BytesPerSecond = 0.0;
		const std::string Origin = CReivSync::ResolveOrigin(g_Config.m_ClReivApiUrl);
		if(Origin.starts_with("https://"))
		{
			const auto Now = time_get();
			const bool Online = Client()->State() == IClient::STATE_ONLINE;
			const bool RealPrompt = (!Online && !s_Build.empty()) || (Online && Now < m_ReivUpdateUntil);
			const bool PreviewBusy = !Online && m_TestNoticeStarted && Now - m_TestNoticeStarted < 10 * time_freq();
			const bool TestVisible = PreviewBusy || (!m_TestNoticeStarted && Now < (Online ? m_TestNoticeGameUntil : m_TestNoticeUntil));
			const bool Transfer = s_pPackage || s_Install.valid();
			const bool Preview = (Online || !Transfer) && TestVisible;
			const bool Visible = RealPrompt || (!Online && Transfer) || Preview;
			const std::string &NoticeId = Preview ? m_TestNoticeId : !Online && Transfer ? s_DownloadBuild :
												       s_Build;
			if(m_NoticeIslandVisibility <= 0.0f)
			{
				s_DisplayedId = Visible ? NoticeId : std::string{};
				m_NoticeIslandVisibility = 0.0f;
			}
			const bool Show = Visible && NoticeId == s_DisplayedId;
			const float Frame = std::clamp(Client()->RenderFrameTime(), 0.0001f, 0.1f);
			m_NoticeIslandVisibility = UiAnimation::Visibility(m_NoticeIslandVisibility, Show, Frame);
			if(m_NoticeIslandVisibility >= 0.01f)
			{
				Ui()->MapScreen();
				const auto AnimationTime = time_get_nanoseconds();
				if(Show)
				{
					s_Busy = !Online && (Transfer || (Preview && PreviewBusy));
					s_TextNotice = Preview && !m_TestNoticeUpdate;
					s_HasButton = !Online && !s_Busy && !s_TextNotice;
					s_Status = s_TextNotice                  ? m_TestNoticeText :
						   !s_Busy                       ? Localize(!Online && !Preview && s_Failed ? "Update failed" : "Reiv update available") :
						   !Preview && s_Install.valid() ? Localize("Installing update") :
										   Localize("Downloading update");
				}
				const bool HasButton = !Online && s_HasButton;
				const float Entry = m_NoticeIslandVisibility;
				const float Expansion = s_Expansion.Update(AnimationTime, s_Busy ? 1.0f : 0.0f, UiAnimation::TAB);
				const CUIRect Screen = *Ui()->Screen();
				const float Projection = Screen.h / ReivStyle::ISLAND_REFERENCE_HEIGHT;
				const float Scale = Projection * g_Config.m_ClIslandSize / 100.0f;
				const float Font = ReivStyle::ISLAND_FONT * Scale;
				const float Height = ReivStyle::ISLAND_HEIGHT * Scale;
				const char *pStatus = s_Status.c_str();
				const char *pUpdate = Localize("Update");
				const float ButtonWidth = HasButton ? TextRender()->TextWidth(Font * 0.85f, pUpdate) + 14.0f * Scale : 0.0f;
				const float LabelWidth = TextRender()->TextWidth(Font, pStatus) + 30.0f * Scale;
				const float TargetWidth = std::min(Screen.w - 12.0f * Projection,
					std::max(LabelWidth + ButtonWidth, 130.0f * Scale * Expansion));
				const float Width = TargetWidth * mix(0.8f, 1.0f, Entry);
				const CUIRect Rect{Screen.Center().x - Width * 0.5f,
					Screen.y + mix(-21.0f, static_cast<float>(g_Config.m_ClIslandTopOffset), Entry) * Projection,
					Width, Height + 14.0f * Scale * Expansion};
				const float Radius = ReivStyle::Bay::IslandRadius(Rect);
				const float Opacity = g_Config.m_ClIslandOpacity * Entry / 100.0f;
				ReivStyle::Bay::Island(Graphics(), Rect, Radius, Opacity, g_Config.m_ClReivIslandMinimal);
				if(g_Config.m_ClIslandSnow)
				{
					const auto Atlas = !Graphics()->IsConfigModernAPI() ? GameClient()->m_Effects.WeatherSprite(1) : IGraphics::CTextureHandle{};
					ReivStyle::DrawIslandSnow(Graphics(), Rect, Radius, Scale, Opacity, Now, Atlas);
				}

				CUIRect Content, Heading, Message, Icon, Button;
				Ui()->ClipEnable(&Rect);
				const CUIRect Layout{Rect.Center().x - TargetWidth * 0.5f, Rect.y, TargetWidth, Rect.h};
				Layout.HSplitTop(Height, &Heading, &Content);
				Heading.VMargin(8.0f * Scale, &Heading);
				Heading.VSplitLeft(12.0f * Scale, &Icon, &Message);
				if(HasButton)
					Message.VSplitRight(ButtonWidth, &Message, &Button);
				TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
				Ui()->DoLabel(&Icon, s_TextNotice ? "\uF0E5" : "\uF019", Font, TEXTALIGN_ML);
				TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
				Ui()->DoLabel(&Message, pStatus, Font, TEXTALIGN_ML, {.m_MaxWidth = Message.w, .m_EllipsisAtEnd = true});
				static CButtonContainer s_UpdateButton;
				if(Show && s_Busy)
				{
					const int64_t SampleTime = time_get();
					const double Bytes = s_pPackage ? s_pPackage->Current() : s_SpeedSampleBytes;
					if(s_pPackage && SampleTime - s_SpeedSampleTime >= time_freq() / 3)
					{
						s_BytesPerSecond = std::max(0.0, Bytes - s_SpeedSampleBytes) * time_freq() / (SampleTime - s_SpeedSampleTime);
						s_SpeedSampleTime = SampleTime;
						s_SpeedSampleBytes = Bytes;
					}
					const double Size = s_pPackage ? s_pPackage->Size() : 0.0;
					const float PreviewProgress = static_cast<float>(Now - m_TestNoticeStarted) / (10 * time_freq());
					const float TargetProgress = Preview ? PreviewProgress : s_pPackage && !s_pPackage->Done() ? (Size > 0.0 ? static_cast<float>(std::clamp(Bytes / Size, 0.0, 1.0)) : 0.0f) :
																     1.0f;
					s_ProgressAmount = Preview ? TargetProgress : s_Progress.Update(AnimationTime - s_DownloadStarted + 1ns, TargetProgress, 220ms);
					const int Percent = static_cast<int>(TargetProgress * 100.0f);
					char aDetails[96];
					str_format(aDetails, sizeof(aDetails), "%d%%   %.1f %s", Percent, Preview ? 6300.0 + 950.0 * std::sin(PreviewProgress * 18.0) : s_BytesPerSecond / 1024.0, Localize("KiB/s"));
					s_ProgressText = aDetails;
				}
				if(s_Busy && Content.h >= 10.0f * Scale)
				{
					CUIRect ProgressText, Track, Filled;
					Content.VMargin(12.0f * Scale, &Content);
					Content.HSplitTop(8.0f * Scale, &ProgressText, &Content);
					Ui()->DoLabel(&ProgressText, s_ProgressText.c_str(), Font * 0.8f, TEXTALIGN_MC);
					Content.HSplitTop(2.0f * Scale, &Track, nullptr);
					Track.Draw(ReivStyle::MUTED.WithAlpha(0.22f), IGraphics::CORNER_ALL, 1.5f);
					Track.VSplitLeft(Track.w * s_ProgressAmount, &Filled, nullptr);
					if(Filled.w > 0.0f)
						ReivStyle::DrawGradient(Graphics(), Filled, 0.96f, std::min(1.5f, Filled.w * 0.5f));
				}
				bool UpdateClicked = false;
				if(HasButton)
				{
					Button.HMargin(3.0f * Scale, &Button);
					UpdateClicked = Interactive && Show && Entry >= 0.95f && Ui()->DoButtonLogic(&s_UpdateButton, 0, &Button, BUTTONFLAG_LEFT);
					const float ButtonAlpha = Interactive && Ui()->HotItem() == &s_UpdateButton ? 0.24f : 0.12f;
					Button.Draw(ReivStyle::Bay::Accent.WithAlpha(ButtonAlpha * Entry), IGraphics::CORNER_ALL, Button.h * 0.5f);
					Ui()->DoLabel(&Button, pUpdate, Font * 0.85f, TEXTALIGN_MC);
				}
				Ui()->ClipDisable();
				if(UpdateClicked)
				{
					SHA256_DIGEST Digest;
					if(Preview)
						m_TestNoticeStarted = Now;
					else if(sha256_from_str(&Digest, s_Hash.c_str()) == 0)
					{
						s_Failed = false;
						s_DownloadBuild = s_Build;
						s_DownloadDigest = Digest;
						s_DownloadStarted = AnimationTime;
						s_Progress = {};
						s_Progress.Update(1ns, 0.0f, 220ms);
						s_SpeedSampleTime = time_get();
						s_SpeedSampleBytes = s_BytesPerSecond = 0.0;
						s_pPackage = HttpGet((Origin + "/v1/updates/windows-x64/package?build=" + s_Build).c_str());
						s_pPackage->Timeout(CTimeout{8000, 600000, 500, 15});
						s_pPackage->MaxResponseSize(268435456);
						s_pPackage->ExpectSha256(Digest);
						s_pPackage->WriteToFile(Storage(), "rise-update-package.zip", IStorage::TYPE_SAVE);
						Http()->Run(s_pPackage);
					}
				}
			}
			if(s_pPackage && s_pPackage->Done() && !Client()->EditorHasUnsavedData())
			{
				s_Failed = s_pPackage->State() != EHttpState::DONE;
				if(!s_Failed)
				{
					char aArchive[IO_MAX_PATH_LENGTH], aInstall[IO_MAX_PATH_LENGTH];
					Storage()->GetCompletePath(IStorage::TYPE_SAVE, "rise-update-package.zip", aArchive, sizeof(aArchive));
					Storage()->GetBinaryPathAbsolute(".", aInstall, sizeof(aInstall));
					s_Install = std::async(std::launch::async, InstallReivUpdate, std::string(aArchive), std::string(aInstall), s_DownloadBuild, s_DownloadDigest);
				}
				s_pPackage.reset();
			}
			if(s_Install.valid() && s_Install.wait_for(0s) == std::future_status::ready)
			{
				s_Failed = !s_Install.get();
				if(!s_Failed)
					Client()->Restart();
			}
		}
	}
#endif
}

void CMenus::OnRender()
{
	const int64_t BanUntil = GameClient()->m_LocalProfile.Sync().DeviceBanUntil();
	if(BanUntil >= 0)
	{
		char aMessage[160];
		if(BanUntil == 0)
			str_copy(aMessage, Localize("Your device is banned permanently."));
		else
		{
			char aDate[64];
			str_timestamp_ex(BanUntil, aDate, sizeof(aDate), "%Y-%m-%d %H:%M");
			str_format(aMessage, sizeof(aMessage), Localize("Your device is banned until %s."), aDate);
		}
		IGraphics::CMessageBox Message;
		Message.m_pTitle = Localize("Access blocked");
		Message.m_pMessage = aMessage;
		Client()->ShowMessageBox(Message);
		Client()->Quit();
		return;
	}
	PollReivUpdate();
	PollTestNotice();
	TickReivMessenger();
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
		SetActive(true);

	if(Client()->State() == IClient::STATE_ONLINE && GameClient()->m_ServerMode == CGameClient::SERVERMODE_PUREMOD)
	{
		Client()->Disconnect();
		SetActive(true);
		PopupMessage(Localize("Disconnected"), Localize("The server is running a non-standard tuning on a pure game type."), Localize("Ok"));
	}

	if(!IsActive())
	{
		if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			SetActive(true);
		}
		else if(Client()->State() != IClient::STATE_DEMOPLAYBACK)
		{
			Ui()->ClearHotkeys();
			RenderNoticeIsland(false);
			return;
		}
	}

	Ui()->StartCheck();
	UpdateColors();

	Ui()->Update();

	if(!m_EditingAliasId.empty())
	{
		const int Page = Client()->State() == IClient::STATE_ONLINE ? m_GamePage : m_MenuPage;
		if(m_FriendProfileId != m_EditingAliasId || (Page != PAGE_PROFILE && Page != PAGE_REIV_FRIENDS) ||
			(m_Popup == POPUP_NONE && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE)))
		{
			m_FriendAliasInput.Deactivate();
			m_EditingAliasId.clear();
		}
	}

	if(m_Popup == POPUP_NONE && m_ProfileReturnToMessenger &&
		(Client()->State() == IClient::STATE_ONLINE ? m_GamePage : m_MenuPage) == PAGE_PROFILE &&
		Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		ReturnToMessengerFromProfile();

	if(Client()->State() == IClient::STATE_ONLINE && m_Popup == POPUP_NONE &&
		(m_GamePage == PAGE_PROFILE || (m_GamePage == PAGE_REIV_FRIENDS && !m_FriendProfileId.empty())) &&
		Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
	{
		SetActive(false);
		Ui()->FinishCheck();
		Ui()->ClearHotkeys();
		return;
	}

	if(IsActive())
		Ui()->DoBackButton();

	if(m_Popup == POPUP_NONE && !m_FriendProfileId.empty() && Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
	{
		m_FriendProfileId.clear();
		GameClient()->m_LocalProfile.Sync().ViewFriendProfile("");
	}

	Render();
	RenderNoticeIsland(IsActive());

	if(IsActive())
	{
		Ui()->RenderBackButton();
		const vec2 Mouse = Ui()->MousePos();
		const auto Now = time_get();
		if(Ui()->MouseButtonClicked(0) || Ui()->MouseButtonClicked(1))
		{
			m_MenuClickAt = Now;
			m_MenuClickPosition = Mouse;
		}
		const float Age = (Now - m_MenuClickAt) / (0.32f * time_freq());
		if(Age >= 0.0f && Age < 1.0f)
		{
			const float Radius = 3.0f + 17.0f * Age * (2.0f - Age);
			Graphics()->TextureClear();
			Graphics()->LinesBegin();
			Graphics()->SetColor(0.20f, 0.90f, 0.82f, 0.8f * (1.0f - Age));
			for(int Segment = 0; Segment < 24; ++Segment)
			{
				const vec2 A = m_MenuClickPosition + direction(Segment * 2.0f * pi / 24) * Radius;
				const vec2 B = m_MenuClickPosition + direction((Segment + 1) * 2.0f * pi / 24) * Radius;
				const IGraphics::CLineItem Line(A.x, A.y, B.x, B.y);
				Graphics()->LinesDraw(&Line, 1);
			}
			Graphics()->LinesEnd();
		}
		const float Scale = Age >= 0.0f && Age < 1.0f ? 1.0f - 0.20f * std::sin(Age * pi) * (1.0f - Age) : 1.0f;
		RenderMenuCursor(Mouse, Scale);
	}

	// render debug information
	if(g_Config.m_Debug)
		Ui()->DebugRender(2.0f, Ui()->Screen()->h - 12.0f);

	if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		SetActive(false);

	Ui()->FinishCheck();
	Ui()->ClearHotkeys();
}

void CMenus::RenderMenuCursor(vec2 Mouse, float Scale)
{
	const auto &Texture = m_aMenuCursorTextures[0];
	if(!Texture.IsValid())
	{
		RenderTools()->RenderCursor(Mouse, 24.0f);
		return;
	}
	const vec2 Pos = Mouse - vec2(3.5f, 3.1f) * Scale;
	Graphics()->TextureSet(Texture);
	Graphics()->WrapClamp();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	const IGraphics::CQuadItem Quad(Pos.x, Pos.y, 38.0f * Scale, 38.0f * Scale);
	Graphics()->QuadsDrawTL(&Quad, 1);
	Graphics()->QuadsEnd();
	Graphics()->WrapNormal();
}

void CMenus::UpdateColors()
{
	ms_GuiColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_UiColor, true));

	ms_ColorTabbarInactiveOutgame = ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f);
	ms_ColorTabbarActiveOutgame = ColorRGBA(16 / 255.0f, 19 / 255.0f, 27 / 255.0f, 0.80f);
	ms_ColorTabbarHoverOutgame = ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f);

	const float ColorIngameScaleI = 0.5f;
	const float ColorIngameScaleA = 0.2f;

	ms_ColorTabbarInactiveIngame = ColorRGBA(
		ms_GuiColor.r * ColorIngameScaleI,
		ms_GuiColor.g * ColorIngameScaleI,
		ms_GuiColor.b * ColorIngameScaleI,
		ms_GuiColor.a * 0.8f);

	ms_ColorTabbarActiveIngame = ColorRGBA(
		ms_GuiColor.r * ColorIngameScaleA,
		ms_GuiColor.g * ColorIngameScaleA,
		ms_GuiColor.b * ColorIngameScaleA,
		ms_GuiColor.a);

	ms_ColorTabbarHoverIngame = ColorRGBA(1.0f, 1.0f, 1.0f, 0.75f);
}

void CMenus::RenderBackground()
{
	const float ScreenHeight = 300.0f;
	const float ScreenWidth = ScreenHeight * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(ScreenWidth, ScreenHeight);

	// render background color
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(ms_GuiColor.WithAlpha(1.0f));
	const IGraphics::CQuadItem BackgroundQuadItem = IGraphics::CQuadItem(0, 0, ScreenWidth, ScreenHeight);
	Graphics()->QuadsDrawTL(&BackgroundQuadItem, 1);
	Graphics()->QuadsEnd();

	// render the tiles
	Graphics()->TextureClear();
	Graphics()->QuadsBegin();
	Graphics()->SetColor(0.0f, 0.0f, 0.0f, 0.045f);
	const float Size = 15.0f;
	const float OffsetTime = std::fmod(Client()->GlobalTime() * 0.15f, 2.0f);
	IGraphics::CQuadItem aCheckerItems[64];
	size_t NumCheckerItems = 0;
	const int NumItemsWidth = std::ceil(ScreenWidth / Size);
	const int NumItemsHeight = std::ceil(ScreenHeight / Size);
	for(int y = -2; y < NumItemsHeight; y++)
	{
		for(int x = 0; x < NumItemsWidth + 4; x += 2)
		{
			aCheckerItems[NumCheckerItems] = IGraphics::CQuadItem((x - 2 * OffsetTime + (y & 1)) * Size, (y + OffsetTime) * Size, Size, Size);
			NumCheckerItems++;
			if(NumCheckerItems == std::size(aCheckerItems))
			{
				Graphics()->QuadsDrawTL(aCheckerItems, NumCheckerItems);
				NumCheckerItems = 0;
			}
		}
	}
	if(NumCheckerItems != 0)
		Graphics()->QuadsDrawTL(aCheckerItems, NumCheckerItems);
	Graphics()->QuadsEnd();

	// render border fade
	Graphics()->TextureSet(m_TextureBlob);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	const IGraphics::CQuadItem BlobQuadItem = IGraphics::CQuadItem(-100, -100, ScreenWidth + 200, ScreenHeight + 200);
	Graphics()->QuadsDrawTL(&BlobQuadItem, 1);
	Graphics()->QuadsEnd();

	// restore screen
	Ui()->MapScreen();
}

int CMenus::DoButton_CheckBox_Tristate(const void *pId, const char *pText, TRISTATE Checked, const CUIRect *pRect)
{
	switch(Checked)
	{
	case TRISTATE::NONE:
		return DoButton_CheckBox_Common(pId, pText, "", pRect, BUTTONFLAG_LEFT);
	case TRISTATE::SOME:
		return DoButton_CheckBox_Common(pId, pText, "O", pRect, BUTTONFLAG_LEFT);
	case TRISTATE::ALL:
		return DoButton_CheckBox_Common(pId, pText, "X", pRect, BUTTONFLAG_LEFT);
	default:
		dbg_assert_failed("Invalid tristate. Checked: %d", static_cast<int>(Checked));
	}
}

int CMenus::MenuImageScan(const char *pName, int IsDir, int DirType, void *pUser)
{
	const char *pExtension = ".png";
	CMenuImage MenuImage;
	CMenus *pSelf = static_cast<CMenus *>(pUser);
	if(IsDir || !str_endswith(pName, pExtension) || str_length(pName) - str_length(pExtension) >= (int)sizeof(MenuImage.m_aName))
		return 0;

	char aPath[IO_MAX_PATH_LENGTH];
	str_format(aPath, sizeof(aPath), "menuimages/%s", pName);

	CImageInfo Info;
	if(!pSelf->Graphics()->LoadPng(Info, aPath, DirType))
	{
		log_error("menus", "Failed to load menu image from '%s'", aPath);
		return 0;
	}
	if(Info.m_Format != CImageInfo::FORMAT_RGBA)
	{
		Info.Free();
		log_error("menus", "Failed to load menu image from '%s': must be an RGBA image", aPath);
		return 0;
	}

	MenuImage.m_OrgTexture = pSelf->Graphics()->LoadTextureRaw(Info, 0, aPath);

	ConvertToGrayscale(Info);
	MenuImage.m_GreyTexture = pSelf->Graphics()->LoadTextureRawMove(Info, 0, aPath);

	str_truncate(MenuImage.m_aName, sizeof(MenuImage.m_aName), pName, str_length(pName) - str_length(pExtension));
	pSelf->m_vMenuImages.push_back(MenuImage);

	pSelf->RenderLoading(Localize("Loading Reiv Client"), Localize("Loading menu images"), 0);

	return 0;
}

const CMenus::CMenuImage *CMenus::FindMenuImage(const char *pName)
{
	for(auto &Image : m_vMenuImages)
		if(str_comp(Image.m_aName, pName) == 0)
			return &Image;
	return nullptr;
}

void CMenus::SetMenuPage(int NewPage)
{
	const int OldPage = m_MenuPage;
	if(NewPage == PAGE_PROFILE)
		m_ProfileShowReiv = true;
	m_MenuPage = NewPage;
	if(NewPage >= PAGE_INTERNET && NewPage <= PAGE_FAVORITE_COMMUNITY_5)
	{
		g_Config.m_UiPage = NewPage;
		bool ForceRefresh = false;
		if(m_ForceRefreshLanPage && NewPage == PAGE_LAN)
		{
			ForceRefresh = true;
			m_ForceRefreshLanPage = false;
		}
		if(OldPage != NewPage || ForceRefresh)
		{
			RefreshBrowserTab(ForceRefresh);
		}
	}
}

void CMenus::RefreshBrowserTab(bool Force)
{
	if(g_Config.m_UiPage == PAGE_INTERNET)
	{
		if(Force || ServerBrowser()->GetCurrentType() != IServerBrowser::TYPE_INTERNET)
		{
			if(Force || ServerBrowser()->GetCurrentType() == IServerBrowser::TYPE_LAN)
			{
				Client()->RequestDDNetInfo();
			}
			ServerBrowser()->Refresh(IServerBrowser::TYPE_INTERNET);
			UpdateCommunityCache(true);
		}
	}
	else if(g_Config.m_UiPage == PAGE_LAN)
	{
		if(Force || ServerBrowser()->GetCurrentType() != IServerBrowser::TYPE_LAN)
		{
			ServerBrowser()->Refresh(IServerBrowser::TYPE_LAN);
			UpdateCommunityCache(true);
		}
	}
	else if(g_Config.m_UiPage == PAGE_FAVORITES)
	{
		if(Force || ServerBrowser()->GetCurrentType() != IServerBrowser::TYPE_FAVORITES)
		{
			if(Force || ServerBrowser()->GetCurrentType() == IServerBrowser::TYPE_LAN)
			{
				Client()->RequestDDNetInfo();
			}
			ServerBrowser()->Refresh(IServerBrowser::TYPE_FAVORITES);
			UpdateCommunityCache(true);
		}
	}
	else if(g_Config.m_UiPage >= PAGE_FAVORITE_COMMUNITY_1 && g_Config.m_UiPage <= PAGE_FAVORITE_COMMUNITY_5)
	{
		const int BrowserType = g_Config.m_UiPage - PAGE_FAVORITE_COMMUNITY_1 + IServerBrowser::TYPE_FAVORITE_COMMUNITY_1;
		if(Force || ServerBrowser()->GetCurrentType() != BrowserType)
		{
			if(Force || ServerBrowser()->GetCurrentType() == IServerBrowser::TYPE_LAN)
			{
				Client()->RequestDDNetInfo();
			}
			ServerBrowser()->Refresh(BrowserType);
			UpdateCommunityCache(true);
		}
	}
}

void CMenus::ForceRefreshLanPage()
{
	m_ForceRefreshLanPage = true;
}

void CMenus::SetShowStart(bool ShowStart)
{
	m_ShowStart = ShowStart;
}

void CMenus::ShowQuitPopup()
{
	m_Popup = POPUP_QUIT;
}

void CMenus::JoinTutorial()
{
	m_JoinTutorial.m_Queued = true;
	m_JoinTutorial.m_Status = CJoinTutorial::EStatus::REFRESHING;
	m_JoinTutorial.m_TryRefresh = false;
	m_JoinTutorial.m_TriedRefresh = false;
	m_JoinTutorial.m_LocalServerState = CJoinTutorial::ELocalServerState::NOT_TRIED;
	m_JoinTutorial.m_StateChange = time_get_nanoseconds();
}
