#ifndef GAME_CLIENT_UI_VISIBILITY_H
#define GAME_CLIENT_UI_VISIBILITY_H

#include "ui_animation.h"

namespace UiAnimation
{
	// Recover elapsed progress from the current value so a reversal stays continuous.
	inline float Visibility(float Value, bool Show, float Frame)
	{
		if(!Enabled())
			return Show ? 1.0f : 0.0f;
		const float Phase = std::sqrt(std::clamp(Show ? Value : 1.0f - Value, 0.0f, 1.0f));
		const float Next = EaseIn(std::min(1.0f, Phase + Frame / 0.18f));
		return Show ? Next : 1.0f - Next;
	}
}

#endif
