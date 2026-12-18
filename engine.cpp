#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "engine.h"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace engine {
namespace {

HINSTANCE gInst;
float gScale = 1.f;
HANDLE gThread, gQuit;
SRWLOCK gLock = SRWLOCK_INIT;
fx::Look gShared;  // guarded by gLock
bool gSharedPaused = false;

// Everything below belongs to the trail thread.
HWND gWnd;
bool gShown = false;
trail::Trail gTrail;
fx::Particles gSparks;
double gLastTick = 0;
float gLastX = 0, gLastY = 0;
bool gHadCursor = false;
bool gLeftDown = false, gRightDown = false;  // last seen state of the mouse buttons
HDC gMemDC;
HBITMAP gBitmap;
HGDIOBJ gOldBitmap;
uint32_t* gPixels;
int gBufW, gBufH;

double now() {
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / f.QuadPart;
}

bool ensureBuffer(int w, int h) {
    if (w <= gBufW && h <= gBufH) return true;
    int nw = (std::max(w, gBufW) + 255) & ~255, nh = (std::max(h, gBufH) + 255) & ~255;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = nw;
    bi.bmiHeader.biHeight = -nh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) return false;
    HGDIOBJ prev = SelectObject(gMemDC, bmp);
    if (gBitmap) DeleteObject(gBitmap); else gOldBitmap = prev;
    gBitmap = bmp;
    gPixels = (uint32_t*)bits;
    gBufW = nw;
    gBufH = nh;
    return true;
}

void hideOverlay() {
    if (gShown) ShowWindow(gWnd, SW_HIDE);
    gShown = false;
}

void tick() {
    AcquireSRWLockShared(&gLock);
    const fx::Look look = gShared;
    const bool paused = gSharedPaused;
    ReleaseSRWLockShared(&gLock);

    const double t = now();
    const float dt = (float)(t - gLastTick);
    gLastTick = t;
    if (paused) {
        gTrail.pts.clear();
        gSparks.clear();
        gHadCursor = false;
        hideOverlay();
        return;
    }
    CURSORINFO ci = {};
    ci.cbSize = sizeof(ci);
    const bool showing = GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING);
    const float x = (float)ci.ptScreenPos.x, y = (float)ci.ptScreenPos.y;
    float moved = 0;
    if (showing) {
        gTrail.add(x, y, t);
        if (gHadCursor) moved = std::hypot(x - gLastX, y - gLastY);
        gLastX = x;
        gLastY = y;
    }
    gHadCursor = showing;
    gTrail.prune(t, look.base);
    gSparks.step(dt, x, y, moved, showing, look, gScale);
    // Click bursts: a press that wasn't down at the last look. Windows reports
    // the physical buttons, so swap them for left-handed settings.
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    const bool leftNow = (GetAsyncKeyState(swapped ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
    const bool rightNow = (GetAsyncKeyState(swapped ? VK_LBUTTON : VK_RBUTTON) & 0x8000) != 0;
    if (showing && look.bursts) {
        if (leftNow && !gLeftDown) gSparks.click(x, y, false, look, gScale);
        if (rightNow && !gRightDown) gSparks.click(x, y, true, look, gScale);
    }
    gLeftDown = leftNow;
    gRightDown = rightNow;
    const bool trailing = gTrail.visible(t, look.base);
    if (!trailing && gSparks.empty()) { hideOverlay(); return; }

    // The smallest rectangle that holds the trail and the particles.
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool any = trailing && gTrail.bounds(look.reach() * gScale + 2, x0, y0, x1, y1);
    float a0, b0, a1, b1;
    if (gSparks.bounds(look.radius() * 1.8f * gScale + 2, a0, b0, a1, b1)) {
        x0 = any ? std::min(x0, a0) : a0;
        y0 = any ? std::min(y0, b0) : b0;
        x1 = any ? std::max(x1, a1) : a1;
        y1 = any ? std::max(y1, b1) : b1;
    }
    int left = std::max((int)std::floor(x0), GetSystemMetrics(SM_XVIRTUALSCREEN));
    int top = std::max((int)std::floor(y0), GetSystemMetrics(SM_YVIRTUALSCREEN));
    int right = std::min((int)std::ceil(x1), GetSystemMetrics(SM_XVIRTUALSCREEN) +
                                                 GetSystemMetrics(SM_CXVIRTUALSCREEN));
    int bottom = std::min((int)std::ceil(y1), GetSystemMetrics(SM_YVIRTUALSCREEN) +
                                                  GetSystemMetrics(SM_CYVIRTUALSCREEN));
    int w = right - left, h = bottom - top;
    if (w <= 0 || h <= 0 || !ensureBuffer(w, h)) return;

    for (int row = 0; row < h; ++row) memset(gPixels + (size_t)row * gBufW, 0, (size_t)w * 4);
    trail::Canvas canvas{gPixels, gBufW, w, h, (float)left, (float)top};
    fx::drawTrail(canvas, gTrail, t, look, gScale);
    gSparks.draw(canvas, look, gScale);
    GdiFlush();

    POINT dst = {left, top}, src = {0, 0};
    SIZE size = {w, h};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(gWnd, nullptr, &dst, &size, gMemDC, &src, 0, &blend, ULW_ALPHA);
    // The taskbar and many overlays are also "topmost", and whichever was raised
    // last wins, so keep moving the trail back to the front while it's visible.
    static double lastRaise = 0;
    if (!gShown || t - lastRaise > 0.05) {
        SetWindowPos(gWnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        lastRaise = t;
        gShown = true;
    }
}

DWORD WINAPI run(LPVOID) {
    HDC screen = GetDC(nullptr);
    gMemDC = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = gInst;
    wc.lpszClassName = L"CursorTrailblazerOverlay";
    RegisterClassW(&wc);
    gWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                               WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                           wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1,
                           nullptr, nullptr, gInst, nullptr);

    // High-resolution timer (Windows 10 1803+), with a normal one as fallback.
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    if (!gWnd || !timer) return 1;

    HANDLE handles[2] = {gQuit, timer};
    MSG msg;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        tick();
        LARGE_INTEGER due;
        due.QuadPart = gShown ? -80000 : -160000;  // 8 ms drawing, 16 ms idle
        SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        if (MsgWaitForMultipleObjects(2, handles, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0)
            break;
    }
    CloseHandle(timer);
    DestroyWindow(gWnd);
    return 0;
}

}  // namespace

bool start(HINSTANCE inst, float scale) {
    gInst = inst;
    gScale = scale;
    gQuit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    gThread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
    if (gThread) SetThreadPriority(gThread, THREAD_PRIORITY_ABOVE_NORMAL);
    return gThread != nullptr;
}

void set(const fx::Look& look, bool paused) {
    AcquireSRWLockExclusive(&gLock);
    gShared = look;
    gSharedPaused = paused;
    ReleaseSRWLockExclusive(&gLock);
}

void stop() {
    if (!gThread) return;
    SetEvent(gQuit);
    WaitForSingleObject(gThread, 1000);
    CloseHandle(gThread);
    gThread = nullptr;
}

}  // namespace engine
