// Общие функции интерполяции для анимаций интерфейса.

#ifndef GAME_CLIENT_UI_ANIMATION_H
#define GAME_CLIENT_UI_ANIMATION_H

#include <engine/shared/config.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace UiAnimation
{
	inline constexpr auto HOVER = std::chrono::milliseconds(150);
	inline constexpr auto PRESS = std::chrono::milliseconds(100);
	inline constexpr auto CHECKBOX = std::chrono::milliseconds(150);
	inline constexpr auto TAB = std::chrono::milliseconds(180);
	inline constexpr auto DROPDOWN = std::chrono::milliseconds(180);
	inline constexpr auto WINDOW_OPEN = std::chrono::milliseconds(250);
	inline constexpr auto WINDOW_CLOSE = std::chrono::milliseconds(180);
	inline constexpr auto TOOLTIP = std::chrono::milliseconds(150);
	inline constexpr auto PROGRESS = std::chrono::milliseconds(300);
	inline constexpr auto NOTIFICATION_ENTER = std::chrono::milliseconds(250);
	inline constexpr auto NOTIFICATION_EXIT = std::chrono::milliseconds(200);
	inline constexpr auto GLYPH_SLIDE = std::chrono::milliseconds(240);
	inline constexpr auto GLYPH_FADE = std::chrono::milliseconds(500);

	inline bool Enabled()
	{
		return g_Config.m_ClReivAnimations;
	}

	inline float Approach(float Seconds, float Rate)
	{
		return Enabled() ? -std::expm1(-Rate * std::max(0.0f, Seconds)) : 1.0f;
	}

	template<typename T, typename U>
	float Progress(T Elapsed, U Duration)
	{
		return Enabled() && Duration > U::zero() ? std::clamp(std::chrono::duration<float>(Elapsed).count() / std::chrono::duration<float>(Duration).count(), 0.0f, 1.0f) : 1.0f;
	}

	constexpr float Linear(float T)
	{
		return T;
	}

	constexpr float EaseIn(float T)
	{
		return T * T;
	}

	constexpr float EaseInOutCubic(float T)
	{
		if(T < 0.5f)
			return 4.0f * T * T * T;
		const float Remaining = 2.0f * (1.0f - T);
		return 1.0f - 0.5f * Remaining * Remaining * Remaining;
	}

	constexpr float EaseOutQuart(float T)
	{
		const float Squared = (1.0f - T) * (1.0f - T);
		return 1.0f - Squared * Squared;
	}

	inline float DampedSpring(float T, float Damping)
	{
		if(T <= 0.0f)
			return 0.0f;
		if(T >= 1.0f)
			return 1.0f;
		return std::clamp(1.0f - std::exp(-std::max(0.0f, Damping) * T) * std::cos(8.0f * T), 0.0f, 1.06f);
	}

	constexpr float SmoothStep(float T)
	{
		return T * T * (3.0f - 2.0f * T);
	}

	constexpr float EaseOutQuad(float T)
	{
		return 1.0f - (1.0f - T) * (1.0f - T);
	}

	constexpr float EaseOutCubic(float T)
	{
		return 1.0f - (1.0f - T) * (1.0f - T) * (1.0f - T);
	}
	class CFloat
	{
		std::chrono::nanoseconds m_Started{};
		float m_From = 0.0f;
		float m_Target = 0.0f;

	public:
		float Update(std::chrono::nanoseconds Now, float Target, std::chrono::milliseconds Duration)
		{
			if(!Enabled() || m_Started == std::chrono::nanoseconds::zero())
			{
				m_Started = Now;
				m_From = m_Target = Target;
				return Target;
			}

			const float Value = std::lerp(m_From, m_Target, EaseIn(Progress(Now - m_Started, Duration)));
			if(Target != m_Target)
			{
				m_From = Value;
				m_Target = Target;
				m_Started = Now;
			}
			return Value;
		}
	};
}

#endif
