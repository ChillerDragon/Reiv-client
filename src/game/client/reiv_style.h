// Общие цвета, тени, панели и градиенты интерфейса Reiv.

#ifndef GAME_CLIENT_REIV_STYLE_H
#define GAME_CLIENT_REIV_STYLE_H

#include <base/color.h>
#include <base/str.h>
#include <base/time.h>
#include <base/vmath.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/ui_rect.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace ReivStyle
{
	inline constexpr ColorRGBA SURFACE(19 / 255.0f, 19 / 255.0f, 23 / 255.0f);
	inline constexpr ColorRGBA SURFACE_EDGE(0x25252D);
	inline constexpr ColorRGBA SURFACE_LIGHT(0x1F1F26);
	inline constexpr float SURFACE_ALPHA = 0.70f;
	inline constexpr ColorRGBA TEXT(241 / 255.0f, 245 / 255.0f, 249 / 255.0f);
	inline constexpr ColorRGBA MUTED(156 / 255.0f, 163 / 255.0f, 175 / 255.0f);
	inline constexpr ColorRGBA VIOLET(0.30f, 0.70f, 0.96f);
	inline constexpr ColorRGBA SELECTION(0x167F9C);
	inline constexpr ColorRGBA HOVER(0x19445E);
	inline constexpr ColorRGBA CONTROL(0x57BDE8);
	inline constexpr ColorRGBA BLUE(84 / 255.0f, 156 / 255.0f, 1.0f);
	inline constexpr ColorRGBA MINT(50 / 255.0f, 230 / 255.0f, 208 / 255.0f);
	inline constexpr float RADIUS = 6.0f;
	inline constexpr float PANEL_RADIUS = 11.0f;
	inline constexpr float GAP = 8.0f;

	// IDs 0–7 are weather shapes and 8 is an energy impact. Match prim.vert.
	inline void SetParticleMaterial(IGraphics *pGraphics, int Style)
	{
		const float U = -480.0f + static_cast<float>(Style) * 8.0f;
		pGraphics->QuadsSetSubset(U - 0.49f, -50.49f, U + 0.49f, -49.51f);
	}

	inline float WinterVariation(int Index, int Seed)
	{
		const unsigned Value = (static_cast<unsigned>(Index) + 1u) * 747796405u + (static_cast<unsigned>(Seed) + 1u) * 2891336453u;
		const unsigned Mixed = ((Value >> ((Value >> 28u) + 4u)) ^ Value) * 277803737u;
		return static_cast<float>((Mixed ^ (Mixed >> 22u)) & 65535u) / 65535.0f;
	}

	inline void DrawIslandSnow(IGraphics *pGraphics, const CUIRect &Body, float Radius, float Scale, float Opacity,
		int64_t Now, IGraphics::CTextureHandle Snowflake, int Seed = 0, bool SnowCap = true)
	{
		if(Body.w < 12.0f * Scale || Body.h < 8.0f * Scale || Opacity <= 0.01f)
			return;
		const bool Procedural = pGraphics->IsConfigModernAPI();
		if(Procedural)
			pGraphics->TextureClear();
		else if(Snowflake.IsValid())
			pGraphics->TextureSet(Snowflake);
		else
			return;

		pGraphics->QuadsBegin();
		if(Procedural)
			SetParticleMaterial(pGraphics, 1);
		// Sample independent spawn windows per particle. The animation depends on
		// elapsed time, so rendering extra frames does not change any trajectories.
		static const int64_t Start = Now;
		const double Seconds = static_cast<double>(Now - Start) / time_freq();
		const int SessionSeed = static_cast<int>(Start & 0xffff);
		constexpr int Count = 17;
		for(int Index = 0; Index < Count; ++Index)
		{
			const int Stream = Seed * Count + Index;
			const float Window = (SnowCap ? 16.0f : 47.0f) *
					     mix(0.72f, 1.30f, WinterVariation(Stream, SessionSeed));
			const double Clock = Seconds + Window * WinterVariation(Stream, SessionSeed + 1);
			const int Cycle = static_cast<int>(Clock / Window);
			const float TimeInWindow = static_cast<float>(Clock - Cycle * Window);
			const int EventSeed = Cycle * 13 + SessionSeed;
			const auto Sample = [&](int Channel) { return WinterVariation(Stream, EventSeed + Channel); };
			const float Delay = Window * mix(0.01f, 0.24f, Sample(2));
			const float Duration = Window * mix(0.54f, 0.74f, Sample(3));
			const float Age = (TimeInWindow - Delay) / Duration;
			if(Age <= 0.0f || Age >= 1.0f)
				continue;
			const float FlakeScale = SnowCap ? Scale : Scale * 2.0f;
			const float Size = std::min(Body.h * 0.34f, FlakeScale * mix(3.3f, 7.65f, Sample(4)));
			const float Inset = Size * 0.74f;
			const float Y = mix(Inset, Body.h - Inset, Age);
			const float EffectiveRadius = std::max(0.0f, Radius - Inset);
			const float ArcY = std::max(0.0f, Radius - std::min(Y, Body.h - Y));
			const float ArcX = Radius - std::sqrt(std::max(0.0f, EffectiveRadius * EffectiveRadius - ArcY * ArcY));
			const float Side = std::max(Inset, ArcX);
			const float Drift = mix(-0.07f, 0.07f, Sample(6));
			const float X = mix(0.015f, 0.985f, Sample(5)) + Drift * Age +
					0.025f * std::sin(Age * 6.2831853f + Sample(7) * 6.2831853f);
			const float Fade = std::clamp(std::min(Age * 7.0f, (1.0f - Age) * 8.0f), 0.0f, 1.0f);
			pGraphics->SetColor(ColorRGBA(0.88f, 0.96f, 1.0f, Opacity * Fade * mix(0.20f, 0.44f, Sample(8))));
			pGraphics->QuadsSetRotation(Sample(9) * 6.2831853f + Age * mix(-2.5f, 2.5f, Sample(10)));
			IGraphics::CQuadItem Flake(Body.x + mix(Side, Body.w - Side, std::clamp(X, 0.0f, 1.0f)), Body.y + Y, Size, Size);
			pGraphics->QuadsDraw(&Flake, 1);
		}
		pGraphics->QuadsEnd();
		pGraphics->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
		pGraphics->QuadsSetRotation(0.0f);
		pGraphics->TextureClear();

		if(!SnowCap)
			return;

		// A wind-shaped cap follows the current top edge while the capsule resizes.
		const float Side = std::min(Body.w * 0.08f, std::max(0.16f * Scale, Radius * 0.10f));
		const CUIRect Cap{Body.x + Side, std::max(0.0f, Body.y - 2.8f * Scale), Body.w - 2.0f * Side, 7.0f * Scale};
		pGraphics->QuadsBegin();
		if(Procedural && Body.y >= 2.8f * Scale)
		{
			pGraphics->QuadsSetSubset(-310.99f, 96.01f, -310.01f, 96.99f);
			const int Aspect = round_to_int(std::clamp(Cap.w / Cap.h, 1.0f, 520.0f) * (65535.0f / 520.0f));
			pGraphics->SetColor(ColorRGBA((Aspect >> 8) / 255.0f, (Aspect & 255) / 255.0f, 0.0f, Opacity));
			const IGraphics::CQuadItem Surface(Cap.x, Cap.y, Cap.w, Cap.h);
			pGraphics->QuadsDrawTL(&Surface, 1);
		}
		else
		{
			const auto Profile = [&](float T) {
				const float X = T * Cap.w / Cap.h;
				const float RawEdge = std::clamp(std::min(T, 1.0f - T) * Cap.w / (Cap.h * 0.56f), 0.0f, 1.0f);
				const float Edge = RawEdge * RawEdge * (3.0f - 2.0f * RawEdge);
				const float Top = 0.165f + 0.079f * std::sin(X * 2.18f + 0.8f) + 0.045f * std::sin(X * 0.83f) + 0.021f * std::sin(X * 5.31f);
				const float Bottom = 0.88f + 0.045f * std::sin(X * 1.93f);
				return vec2(Cap.y + mix(0.49f, Top, Edge) * Cap.h, Cap.y + mix(0.49f, Bottom, Edge) * Cap.h);
			};
			const int Segments = std::clamp(round_to_int(Cap.w / (2.5f * Scale)), 12, 256);
			const ColorRGBA Crest(0.98f, 0.99f, 1.0f, Opacity);
			const ColorRGBA Base(0.66f, 0.76f, 0.86f, Opacity);
			for(int Segment = 0; Segment < Segments; ++Segment)
			{
				const float U0 = static_cast<float>(Segment) / Segments, U1 = static_cast<float>(Segment + 1) / Segments;
				const vec2 Left = Profile(U0), Right = Profile(U1);
				const float X0 = Cap.x + U0 * Cap.w, X1 = Cap.x + U1 * Cap.w;
				const float LeftBase = mix(Left.x, Left.y, 0.73f);
				const float RightBase = mix(Right.x, Right.y, 0.73f);
				const IGraphics::CFreeformItem Core(vec2(X0, Left.x), vec2(X1, Right.x), vec2(X0, LeftBase), vec2(X1, RightBase));
				const IGraphics::CFreeformItem Fade(vec2(X0, LeftBase), vec2(X1, RightBase), vec2(X0, Left.y), vec2(X1, Right.y));
				pGraphics->SetColor4(Crest, Crest, Base, Base);
				pGraphics->QuadsDrawFreeform(&Core, 1);
				pGraphics->SetColor4(Base, Base, Base.WithAlpha(0.0f), Base.WithAlpha(0.0f));
				pGraphics->QuadsDrawFreeform(&Fade, 1);
			}
		}
		pGraphics->QuadsEnd();
		pGraphics->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
	}

	inline void DrawWinterTinsel(IGraphics *pGraphics, const CUIRect &Bounds, float Opacity, int Seed)
	{
		if(Bounds.w < 12.0f || Bounds.h < 2.5f || Opacity <= 0.01f)
			return;
		pGraphics->TextureClear();
		if(pGraphics->IsConfigModernAPI())
		{
			const int Aspect = round_to_int(std::clamp(Bounds.w / Bounds.h, 1.0f, 240.0f) * (65535.0f / 240.0f));
			pGraphics->QuadsBegin();
			pGraphics->QuadsSetSubset(-309.99f, 96.01f, -309.01f, 96.99f);
			pGraphics->SetColor(ColorRGBA((Aspect >> 8) / 255.0f, (Aspect & 255) / 255.0f, (Seed & 255) / 255.0f, Opacity));
			const IGraphics::CQuadItem Item(Bounds.x, Bounds.y, Bounds.w, Bounds.h);
			pGraphics->QuadsDrawTL(&Item, 1);
			pGraphics->QuadsEnd();
			pGraphics->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
			return;
		}

		pGraphics->LinesBegin();
		const int Count = std::clamp(round_to_int(Bounds.w * 2.0f), 24, 600);
		for(int Index = 0; Index < Count; ++Index)
		{
			const float U = (Index + 0.5f) / Count;
			const float X = Bounds.x + U * Bounds.w;
			const float Center = Bounds.y + Bounds.h * (0.36f + 0.16f * 4.0f * U * (1.0f - U));
			const float Side = Index % 2 ? 1.0f : -1.0f;
			const float Length = Bounds.h * (0.14f + 0.22f * WinterVariation(Index, Seed));
			const vec2 Tip(std::clamp(X + Side * Length * 0.4f, Bounds.x, Bounds.x + Bounds.w), Center + Side * Length);
			const vec2 Join = mix(vec2(X, Center), Tip, 0.74f);
			pGraphics->SetColor(ColorRGBA(0.08f, 0.25f + 0.17f * WinterVariation(Index, Seed), 0.18f, Opacity * 0.82f));
			const IGraphics::CLineItem Needle(vec2(X, Center), Join);
			pGraphics->LinesDraw(&Needle, 1);
			pGraphics->SetColor(ColorRGBA(0.81f, 0.92f, 0.88f, Opacity * (Index % 4 == 0 ? 0.68f : 0.23f)));
			const IGraphics::CLineItem Frost(Join, Tip);
			pGraphics->LinesDraw(&Frost, 1);
		}
		pGraphics->LinesEnd();
	}

	inline void DrawWinterGarland(IGraphics *pGraphics, const CUIRect &Bounds, float Opacity, float Seconds, int Seed)
	{
		const int Mode = g_Config.m_ClReivGarlandMode;
		if(Mode == 0 || Bounds.w < 16.0f || Bounds.h < 4.0f || Opacity <= 0.01f)
			return;
		const auto CablePoint = [&Bounds](float U) {
			return vec2(Bounds.x + U * Bounds.w, Bounds.y + Bounds.h * (0.22f + 0.44f * 4.0f * U * (1.0f - U)));
		};
		pGraphics->TextureClear();
		pGraphics->LinesBegin();
		pGraphics->SetColor(ColorRGBA(0.35f, 0.29f, 0.20f, Opacity * 0.86f));
		constexpr int Segments = 32;
		IGraphics::CLineItem aWire[Segments];
		for(int Index = 0; Index < Segments; ++Index)
			aWire[Index] = IGraphics::CLineItem(CablePoint(static_cast<float>(Index) / Segments), CablePoint(static_cast<float>(Index + 1) / Segments));
		pGraphics->LinesDraw(aWire, Segments);
		pGraphics->LinesEnd();

		pGraphics->QuadsBegin();
		const bool Procedural = pGraphics->IsConfigModernAPI();
		if(Procedural)
			pGraphics->QuadsSetSubset(-308.99f, 96.01f, -308.01f, 96.99f);
		const int Bulbs = std::clamp(round_to_int(Bounds.w / 10.0f), 4, 50);
		for(int Index = 0; Index < Bulbs; ++Index)
		{
			const float Random = WinterVariation(Index, Seed);
			const float U = (Index + mix(0.34f, 0.66f, Random)) / Bulbs;
			const vec2 Point = CablePoint(U);
			const float Wave = Mode == 2 ? std::sin(U * 15.0f - Seconds * 2.0f) :
						       std::sin(Random * 6.2831853f + Seconds * mix(0.85f, 1.65f, WinterVariation(Index, Seed + 7)));
			const float Intensity = Mode == 3 ? 0.92f : Mode == 2 ? 0.67f + 0.24f * Wave :
										0.86f + 0.12f * Wave;
			const float Size = std::clamp(Bounds.h * mix(0.58f, 0.82f, Random), 5.0f, 15.0f);
			const float Alpha = Opacity * Intensity;
			if(Procedural)
			{
				pGraphics->SetColor(ColorRGBA(1.0f, mix(0.72f, 0.89f, Random), mix(0.40f, 0.60f, Random), Alpha));
				IGraphics::CQuadItem Bulb(Point.x, Point.y + Size * 0.06f, Size, Size);
				pGraphics->QuadsDraw(&Bulb, 1);
			}
			else
			{
				pGraphics->SetColor(ColorRGBA(1.0f, 0.67f, 0.32f, Alpha * 0.14f));
				pGraphics->DrawCircle(Point.x, Point.y, Size * 0.28f, 12);
				pGraphics->SetColor(ColorRGBA(1.0f, 0.89f, 0.67f, Alpha));
				pGraphics->DrawCircle(Point.x, Point.y, Size * 0.10f, 12);
			}
		}
		pGraphics->QuadsEnd();
		pGraphics->QuadsSetSubset(0.0f, 0.0f, 1.0f, 1.0f);
	}

	inline void DrawShadow(const CUIRect &Rect, float Radius, float Opacity = 1.0f, int Corners = IGraphics::CORNER_ALL);

	struct SSurfaceStyle
	{
		ColorRGBA m_Fill = SURFACE;
		float m_Alpha = 0.78f;
		float m_Radius = PANEL_RADIUS;
		float m_ShadowOpacity = 1.0f;
		ColorRGBA m_Highlight = TEXT;
		float m_HighlightAlpha = 0.11f;
		float m_HighlightInset = 0.75f;
	};

	inline void DrawSurface(const CUIRect &Rect, const SSurfaceStyle &Style = {})
	{
		DrawShadow(Rect, Style.m_Radius, Style.m_ShadowOpacity);
		Rect.Draw(Style.m_Highlight.WithAlpha(Style.m_HighlightAlpha), IGraphics::CORNER_ALL, Style.m_Radius);
		CUIRect Inner;
		Rect.Margin(Style.m_HighlightInset, &Inner);
		Inner.Draw(Style.m_Fill.WithAlpha(Style.m_Alpha * 0.90f), IGraphics::CORNER_ALL,
			std::max(0.0f, Style.m_Radius - Style.m_HighlightInset));
	}

	inline void DrawElement(const CUIRect &Rect, bool Active = false, float Hover = 0.0f,
		float Radius = RADIUS, ColorRGBA Fill = SURFACE, float Alpha = 0.68f,
		ColorRGBA Highlight = TEXT, float HighlightAlpha = 0.11f, int Corners = IGraphics::CORNER_ALL)
	{
		CUIRect Shadow = Rect;
		Shadow.h += 2.0f;
		const ColorRGBA Tint = Active ? SELECTION : HOVER;
		const float Strength = Active ? 0.24f : Hover * 0.20f;
		Shadow.Draw(ColorRGBA(Tint.r * Strength, Tint.g * Strength, Tint.b * Strength, 0.32f), Corners, Radius);
		Rect.Draw(Highlight.WithAlpha(HighlightAlpha * (0.65f + 0.35f * Hover)), Corners, Radius);
		CUIRect Inner;
		Rect.Margin(0.75f, &Inner);
		const ColorRGBA Base = Fill.WithAlpha(Alpha * 0.90f);
		const ColorRGBA HoverFill(mix(Base.r, HOVER.r, Hover), mix(Base.g, HOVER.g, Hover), mix(Base.b, HOVER.b, Hover), mix(Base.a, 1.0f, Hover));
		Inner.Draw(Active ? SELECTION : HoverFill, Corners,
			std::max(0.0f, Radius - 0.75f));
	}

	inline vec2 LookAt(vec2 Center, vec2 Cursor)
	{
		const vec2 Delta = Cursor - Center;
		return length(Delta) > 0.01f ? normalize(Delta) : vec2(1.0f, 0.0f);
	}

	inline void DrawShadow(const CUIRect &Rect, float Radius, float Opacity, int Corners)
	{
		CUIRect Shadow = Rect;
		Shadow.h += 2.0f;
		Shadow.Draw(ColorRGBA(0, 0, 0, 0.25f * Opacity), Corners, Radius);
	}

	inline void DrawPanel(const CUIRect &Rect, float Alpha = SURFACE_ALPHA, float Radius = PANEL_RADIUS, float Opacity = 1.0f)
	{
		Rect.Draw(ColorRGBA(0.62f, 0.66f, 0.80f, 0.11f * Opacity), IGraphics::CORNER_ALL, Radius);
		CUIRect Inner;
		Rect.Margin(0.75f, &Inner);
		Inner.Draw(SURFACE.WithAlpha(Alpha * Opacity * 0.90f), IGraphics::CORNER_ALL, std::max(0.0f, Radius - 0.75f));
	}

	inline void DrawProfilePanel(const CUIRect &Rect, float Alpha = 0.78f, float Radius = PANEL_RADIUS, float Opacity = 1.0f)
	{
		DrawShadow(Rect, Radius, Opacity);
		DrawPanel(Rect, Alpha, Radius, Opacity);
	}

	inline void DrawProfileButton(const CUIRect &Rect, bool Active, float Hover, float Radius = RADIUS, float Opacity = 1.0f, int Corners = IGraphics::CORNER_ALL)
	{
		DrawElement(Rect, Active, Hover, Radius, SURFACE, (Active ? 0.26f : 0.68f) * Opacity, TEXT, 0.10f, Corners);
	}

	inline CUIRect DrawButtonBase(const CUIRect &Rect, float Depression, ColorRGBA Edge, float Radius, int Corners = IGraphics::CORNER_ALL)
	{
		const float Depth = std::clamp(Rect.h * 0.10f, 0.0f, 2.0f);
		CUIRect Face = Rect;
		Face.y += Depth * Depression;
		if(Depression < 0.999f)
		{
			CUIRect Base = Face;
			Base.h += Depth * (1.0f - Depression);
			Base.Draw(Edge, Corners, Radius);
		}
		return Face;
	}

	inline CUIRect DrawRaisedButton(const CUIRect &Rect, bool Selected, float Hover, float Depression, float Radius, float Opacity, int Corners = IGraphics::CORNER_ALL)
	{
		const ColorRGBA Base = Selected ? ColorRGBA(0x29404F) : ColorRGBA(0x303640);
		const ColorRGBA Color(mix(Base.r, 0.24f, Hover), mix(Base.g, 0.32f, Hover), mix(Base.b, 0.38f, Hover), Opacity);
		CUIRect Face;
		Rect.Margin(std::min(Rect.h * 0.08f, 1.25f) * Depression, &Face);
		Face.Draw(Color, Corners, std::min(16.0f / 3.0f, Face.h * 0.5f));
		return Face;
	}

	inline void DrawRaisedSurface(IGraphics *pGraphics, const CUIRect &Rect, ColorRGBA Fill, float Radius)
	{
		if(Rect.w <= 0.0f || Rect.h <= 0.0f)
			return;
		DrawShadow(Rect, Radius);
		const ColorRGBA Top(mix(Fill.r, 0.28f, 0.17f), mix(Fill.g, 0.29f, 0.17f),
			mix(Fill.b, 0.35f, 0.17f), Fill.a * 0.90f);
		const ColorRGBA Bottom(Fill.r * 0.77f, Fill.g * 0.77f, Fill.b * 0.83f, Fill.a * 0.90f);
		pGraphics->TextureClear();
		pGraphics->DrawRect4(Rect.x, Rect.y, Rect.w, Rect.h, Top, Top, Bottom, Bottom, IGraphics::CORNER_ALL, Radius);
	}

	inline void DrawRaisedPanel(IGraphics *pGraphics, const CUIRect &Rect, float Alpha = 0.78f, float Radius = PANEL_RADIUS)
	{
		DrawRaisedSurface(pGraphics, Rect, SURFACE.WithAlpha(Alpha), Radius);
	}

	// Sample the color along the whole rounded shape so adjacent strips share the same edge colors.
	// Normalized distance along a continuous corner. The other coordinate
	// uses the same polynomial in reverse, for both solid and multistop fills.
	inline constexpr float CornerDistance(float T)
	{
		return T * T * T * (2.0f - T);
	}

	inline void DrawSmoothGradient(IGraphics *pGraphics, const CUIRect &Rect, float Alpha, float Radius, bool Vertical, float Tint = 1.0f, bool Mirrored = false,
		ColorRGBA StartColor = VIOLET, ColorRGBA MiddleColor = BLUE, ColorRGBA EndColor = MINT)
	{
		if(Rect.w <= 0.0f || Rect.h <= 0.0f || Alpha <= 0.0f)
			return;

		const float Axis = Vertical ? Rect.h : Rect.w;
		const float Cross = Vertical ? Rect.w : Rect.h;
		Radius = std::clamp(Radius, 0.0f, std::min(Axis, Cross) * 0.5f);

		const auto ColorAt = [&](float Offset, float Across) {
			const float Position = Offset / Axis;
			const float T = Mirrored ? std::abs(2.0f * Position - 1.0f) : Vertical ? 1.0f - Position :
												 Position;
			const float U = 1.0f - T;
			const auto Smooth = [](float Value) {
				Value = std::clamp(Value, 0.0f, 1.0f);
				return Value * Value * (3.0f - 2.0f * Value);
			};
			const float Strength = Mirrored ? Tint * (1.0f - Smooth((T - 0.42f) / 0.58f)) *
								  (1.0f - Smooth(Across / 0.76f)) :
							  Tint;
			const float A = U * U * U;
			const float B = 3.0f * U * T;
			const float C = T * T * T;
			return ColorRGBA(
				mix(SURFACE.r, A * StartColor.r + B * MiddleColor.r + C * EndColor.r, Strength),
				mix(SURFACE.g, A * StartColor.g + B * MiddleColor.g + C * EndColor.g, Strength),
				mix(SURFACE.b, A * StartColor.b + B * MiddleColor.b + C * EndColor.b, Strength), Alpha);
		};
		const bool Continuous = g_Config.m_ClReivMenus && Rect.w != Rect.h;
		if(Continuous)
			Radius = std::min(Radius * 1.35f, std::min(Axis, Cross) * 0.5f);
		const auto Point = [&](float Along, float Across) {
			return Vertical ? vec2(Rect.x + Across, Rect.y + Along) : vec2(Rect.x + Along, Rect.y + Across);
		};
		const auto DrawStrips = [&](float Start, float End, int Count) {
			if(End <= Start)
				return;
			float A = Start;
			float InsetA = Start == 0.0f ? Radius : 0.0f;
			ColorRGBA ColorA = ColorAt(A, 0.0f);
			ColorRGBA FarA = Vertical ? ColorA : ColorAt(A, 1.0f);
			for(int Index = 0; Index < Count; ++Index)
			{
				const float T = static_cast<float>(Index + 1) / Count;
				float B = mix(Start, End, T);
				float InsetB = 0.0f;
				if(Continuous && (Start == 0.0f || End == Axis) && Radius > 0.0f)
				{
					const bool Leading = Start == 0.0f;
					const float U = Leading ? T : 1.0f - T;
					const float Along = Radius * CornerDistance(U);
					B = Leading ? Along : Axis - Along;
					InsetB = Radius * CornerDistance(1.0f - U);
				}
				else if(!Continuous)
				{
					const float Edge = std::max(0.0f, Radius - std::min(B, Axis - B));
					InsetB = Radius - std::sqrt(std::max(0.0f, Radius * Radius - Edge * Edge));
				}
				const ColorRGBA ColorB = ColorAt(B, 0.0f);
				const ColorRGBA FarB = Vertical ? ColorB : ColorAt(B, 1.0f);
				const IGraphics::CFreeformItem Quad = Vertical ?
									      IGraphics::CFreeformItem(Point(A, InsetA), Point(A, Cross - InsetA), Point(B, InsetB), Point(B, Cross - InsetB)) :
									      IGraphics::CFreeformItem(Point(A, InsetA), Point(B, InsetB), Point(A, Cross - InsetA), Point(B, Cross - InsetB));
				if(Vertical)
					pGraphics->SetColor4(ColorA, ColorA, ColorB, ColorB);
				else
					pGraphics->SetColor4(ColorA, ColorB, FarB, FarA);
				pGraphics->QuadsDrawFreeform(&Quad, 1);
				A = B;
				InsetA = InsetB;
				ColorA = ColorB;
				FarA = FarB;
			}
		};

		pGraphics->TextureClear();
		pGraphics->QuadsBegin();
		DrawStrips(0.0f, Radius, Mirrored ? 16 : Continuous ? 12 :
								      5);
		DrawStrips(Radius, Axis - Radius, Mirrored ? 28 : 16);
		DrawStrips(Axis - Radius, Axis, Mirrored ? 16 : Continuous ? 12 :
									     5);
		pGraphics->QuadsEnd();
	}

	inline constexpr float ISLAND_REFERENCE_HEIGHT = 300.0f;
	inline constexpr float ISLAND_VOTE_HEIGHT = 14.0f;
	inline constexpr float ISLAND_HEIGHT = 16.0f;
	inline constexpr float ISLAND_FONT = 8.0f;

	inline constexpr ColorRGBA ISLAND_KILL_COLOR(0xFF1212);
	inline constexpr ColorRGBA ISLAND_FRIEND_COLOR(0x71FFF3);
	inline constexpr ColorRGBA ISLAND_RACE_COLOR(0xE6F5FF);
	inline constexpr ColorRGBA ISLAND_FINISH_COLOR(0xFFD56B);
	inline constexpr ColorRGBA ISLAND_VOTE_COLOR(0x178CFF);
	inline constexpr ColorRGBA ISLAND_CONNECTION_COLOR(0xFF002D);

	inline ColorRGBA IslandColor(unsigned Packed, unsigned DefaultPacked, ColorRGBA DefaultColor)
	{
		return Packed == DefaultPacked ? DefaultColor : color_cast<ColorRGBA>(ColorHSLA(Packed));
	}

	inline void DrawIslandVote(IGraphics *pGraphics, ITextRender *pText, float X, float Y, float Width, float Scale, float Alpha,
		float Yes, float No, const char *pLabel, bool ShowPercent)
	{
		if(Width <= 0.0f)
			return;
		const float VoteFont = 6.5f * Scale;
		const float PercentInset = ShowPercent ? 22.0f * Scale : 0.0f;
		const float LabelSpace = std::max(0.0f, Width - 2.0f * PercentInset);
		const float LabelWidth = std::min(LabelSpace, pText->TextWidth(VoteFont, pLabel));
		const float BarY = Y + 8.0f * Scale;
		const float BarH = 3.0f * Scale;
		pText->TextColor(ColorRGBA(1, 1, 1, Alpha));
		if(LabelWidth > 0.0f)
		{
			CTextCursor Cursor;
			Cursor.SetPosition(vec2(X + (Width - LabelWidth) * 0.5f, Y));
			Cursor.m_FontSize = VoteFont;
			Cursor.m_LineWidth = LabelSpace;
			Cursor.m_Flags = TEXTFLAG_RENDER | TEXTFLAG_ELLIPSIS_AT_END;
			pText->TextEx(&Cursor, pLabel);
		}
		pGraphics->DrawRect(X, BarY, Width, BarH, ColorRGBA(0.42f, 0.46f, 0.49f, Alpha), IGraphics::CORNER_ALL, BarH * 0.5f);
		if(ShowPercent)
		{
			char aYes[16], aNo[16];
			str_format(aYes, sizeof(aYes), "%.0f%%", Yes * 100.0f);
			str_format(aNo, sizeof(aNo), "%.0f%%", No * 100.0f);
			pText->Text(X, Y, VoteFont, aYes, -1.0f);
			pText->Text(X + Width - pText->TextWidth(VoteFont, aNo), Y, VoteFont, aNo, -1.0f);
		}
		const float YesWidth = Width * std::clamp(Yes, 0.0f, 1.0f);
		const float NoWidth = Width * std::clamp(No, 0.0f, 1.0f);
		const ColorRGBA Red1(1.0f, 0.48f, 0.52f, Alpha), Red2(0.89f, 0.24f, 0.30f, Alpha);
		const ColorRGBA Green1(0.26f, 0.81f, 0.45f, Alpha), Green2(0.50f, 0.96f, 0.65f, Alpha);
		if(NoWidth > 0.0f)
			pGraphics->DrawRect4(X + Width - NoWidth, BarY, NoWidth, BarH, Red1, Red2, Red1, Red2, IGraphics::CORNER_R, std::min(BarH * 0.5f, NoWidth));
		if(YesWidth > 0.0f)
			pGraphics->DrawRect4(X, BarY, YesWidth, BarH, Green1, Green2, Green1, Green2, IGraphics::CORNER_L, std::min(BarH * 0.5f, YesWidth));
		pGraphics->DrawRect(X + Width * 0.5f - 0.5f * Scale, BarY, Scale, BarH, ColorRGBA(0.71f, 0.74f, 0.77f, Alpha), IGraphics::CORNER_NONE, 0.0f);
		pText->TextColor(pText->DefaultTextColor());
	}

	inline void DrawIslandRecordingDot(IGraphics *pGraphics, vec2 Center, float Scale, int64_t Now, float Alpha = 1.0f)
	{
		const float Pulse = 0.58f + 0.42f * std::sin((Now % time_freq()) * 2.0f * pi / time_freq());
		pGraphics->DrawRect(Center.x - 3.0f * Scale, Center.y - 3.0f * Scale, 6.0f * Scale, 6.0f * Scale, ColorRGBA(1.0f, 0.12f, 0.17f, 0.25f * Pulse * Alpha), IGraphics::CORNER_ALL, 3.0f * Scale);
		pGraphics->DrawRect(Center.x - 1.5f * Scale, Center.y - 1.5f * Scale, 3.0f * Scale, 3.0f * Scale, ColorRGBA(1.0f, 0.28f, 0.32f, Pulse * Alpha), IGraphics::CORNER_ALL, 1.5f * Scale);
	}

	struct SIslandSegment
	{
		const char *m_pText;
		ColorRGBA m_Color;
		bool m_Record;
	};

	inline void DrawIslandLabels(IGraphics *pGraphics, ITextRender *pTextRender, vec2 Position, float Font, float Scale,
		const char *pIcon, const SIslandSegment (&aSegments)[6], const float (&aWidths)[6], const float (&aReveal)[6], int64_t Now, float Width = 0.0f, float Spread = 0.0f)
	{
		pTextRender->TextOutlineColor(ColorRGBA(1.0f, 1.0f, 1.0f, 0.16f));
		pTextRender->TextColor(ColorRGBA(1, 1, 1, 1));
		pTextRender->SetFontPreset(EFontPreset::ICON_FONT);
		pTextRender->Text(Position.x + 8.0f * Scale, Position.y, Font, pIcon, -1.0f);
		pTextRender->SetFontPreset(EFontPreset::DEFAULT_FONT);
		float X = Position.x + 21.0f * Scale;
		for(int Index = 0; Index < 6; ++Index)
		{
			if(aWidths[Index] <= 0.0f)
				continue;
			const auto &Segment = aSegments[Index];
			const float Reveal = aReveal[Index];
			const float SegmentFont = Font * Reveal;
			float Left = X;
			const float Right = Position.x + Width - 8.0f * Scale;
			const float FpsWidth = aWidths[3] * aReveal[3];
			const float PingWidth = aWidths[2] * aReveal[2];
			const float FpsX = Right - FpsWidth;
			const float PingX = std::min(Position.x + (Width - PingWidth) * 0.5f,
				FpsWidth > 0.0f ? FpsX - 5.0f * Scale - PingWidth : Right - PingWidth);
			if(Width > 0.0f && Index == 2)
				Left = std::max(X, mix(X, PingX, Spread));
			else if(Width > 0.0f && Index == 3)
				Left = std::max(X, mix(X, FpsX, Spread));
			if(Segment.m_Record)
			{
				DrawIslandRecordingDot(pGraphics, vec2(Left + 2.0f * Scale * Reveal, Position.y + Font * 0.5f), Scale * Reveal, Now);
				Left += 8.0f * Scale * Reveal;
			}
			pTextRender->TextColor(Segment.m_Color.WithMultipliedAlpha(Reveal));
			const float Y = Position.y + (Font - SegmentFont) * 0.5f;
			float Advance = aWidths[Index] * Reveal;
			if(Index == 1 && Width > 0.0f)
			{
				const float End = Right - PingWidth - FpsWidth - 10.0f * Scale;
				const float VoteEnd = PingWidth > 0.0f ? PingX - 5.0f * Scale : FpsX - 5.0f * Scale;
				Advance = std::clamp(mix(End, VoteEnd, Spread) - Left, 0.0f, Advance);
				if(Advance > SegmentFont)
				{
					CTextCursor Cursor;
					Cursor.SetPosition({Left, Y});
					Cursor.m_FontSize = SegmentFont;
					Cursor.m_LineWidth = Advance;
					Cursor.m_MaxLines = 1;
					Cursor.m_Flags = TEXTFLAG_RENDER | TEXTFLAG_ELLIPSIS_AT_END;
					pTextRender->TextEx(&Cursor, Segment.m_pText);
				}
			}
			else
				pTextRender->Text(Left, Y, SegmentFont, Segment.m_pText, -1.0f);
			X = Left + Advance + 7.0f * Scale * Reveal;
		}
		pTextRender->TextColor(ColorRGBA(1, 1, 1, 1));
	}

	inline constexpr float ISLAND_NOTICE_PADDING = 23.0f;

	inline void DrawIslandNoticeLabel(ITextRender *pTextRender, const CUIRect &Body, float Scale, const char *pIcon, const char *pText, float Alpha)
	{
		const float Font = ISLAND_FONT * Scale;
		const float Y = Body.y + (Body.h - Font) * 0.5f;
		pTextRender->TextColor(TEXT.WithMultipliedAlpha(Alpha));
		pTextRender->SetFontPreset(EFontPreset::ICON_FONT);
		pTextRender->Text(Body.x + 6.0f * Scale, Y, Font, pIcon, -1.0f);
		pTextRender->SetFontPreset(EFontPreset::DEFAULT_FONT);
		CTextCursor Cursor;
		Cursor.SetPosition({Body.x + 17.0f * Scale, Y});
		Cursor.m_FontSize = Font;
		Cursor.m_LineWidth = Body.w - ISLAND_NOTICE_PADDING * Scale;
		Cursor.m_MaxLines = 1;
		Cursor.m_Flags = TEXTFLAG_RENDER | TEXTFLAG_ELLIPSIS_AT_END;
		if(Cursor.m_LineWidth > 0.0f)
			pTextRender->TextEx(&Cursor, pText);
		pTextRender->TextColor(TEXT);
	}

	inline void DrawIslandSurface(IGraphics *pGraphics, const CUIRect &Body, float Radius, float Opacity, bool Minimal,
		ColorRGBA Start = VIOLET, ColorRGBA Middle = BLUE, ColorRGBA End = MINT)
	{
		if(Body.w <= 0.0f || Body.h <= 0.0f)
			return;
		// The settings preview established these dimensions in the 600-unit menu projection.
		// Convert them to the current projection so the same shell renders at the same pixel size in the HUD.
		constexpr float PreviewProjectionHeight = 600.0f;
		const float Projection = pGraphics->GetScreen().Size().y / PreviewProjectionHeight;
		Radius = std::clamp(Radius, 0.0f, std::min(Body.w, Body.h) * 0.5f);
		const float Border = std::min(0.75f * Projection, std::min(Body.w, Body.h) * 0.5f);
		CUIRect Shadow = Body;
		Shadow.h += 2.0f * Projection;
		Shadow.Draw(ColorRGBA(0, 0, 0, 0.25f * Opacity), IGraphics::CORNER_ALL, Radius);
		Body.Draw(ColorRGBA(0.62f, 0.66f, 0.80f, 0.11f * Opacity), IGraphics::CORNER_ALL, Radius);

		CUIRect Fill;
		Body.Margin(Border, &Fill);
		const float FillRadius = std::max(0.0f, Radius - Border);
		const float FillOpacity = Opacity;
		if(Minimal)
			Fill.Draw(SURFACE.WithAlpha(FillOpacity), IGraphics::CORNER_ALL, FillRadius);
		else
			DrawSmoothGradient(pGraphics, Fill, FillOpacity, FillRadius, false, 0.55f, true, Start, Middle, End);
	}

	inline void DrawIsland(IGraphics *pGraphics, const CUIRect &Body, float Scale, float CornerRadius,
		float Opacity, bool Minimal, bool Alert = false, bool Kill = false,
		ColorRGBA Start = VIOLET, ColorRGBA Middle = BLUE, ColorRGBA End = MINT)
	{
		if(Body.w <= 0.0f || Body.h <= 0.0f)
			return;
		const float Radius = std::min(CornerRadius * 0.5f * Scale, std::min(Body.w, Body.h) * 0.5f);

		DrawIslandSurface(pGraphics, Body, Radius, Opacity, Minimal, Start, Middle, End);
	}

	inline ColorRGBA MixColor(ColorRGBA A, ColorRGBA B, float Amount)
	{
		return ColorRGBA(mix(A.r, B.r, Amount), mix(A.g, B.g, Amount), mix(A.b, B.b, Amount), mix(A.a, B.a, Amount));
	}

	inline ColorRGBA IslandFpsColor(int Fps)
	{
		constexpr int aThresholds[] = {0, 100, 200, 350, 500, 1000};
		constexpr ColorRGBA aColors[] = {{1.0f, 0.23f, 0.32f}, {1.0f, 0.49f, 0.22f}, {1.0f, 0.84f, 0.25f},
			{0.80f, 0.94f, 0.29f}, {0.53f, 0.91f, 0.49f}, {0.22f, 0.92f, 0.40f}};
		size_t Upper = 1;
		while(Upper + 1 < std::size(aThresholds) && Fps > aThresholds[Upper])
			++Upper;
		const float Amount = std::clamp((Fps - aThresholds[Upper - 1]) / float(aThresholds[Upper] - aThresholds[Upper - 1]), 0.0f, 1.0f);
		return MixColor(aColors[Upper - 1], aColors[Upper], Amount);
	}

	inline void DrawColoredIsland(IGraphics *pGraphics, const CUIRect &Body, float Scale, float Radius, float Opacity, bool Minimal, ColorRGBA Base)
	{
		const ColorRGBA Shade(Base.r * 0.32f, Base.g * 0.32f, Base.b * 0.32f);
		DrawIsland(pGraphics, Body, Scale, Radius, Opacity, Minimal, true, false, Base, Shade, Base);
	}

	inline void DrawGradient(IGraphics *pGraphics, const CUIRect &Rect, float Alpha, float Radius = 0.0f)
	{
		DrawSmoothGradient(pGraphics, Rect, Alpha, Radius, false);
	}

	inline void DrawVerticalGradient(IGraphics *pGraphics, const CUIRect &Rect, float Alpha, float Radius)
	{
		DrawSmoothGradient(pGraphics, Rect, Alpha, Radius, true);
	}
}
#endif
