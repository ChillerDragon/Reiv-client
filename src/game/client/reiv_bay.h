#ifndef GAME_CLIENT_REIV_BAY_H
#define GAME_CLIENT_REIV_BAY_H

#include <game/client/reiv_style.h>
#include <game/client/ui.h>

namespace ReivStyle::Bay
{
	// Design grid at 900 px, mapped to the client's 600-unit canvas.
	void SoftShadow(IGraphics *pGraphics, const CUIRect &Rect, float Radius, float Opacity);

	inline constexpr float Unit = 600.0f / 900.0f;
	inline constexpr float Small = 8 * Unit;
	inline constexpr float Medium = 16 * Unit;
	inline constexpr float Large = 24 * Unit;
	inline constexpr ColorRGBA Ink(0x081D2C);
	inline constexpr ColorRGBA Accent(0x79EAD9);
	inline constexpr ColorRGBA Surface(0x161A21);

	inline float RailWidth(float Width)
	{
		return std::min(192.0f, Width * 0.28f);
	}

	inline float IslandRadius(const CUIRect &Body)
	{
		return std::min(Body.w, Body.h) * 0.5f * (g_Config.m_ClIslandRadius / 16.0f);
	}

	inline void Island(IGraphics *pGraphics, const CUIRect &Body, float Radius, float Opacity, bool Minimal,
		ColorRGBA Start = ColorRGBA(0x65BAFF), ColorRGBA Middle = Surface, ColorRGBA End = Accent)
	{
		if(!g_Config.m_ClReivMenus)
			return DrawIslandSurface(pGraphics, Body, Radius, Opacity, Minimal, Start, Middle, End);
		if(Body.w <= 0 || Body.h <= 0 || Opacity <= 0)
			return;
		const float Edge = std::min(Body.h * 0.1f, pGraphics->GetScreen().Size().y / std::max(1, pGraphics->ScreenHeight()));
		const auto Tint = [&](ColorRGBA Color) {
			return MixColor(Surface, Color, Minimal ? 0.0f : 0.16f).WithAlpha(Opacity);
		};
		Body.Draw(TEXT.WithAlpha(0.16f * Opacity), IGraphics::CORNER_ALL, Radius);
		CUIRect Fill;
		Body.Margin(Edge, &Fill);
		const float R = std::max(0.0f, Radius - Edge);
		Fill.Draw(Tint(Middle), IGraphics::CORNER_ALL, R);
		if(!Minimal)
		{
			const auto Glow = MixColor(Start, End, 0.5f);
			Fill.Draw(Glow.WithAlpha(0.08f * Opacity), IGraphics::CORNER_ALL, R);
		}
	}

	enum class ERole
	{
		Navigation,
		Primary,
		Selected,
		Segment,
		Card
	};

	inline void Panel(const CUIRect &Rect, float Opacity, float Radius = Large)
	{
		Rect.Draw(TEXT.WithAlpha(0.11f * Opacity), IGraphics::CORNER_ALL, Radius);
		CUIRect Inner;
		Rect.Margin(0.65f, &Inner);
		Inner.Draw(Surface.WithAlpha(0.94f * Opacity), IGraphics::CORNER_ALL, Radius - 0.65f);
	}

	inline bool Filled(ERole Role)
	{
		return Role == ERole::Primary;
	}

	// The hit box never moves. Compound actions may handle input separately.
	inline CUIRect Face(CUi *pUi, IGraphics *pGraphics, const void *pId, const CUIRect &Hit, ERole Role, bool Backdrop = false, float ExtraHover = 0.0f)
	{
		const float Hover = Backdrop ? 0.0f : std::max(pUi->ButtonHover(pId), ExtraHover);
		const float Opacity = pUi->m_DrawOpacity;
		const CUIRect Rect = Backdrop ? Hit : pUi->AnimatedButton(pId, Hit);
		if(Filled(Role))
		{
			const float Alpha = Opacity * (0.94f + 0.06f * Hover);
			const ColorRGBA Left = ColorRGBA(0x66BFFF).WithAlpha(Alpha);
			const ColorRGBA Right = ColorRGBA(0x82F0CE).WithAlpha(Alpha);
			SoftShadow(pGraphics, Rect, Large, Opacity);
			Rect.Draw4(Left, Right, Left, Right, IGraphics::CORNER_ALL, Large);
		}
		else if(Role == ERole::Selected)
		{
			Rect.Draw(ColorRGBA(0x29404F).WithAlpha(Opacity), IGraphics::CORNER_ALL, Small);
		}
		else if(Role == ERole::Card)
			Panel(Rect, Opacity, Medium);
		else if(Hover > 0.0f || Role == ERole::Segment)
			Rect.Draw(TEXT.WithAlpha(((Role == ERole::Segment ? 0.06f : 0.0f) + 0.14f * Hover) * Opacity), IGraphics::CORNER_ALL, Small);
		return Rect;
	}

	// Full-width settings rows share a single baseline and divider.
	inline CUIRect SettingRow(CUIRect &List, float Height = 42.0f)
	{
		CUIRect Row;
		List.HSplitTop(Height, &Row, &List);
		CUIRect Rule{Row.x, Row.y, Row.w, 0.7f};
		Rule.Draw(TEXT.WithAlpha(0.11f), IGraphics::CORNER_NONE, 0.0f);
		Row.VMargin(Small, &Row);
		return Row;
	}

	inline CUIRect ControlRow(CUIRect &List, float Height = 24.0f)
	{
		CUIRect Row = SettingRow(List);
		Row.HMargin((Row.h - Height) * 0.5f, &Row);
		return Row;
	}

	inline void Heading(CUi *pUi, CUIRect &List, const char *pText)
	{
		CUIRect Row;
		List.HSplitTop(52.0f, &Row, &List);
		Row.HSplitTop(10.0f, nullptr, &Row);
		Row.VMargin(Small, &Row);
		SLabelProperties Style;
		Style.SetColor(Accent);
		pUi->DoLabel(&Row, pText, 18.0f, TEXTALIGN_ML, Style);
	}

	// Size by translated text, leaving a gap between independent hit targets.
	template<size_t N>
	inline int Tabs(CUi *pUi, CUIRect &List, CButtonContainer (&aIds)[N], const char *const (&apLabels)[N], int Selected)
	{
		CUIRect Bar;
		List.HSplitTop(32.0f, &Bar, &List);
		List.HSplitTop(Small, nullptr, &List);
		float Width = 0;
		float aWidths[N];
		for(size_t i = 0; i < N; ++i)
		{
			aWidths[i] = pUi->TextRender()->TextWidth(13.0f, apLabels[i]);
			Width += aWidths[i];
		}
		const float Gap = Small;
		const float Scale = std::min(1.0f, (Bar.w - (N - 1) * Gap - N * 12.0f) / std::max(Width, 1.0f));
		const float Padding = (Bar.w - (N - 1) * Gap - Width * Scale) / N;
		int Result = Selected;
		for(size_t i = 0; i < N; ++i)
		{
			CUIRect Hit;
			Bar.VSplitLeft(aWidths[i] * Scale + Padding, &Hit, &Bar);
			Bar.VSplitLeft(Gap, nullptr, &Bar);
			const bool Active = Selected == static_cast<int>(i);
			const float Hover = pUi->ButtonHover(&aIds[i]);
			CUIRect FaceRect = Hit;
			FaceRect.Margin(pUi->ButtonDepression(&aIds[i]), &FaceRect);
			FaceRect.Draw(Active ? ColorRGBA(0x29404F) : TEXT.WithAlpha(0.045f + 0.09f * Hover), IGraphics::CORNER_ALL, Small);
			SLabelProperties Style;
			Style.SetColor(Active ? Accent : TEXT);
			pUi->DoLabel(&FaceRect, apLabels[i], 13.0f * Scale, TEXTALIGN_MC, Style);
			if(pUi->DoButtonLogic(&aIds[i], Active, &Hit, BUTTONFLAG_LEFT))
				Result = static_cast<int>(i);
		}
		return Result;
	}

	inline bool Button(CUi *pUi, IGraphics *pGraphics, CButtonContainer *pId, const CUIRect &Hit, const char *pLabel, ERole Role, const char *pIcon = nullptr)
	{
		CUIRect Text = Face(pUi, pGraphics, pId, Hit, Role);
		Text.VMargin(Small, &Text);
		SLabelProperties Props;
		Props.SetColor((Filled(Role) ? Ink : TEXT).WithAlpha(pUi->m_DrawOpacity));
		if(pIcon)
		{
			CUIRect Icon;
			Text.VSplitLeft(26.0f, &Icon, &Text);
			SLabelProperties Symbol;
			Symbol.SetColor((Filled(Role) ? Ink : Accent).WithAlpha(pUi->m_DrawOpacity));
			pUi->TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			pUi->DoLabel(&Icon, pIcon, 13.0f, TEXTALIGN_MC, Symbol);
			pUi->TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Text.VSplitLeft(Small, nullptr, &Text);
		}
		Props.m_MaxWidth = Text.w;
		Props.m_EllipsisAtEnd = true;
		pUi->DoLabel(&Text, pLabel, std::min(13.0f, Text.h * 0.54f), pIcon ? TEXTALIGN_ML : TEXTALIGN_MC, Props);
		return pUi->DoButtonLogic(pId, Role == ERole::Selected, &Hit, BUTTONFLAG_LEFT);
	}
}

#endif
