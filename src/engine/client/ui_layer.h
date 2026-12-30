#ifndef ENGINE_CLIENT_UI_LAYER_H
#define ENGINE_CLIENT_UI_LAYER_H

// Scoped draw state for a centered UI layer. Never bake fades into cached geometry.
namespace UiLayer
{
inline thread_local float Opacity = 1.0f;
inline thread_local float Scale = 1.0f;
}

#endif
