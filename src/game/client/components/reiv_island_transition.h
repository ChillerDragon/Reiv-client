#ifndef GAME_CLIENT_COMPONENTS_REIV_ISLAND_TRANSITION_H
#define GAME_CLIENT_COMPONENTS_REIV_ISLAND_TRANSITION_H

#include <game/client/reiv_bay.h>

namespace ReivIsland
{
	inline void Notice(ITextRender *pTextRender, const CUIRect &Body, float Font, float IslandScale, const char *pIcon, const char *pText, ColorRGBA Tint, float Opacity)
	{
		const float LabelY = Body.Center().y - Font / 2;
		const float Diameter = Body.h * 0.78f;
		const CUIRect Icon{Body.x + (Body.h - Diameter) / 2, Body.y + (Body.h - Diameter) / 2, Diameter, Diameter};
		Icon.Draw(Tint.WithAlpha(0.18f * Opacity), IGraphics::CORNER_ALL, Diameter / 2);
		pTextRender->SetFontPreset(EFontPreset::ICON_FONT);
		pTextRender->TextColor(Tint);
		pTextRender->Text(Icon.Center().x - pTextRender->TextWidth(Font, pIcon) / 2, LabelY, Font, pIcon, -1);
		pTextRender->SetFontPreset(EFontPreset::DEFAULT_FONT);
		pTextRender->TextColor(ReivStyle::TEXT);
		CTextCursor Caption;
		Caption.SetPosition({Body.x + Body.h + 4 * IslandScale, LabelY});
		Caption.m_FontSize = Font;
		Caption.m_LineWidth = std::max(1.0f, Body.w - Body.h - 11 * IslandScale);
		Caption.m_MaxLines = 1;
		Caption.m_Flags = TEXTFLAG_RENDER | TEXTFLAG_ELLIPSIS_AT_END;
		pTextRender->TextEx(&Caption, pText);
		pTextRender->TextColor(pTextRender->DefaultTextColor());
	}

	// Store both endpoints in HUD units, including the horizontal offset from the race timer.
	inline CUIRect Rest, Expanded;
	inline float Fraction = 0.0f;
	inline float From = 0.0f;
	inline void Begin() { From = Fraction; }

	inline void Draw(float Amount, float Scale)
	{
		Fraction = Amount;
		const auto At = [&](float A, float B) { return mix(A, B, Amount) * Scale; };
		const CUIRect Rect{At(Rest.x, Expanded.x), At(Rest.y, Expanded.y), At(Rest.w, Expanded.w), At(Rest.h, Expanded.h)};
		const float Radius = At(ReivStyle::Bay::IslandRadius(Rest), ReivStyle::Bay::Medium * 0.5f);
		const float Split = std::clamp((Amount - 0.55f) / 0.45f, 0.0f, 1.0f);
		if(Split <= 0 || Rect.h < 30 * Scale)
			ReivStyle::Bay::Panel(Rect, 1, Radius);
		else
		{
			CUIRect Top, Bottom;
			Rect.HSplitTop(19 * Scale, &Top, &Bottom);
			Bottom.HSplitTop(2.5f * Scale * Split, nullptr, &Bottom);
			ReivStyle::Bay::Panel(Top, 1, Radius);
			ReivStyle::Bay::Panel(Bottom, 1, Radius);
		}
	}
}
#endif
