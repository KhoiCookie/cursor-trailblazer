// The desktop trail overlay. It runs on its own thread so that menus and the
// app window can never make the trail stutter.
#pragma once
#include <windows.h>
#include "effects.h"

namespace engine {
bool start(HINSTANCE inst, float scale);
void set(const fx::Look& look, bool paused);
void stop();
}  // namespace engine
