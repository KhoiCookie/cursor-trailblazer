// The app window (Windows side of ui.h).
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "model.h"

namespace window {
bool init(HINSTANCE inst, Host& host, float dpiScale);
HWND handle();  // for dialogs to sit on top of
void open();
void openFiles(const std::vector<std::string>& paths);  // opens the window, then imports these
void close(bool thenQuit, HWND owner);  // slides away, then destroys owner if asked
void minimize();
void toggleMaximize();  // fill the screen, or go back to a window
void refresh();     // after settings change elsewhere
int frame();        // draws if due; returns ms until the next frame, or -1 when idle
void shutdown();
}  // namespace window
