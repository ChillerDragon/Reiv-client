/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "ui_rect.h"

#include "reiv_bay.h"

#include <engine/graphics.h>
#include <engine/shared/config.h>

#include <array>

IGraphics *CUIRect::ms_pGraphics = nullptr;

void CUIRect::HSplitMid(CUIRect *pTop, CUIRect *pBottom, float Spacing) const
{
	CUIRect r = *this;
	const float Cut = r.h / 2;
	const float HalfSpacing = Spacing / 2;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = Cut - HalfSpacing;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + Cut + HalfSpacing;
		pBottom->w = r.w;
		pBottom->h = Cut - HalfSpacing;
	}
}

void CUIRect::HSplitTop(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	CUIRect r = *this;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = Cut;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + Cut;
		pBottom->w = r.w;
		pBottom->h = r.h - Cut;
	}
}

void CUIRect::HSplitBottom(float Cut, CUIRect *pTop, CUIRect *pBottom) const
{
	CUIRect r = *this;

	if(pTop)
	{
		pTop->x = r.x;
		pTop->y = r.y;
		pTop->w = r.w;
		pTop->h = r.h - Cut;
	}

	if(pBottom)
	{
		pBottom->x = r.x;
		pBottom->y = r.y + r.h - Cut;
		pBottom->w = r.w;
		pBottom->h = Cut;
	}
}

void CUIRect::VSplitMid(CUIRect *pLeft, CUIRect *pRight, float Spacing) const
{
	CUIRect r = *this;
	const float Cut = r.w / 2;
	const float HalfSpacing = Spacing / 2;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = Cut - HalfSpacing;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + Cut + HalfSpacing;
		pRight->y = r.y;
		pRight->w = Cut - HalfSpacing;
		pRight->h = r.h;
	}
}

void CUIRect::VSplitLeft(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	CUIRect r = *this;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = Cut;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + Cut;
		pRight->y = r.y;
		pRight->w = r.w - Cut;
		pRight->h = r.h;
	}
}

void CUIRect::VSplitRight(float Cut, CUIRect *pLeft, CUIRect *pRight) const
{
	CUIRect r = *this;

	if(pLeft)
	{
		pLeft->x = r.x;
		pLeft->y = r.y;
		pLeft->w = r.w - Cut;
		pLeft->h = r.h;
	}

	if(pRight)
	{
		pRight->x = r.x + r.w - Cut;
		pRight->y = r.y;
		pRight->w = Cut;
		pRight->h = r.h;
	}
}

void CUIRect::Margin(vec2 Cut, CUIRect *pOtherRect) const
{
	CUIRect r = *this;

	pOtherRect->x = r.x + Cut.x;
	pOtherRect->y = r.y + Cut.y;
	pOtherRect->w = r.w - 2 * Cut.x;
	pOtherRect->h = r.h - 2 * Cut.y;
}

void CUIRect::Margin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, Cut), pOtherRect);
}

void CUIRect::VMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(Cut, 0.0f), pOtherRect);
}

void CUIRect::HMargin(float Cut, CUIRect *pOtherRect) const
{
	Margin(vec2(0.0f, Cut), pOtherRect);
}

bool CUIRect::Inside(vec2 Point) const
{
	return Point.x >= x && Point.x < x + w && Point.y >= y && Point.y < y + h;
}

// A quartic Bezier with zero curvature where each straight edge ends.
// The fill and the one-pixel alpha fringe use the very same contour.
static void DrawContinuous(IGraphics *pGraphics, const CUIRect &Rect, float Radius, int Corners, ColorRGBA Left, ColorRGBA Right, ColorRGBA LowerLeft, ColorRGBA LowerRight, bool Gradient, float Blur = 0.0f)
{
	constexpr int Steps = 12;
	static const auto s_aPoints = [] {
		std::array<vec2, Steps + 1> aPoints;
		for(int i = 0; i <= Steps; ++i)
		{
			const float t = i / static_cast<float>(Steps);
			const float u = 1.0f - t;
			aPoints[i] = vec2(1 - ReivStyle::CornerDistance(t), 1 - ReivStyle::CornerDistance(u));
		}
		return aPoints;
	}();
	const float R = std::min(Radius * 1.35f, std::min(Rect.w, Rect.h) * 0.5f);
	const float Half = std::min(R * 0.5f, 0.6f * pGraphics->GetScreen().Size().y / std::max(1, pGraphics->ScreenHeight()));
	const vec2 Center = Rect.Center();
	const vec2 Offset(Rect.w * 0.5f - R, Rect.h * 0.5f - R);
	const auto Tint = [&](vec2 Pos) {
		const float T = std::clamp((Pos.x - Rect.x) / Rect.w, 0.0f, 1.0f);
		const float V = std::clamp((Pos.y - Rect.y) / Rect.h, 0.0f, 1.0f);
		const auto Channel = [&](float A, float B, float C, float D) { return mix(mix(A, B, T), mix(C, D, T), V); };
		return ColorRGBA(Channel(Left.r, Right.r, LowerLeft.r, LowerRight.r), Channel(Left.g, Right.g, LowerLeft.g, LowerRight.g),
			Channel(Left.b, Right.b, LowerLeft.b, LowerRight.b), Channel(Left.a, Right.a, LowerLeft.a, LowerRight.a));
	};
	constexpr int aMasks[] = {IGraphics::CORNER_BR, IGraphics::CORNER_BL, IGraphics::CORNER_TL, IGraphics::CORNER_TR};
	constexpr int Count = 4 * (Steps + 1);
	IGraphics::CFreeformItem aFill[Count], aFringe[Count];
	vec2 Inner = Center + vec2(Offset.x + R - Half, -Offset.y);
	vec2 Outer = Center + vec2(Offset.x + R + Half, -Offset.y);
	if(!(Corners & IGraphics::CORNER_TR))
		Inner = Outer = vec2(Rect.x + Rect.w, Rect.y);
	std::array<vec2, Count> aContour;
	pGraphics->TextureClear();
	pGraphics->QuadsBegin();
	for(int i = 0; i < Count; ++i)
	{
		const int Corner = i / (Steps + 1);
		const int Step = i % (Steps + 1);
		const vec2 Sign(Corner == 1 || Corner == 2 ? -1.0f : 1.0f, Corner >= 2 ? -1.0f : 1.0f);
		const vec2 Point = s_aPoints[Corner % 2 ? Steps - Step : Step] * Sign;
		const vec2 Arc = Center + Offset * Sign;
		const bool Rounded = (Corners & aMasks[Corner]) != 0;
		const vec2 NextInner = Rounded ? Arc + Point * (R - Half) : Arc + Sign * R;
		const vec2 NextOuter = Rounded ? Arc + Point * (R + Half) : NextInner;
		if(Blur > 0.0f)
			aContour[i] = Arc + Point * R;
		aFill[i] = IGraphics::CFreeformItem(Inner, NextInner, Center, Center);
		aFringe[i] = IGraphics::CFreeformItem(Inner, NextInner, Outer, NextOuter);
		if(Gradient)
		{
			const ColorRGBA A = Tint(Inner), B = Tint(NextInner), C = Tint(Center);
			pGraphics->SetColor4(A, B, C, C);
			pGraphics->QuadsDrawFreeform(&aFill[i], 1);
			pGraphics->SetColor4(A, B, A.WithAlpha(0), B.WithAlpha(0));
			pGraphics->QuadsDrawFreeform(&aFringe[i], 1);
		}
		Inner = NextInner;
		Outer = NextOuter;
	}
	if(Blur > 0.0f)
	{
		// Gaussian edge spread sampled along the outward normals. Adjacent
		// bands share vertices and never stack translucent silhouettes.
		std::array<vec2, Count> aNormals;
		for(int i = 0; i < Count; ++i)
		{
			const vec2 Tangent = aContour[(i + 1) % Count] - aContour[(i + Count - 1) % Count];
			aNormals[i] = normalize(vec2(Tangent.y, -Tangent.x));
		}
		constexpr int Bands = 12;
		const auto Shade = [&](float D) { return Left.WithAlpha(Left.a * 0.5f * std::erfc(D * 0.707107f)); };
		for(int Band = 0; Band < Bands; ++Band)
		{
			const float A = -1.0f + Band * (4.0f / Bands);
			const float B = -1.0f + (Band + 1) * (4.0f / Bands);
			for(int i = 0; i < Count; ++i)
			{
				const int j = (i + 1) % Count;
				const vec2 N = aNormals[i] * Blur, M = aNormals[j] * Blur;
				aFringe[i] = IGraphics::CFreeformItem(aContour[i] + N * A, aContour[j] + M * A,
					aContour[i] + N * B, aContour[j] + M * B);
				if(Band == 0)
					aFill[i] = IGraphics::CFreeformItem(aContour[i] + N * A, aContour[j] + M * A, Center, Center);
			}
			if(Band == 0)
			{
				pGraphics->SetColor(Shade(A));
				pGraphics->QuadsDrawFreeform(aFill, Count);
			}
			pGraphics->SetColor4(Shade(A), Shade(A), Shade(B), Shade(B));
			pGraphics->QuadsDrawFreeform(aFringe, Count);
		}
	}
	else if(!Gradient)
	{
		pGraphics->SetColor(Left);
		pGraphics->QuadsDrawFreeform(aFill, Count);
		pGraphics->SetColor4(Left, Left, Left.WithAlpha(0), Left.WithAlpha(0));
		pGraphics->QuadsDrawFreeform(aFringe, Count);
	}
	pGraphics->QuadsEnd();
}

void ReivStyle::Bay::SoftShadow(IGraphics *pGraphics, const CUIRect &Rect, float Radius, float Opacity)
{
	if(Opacity <= 0 || Rect.w <= 0 || Rect.h <= 0)
		return;
	CUIRect Bounds = Rect;
	Bounds.y += 4.0f;
	const ColorRGBA Shade(0.0f, 0.015f, 0.04f, 0.42f * Opacity);
	DrawContinuous(pGraphics, Bounds, Radius, IGraphics::CORNER_ALL, Shade, Shade, Shade, Shade, false, 6.0f);
}

void CUIRect::Draw(ColorRGBA Color, int Corners, float Rounding) const
{
	// Snap thin separators to one physical scanline, including during scrolling.
	if(g_Config.m_ClReivMenus && Corners == IGraphics::CORNER_NONE && h > 0.0f && h <= 0.75f && w > 8.0f)
	{
		const float Step = ms_pGraphics->GetScreen().Size().y / std::max(1, ms_pGraphics->ScreenHeight());
		if(Step > 0.0f)
		{
			ms_pGraphics->DrawRect(x, std::round(y / Step) * Step, w, Step, Color, Corners, 0.0f);
			return;
		}
	}
	// Feather solid UI shapes within the same batch. Match the eight segments
	// per quadrant used by GetRoundedRect, independently of the MSAA setting.
	if(!g_Config.m_ClReivMenus || Corners == IGraphics::CORNER_NONE || Rounding <= 0.0f || w <= 0 || h <= 0)
	{
		ms_pGraphics->DrawRect(x, y, w, h, Color, Corners, Rounding);
		return;
	}
	// A full half-height radius explicitly requests a pill (or a circle).
	if(Corners != IGraphics::CORNER_ALL || Rounding * 2.0f < std::min(w, h))
		return DrawContinuous(ms_pGraphics, *this, Rounding, Corners, Color, Color, Color, Color, false);
	const float Radius = std::min(Rounding, std::min(w, h) * 0.5f);
	const float Pixel = ms_pGraphics->GetScreen().Size().y / std::max(1, ms_pGraphics->ScreenHeight());
	const float Half = std::min(Pixel * 0.6f, Radius * 0.8f);
	static const auto s_aNormals = [] {
		std::array<vec2, 32> aNormals;
		for(int i = 0; i < 32; ++i)
			aNormals[i] = direction(i * pi / 16.0f);
		return aNormals;
	}();
	const vec2 aCenters[] = {{x + w - Radius, y + h - Radius}, {x + Radius, y + h - Radius},
		{x + Radius, y + Radius}, {x + w - Radius, y + Radius}};
	IGraphics::CFreeformItem aEdges[36];
	vec2 Inner = aCenters[3] + vec2(Radius - Half, 0);
	vec2 Outer = aCenters[3] + vec2(Radius + Half, 0);
	for(int Corner = 0; Corner < 4; ++Corner)
	{
		for(int Step = 0; Step <= 8; ++Step)
		{
			const vec2 Normal = s_aNormals[(Corner * 8 + Step) % 32];
			const vec2 NextInner = aCenters[Corner] + Normal * (Radius - Half);
			const vec2 NextOuter = aCenters[Corner] + Normal * (Radius + Half);
			aEdges[Corner * 9 + Step] = IGraphics::CFreeformItem(Inner, NextInner, Outer, NextOuter);
			Inner = NextInner;
			Outer = NextOuter;
		}
	}
	ms_pGraphics->TextureClear();
	ms_pGraphics->QuadsBegin();
	ms_pGraphics->SetColor(Color);
	ms_pGraphics->DrawRectExt(x + Half, y + Half, w - 2 * Half, h - 2 * Half, Radius - Half, Corners);
	ms_pGraphics->SetColor4(Color, Color, Color.WithAlpha(0), Color.WithAlpha(0));
	ms_pGraphics->QuadsDrawFreeform(aEdges, std::size(aEdges));
	ms_pGraphics->QuadsEnd();
}

void CUIRect::Draw4(ColorRGBA ColorTopLeft, ColorRGBA ColorTopRight, ColorRGBA ColorBottomLeft, ColorRGBA ColorBottomRight, int Corners, float Rounding) const
{
	if(g_Config.m_ClReivMenus && Corners != IGraphics::CORNER_NONE && Rounding > 0 && w > 0 && h > 0)
		return DrawContinuous(ms_pGraphics, *this, Rounding, Corners, ColorTopLeft, ColorTopRight, ColorBottomLeft, ColorBottomRight, true);
	ms_pGraphics->DrawRect4(x, y, w, h, ColorTopLeft, ColorTopRight, ColorBottomLeft, ColorBottomRight, Corners, Rounding);
}

void CUIRect::DrawOutline(ColorRGBA Color) const
{
	const IGraphics::CLineItem aArray[] = {
		IGraphics::CLineItem(x, y, x + w, y),
		IGraphics::CLineItem(x + w, y, x + w, y + h),
		IGraphics::CLineItem(x + w, y + h, x, y + h),
		IGraphics::CLineItem(x, y + h, x, y)};
	ms_pGraphics->TextureClear();
	ms_pGraphics->LinesBegin();
	ms_pGraphics->SetColor(Color);
	ms_pGraphics->LinesDraw(aArray, std::size(aArray));
	ms_pGraphics->LinesEnd();
}
