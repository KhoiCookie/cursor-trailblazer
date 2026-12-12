// Cursor Trailblazer: a click-through cursor trail overlay for Windows.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <cstring>
#include <cwchar>
#include "trail.h"

namespace {

constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT_PTR kMenuTimer = 1;
enum { ID_STYLE = 100, ID_COLOR = 200, ID_LENGTH = 300, ID_SIZE = 400,
       ID_PAUSE = 500, ID_STARTUP, ID_EXIT, ID_DOT };
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kAppName = L"CursorTrailblazer";

trail::Settings gSettings;
trail::Trail gTrail;
HWND gWnd;
bool gPaused = false, gShown = false, gDot = true;
float gScale = 1.f;
UINT gTaskbarCreated;
wchar_t gIni[MAX_PATH];

HDC gMemDC;
HBITMAP gBitmap;
HGDIOBJ gOldBitmap;
uint32_t* gPixels;
int gBufW, gBufH;

double now() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / freq.QuadPart;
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
    double t = now();
    CURSORINFO ci = {};
    ci.cbSize = sizeof(ci);
    if (!gPaused && GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING))
        gTrail.add((float)ci.ptScreenPos.x, (float)ci.ptScreenPos.y, t);
    gTrail.prune(t, gSettings);
    if (gPaused || !gTrail.visible(t, gSettings)) { hideOverlay(); return; }

    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    gTrail.bounds(trail::kRadii[gSettings.size] * gScale + 2, x0, y0, x1, y1);
    int left = std::max((int)std::floor(x0), GetSystemMetrics(SM_XVIRTUALSCREEN));
    int top = std::max((int)std::floor(y0), GetSystemMetrics(SM_YVIRTUALSCREEN));
    int right = std::min((int)std::ceil(x1), GetSystemMetrics(SM_XVIRTUALSCREEN) +
                                                 GetSystemMetrics(SM_CXVIRTUALSCREEN));
    int bottom = std::min((int)std::ceil(y1), GetSystemMetrics(SM_YVIRTUALSCREEN) +
                                                  GetSystemMetrics(SM_CYVIRTUALSCREEN));
    int w = right - left, h = bottom - top;
    if (w <= 0 || h <= 0 || !ensureBuffer(w, h)) return;

    for (int y = 0; y < h; ++y) memset(gPixels + (size_t)y * gBufW, 0, (size_t)w * 4);
    trail::Canvas canvas{gPixels, gBufW, w, h, (float)left, (float)top};
    gTrail.draw(canvas, t, gSettings, gScale);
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

// Reload the user's own cursor scheme from Windows settings.
void restoreCursor() { SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0); }

HCURSOR makeDotCursor() {
    const float radius = trail::kRadii[gSettings.size] * gScale * 1.15f;
    const int n = 2 * ((int)std::ceil(radius) + 1);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color) return nullptr;
    trail::dot((uint32_t*)bits, n, radius, gSettings.color);
    static const BYTE zeros[256 * 256 / 8] = {};
    HBITMAP mask = CreateBitmap(n, n, 1, 1, zeros);
    ICONINFO ii = {FALSE, (DWORD)(n / 2), (DWORD)(n / 2), mask, color};
    HCURSOR cursor = (HCURSOR)CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    return cursor;
}

// Swap the pointing cursors for the dot. Text, resize and busy cursors are
// left alone so you can still tell what the mouse will do.
void applyCursor() {
    restoreCursor();
    if (!gDot || gPaused) return;
    // Arrow, cross, up arrow, hand, help, app starting.
    const DWORD ids[] = {32512, 32515, 32516, 32649, 32651, 32650};
    for (DWORD id : ids) {
        HCURSOR cursor = makeDotCursor();  // SetSystemCursor takes ownership
        if (cursor && !SetSystemCursor(cursor, id)) DestroyCursor(cursor);
    }
}

LONG WINAPI onCrash(EXCEPTION_POINTERS*) {
    restoreCursor();
    return EXCEPTION_CONTINUE_SEARCH;
}

HICON makeIcon() {
    const int n = 32;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color) return LoadIcon(nullptr, IDI_APPLICATION);
    memset(bits, 0, n * n * 4);
    trail::Canvas c{(uint32_t*)bits, n, n, n, 0, 0};
    const float* rgb = trail::kColors[gSettings.color == trail::kRainbow ? 1 : gSettings.color];
    trail::capsule(c, 8, 24, 9, 0.6f, 20, 12, 18, 1.f, rgb);
    HBITMAP mask = CreateBitmap(n, n, 1, 1, nullptr);
    ICONINFO ii = {TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    return icon;
}

void updateTray(DWORD action) {
    static HICON current = nullptr;
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = gWnd;
    nid.uID = 1;
    HICON icon = nullptr;
    if (action != NIM_DELETE) {
        icon = makeIcon();
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_TRAY;
        nid.hIcon = icon;
        wcscpy(nid.szTip, gPaused ? L"Cursor Trailblazer (paused)" : L"Cursor Trailblazer");
    }
    Shell_NotifyIconW(action, &nid);
    if (current) DestroyIcon(current);
    current = icon;
}

void loadSettings() {
    wchar_t dir[MAX_PATH] = L".";
    GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    swprintf(gIni, MAX_PATH, L"%ls\\CursorTrailblazer.ini", dir);
    auto read = [](const wchar_t* key, int def, int max) {
        int v = (int)GetPrivateProfileIntW(L"trail", key, def, gIni);
        return (v < 0 || v > max) ? def : v;
    };
    gSettings.style = read(L"style", 0, 1);
    gSettings.color = read(L"color", 0, trail::kRainbow);
    gSettings.length = read(L"length", 1, 2);
    gSettings.size = read(L"size", 1, 2);
    gDot = read(L"dot", 1, 1) != 0;
}

void saveSettings() {
    auto write = [](const wchar_t* key, int v) {
        wchar_t buf[16];
        swprintf(buf, 16, L"%d", v);
        WritePrivateProfileStringW(L"trail", key, buf, gIni);
    };
    write(L"style", gSettings.style);
    write(L"color", gSettings.color);
    write(L"length", gSettings.length);
    write(L"size", gSettings.size);
    write(L"dot", gDot);
}

bool startsWithWindows() {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kAppName, RRF_RT_REG_SZ,
                        nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void toggleStartup() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (startsWithWindows()) {
        RegDeleteValueW(key, kAppName);
    } else {
        wchar_t path[MAX_PATH], quoted[MAX_PATH + 2];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        swprintf(quoted, MAX_PATH + 2, L"\"%ls\"", path);
        RegSetValueExW(key, kAppName, 0, REG_SZ, (const BYTE*)quoted,
                       (DWORD)((wcslen(quoted) + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
}

HMENU choiceMenu(int base, const wchar_t* const* names, int count, int selected) {
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < count; ++i)
        AppendMenuW(m, MF_STRING, base + i, names[i]);
    CheckMenuRadioItem(m, base, base + count - 1, base + selected, MF_BYCOMMAND);
    return m;
}

void showMenu() {
    static const wchar_t* styles[] = {L"Glow ribbon", L"Classic dots"};
    static const wchar_t* colors[] = {L"Cyan", L"Pink", L"Gold", L"Purple", L"Green", L"Rainbow"};
    static const wchar_t* lengths[] = {L"Short", L"Medium", L"Long"};
    static const wchar_t* sizes[] = {L"Small", L"Medium", L"Large"};
    HMENU menu = CreatePopupMenu();
    auto sub = [&](const wchar_t* title, HMENU m) { AppendMenuW(menu, MF_POPUP, (UINT_PTR)m, title); };
    sub(L"Style", choiceMenu(ID_STYLE, styles, 2, gSettings.style));
    sub(L"Color", choiceMenu(ID_COLOR, colors, 6, gSettings.color));
    sub(L"Length", choiceMenu(ID_LENGTH, lengths, 3, gSettings.length));
    sub(L"Size", choiceMenu(ID_SIZE, sizes, 3, gSettings.size));
    AppendMenuW(menu, MF_STRING | (gDot ? MF_CHECKED : 0), ID_DOT, L"Dot cursor");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (gPaused ? MF_CHECKED : 0), ID_PAUSE, L"Pause");
    AppendMenuW(menu, MF_STRING | (startsWithWindows() ? MF_CHECKED : 0), ID_STARTUP,
                L"Start with Windows");
    AppendMenuW(menu, MF_STRING, ID_EXIT, L"Exit");

    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(gWnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, p.x, p.y, 0, gWnd, nullptr);
    PostMessageW(gWnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK wndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (gTaskbarCreated && msg == gTaskbarCreated) { updateTray(NIM_ADD); return 0; }
    switch (msg) {
    case WM_TRAY:
        if (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP) showMenu();
        return 0;
    // The menu runs its own message loop, so keep animating from a timer.
    case WM_ENTERMENULOOP: SetTimer(w, kMenuTimer, 10, nullptr); return 0;
    case WM_EXITMENULOOP: KillTimer(w, kMenuTimer); return 0;
    case WM_TIMER: tick(); return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_EXIT) { DestroyWindow(w); return 0; }
        if (id == ID_PAUSE) { gPaused = !gPaused; gTrail.pts.clear(); }
        else if (id == ID_STARTUP) toggleStartup();
        else if (id == ID_DOT) gDot = !gDot;
        else if (id >= ID_SIZE) gSettings.size = id - ID_SIZE;
        else if (id >= ID_LENGTH) gSettings.length = id - ID_LENGTH;
        else if (id >= ID_COLOR) gSettings.color = id - ID_COLOR;
        else if (id >= ID_STYLE) gSettings.style = id - ID_STYLE;
        saveSettings();
        applyCursor();
        updateTray(NIM_MODIFY);
        return 0;
    }
    case WM_DISPLAYCHANGE: applyCursor(); break;
    case WM_ENDSESSION:
        if (wp) restoreCursor();
        return 0;
    case WM_DESTROY:
        restoreCursor();
        updateTray(NIM_DELETE);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    CreateMutexW(nullptr, FALSE, L"Local\\CursorTrailblazerSingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    // Use real pixel coordinates on scaled and mixed-DPI displays.
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    using SetCtx = BOOL(WINAPI*)(HANDLE);
    auto setCtx = (SetCtx)(void*)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
    if (!setCtx || !setCtx((HANDLE)-4)) SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    gScale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    gMemDC = CreateCompatibleDC(screen);
    ReleaseDC(nullptr, screen);

    loadSettings();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"CursorTrailblazerOverlay";
    RegisterClassW(&wc);
    gWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
                               WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                           wc.lpszClassName, kAppName, WS_POPUP, 0, 0, 1, 1,
                           nullptr, nullptr, inst, nullptr);
    if (!gWnd) return 1;
    gTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    updateTray(NIM_ADD);
    SetUnhandledExceptionFilter(onCrash);
    applyCursor();  // also repairs a cursor left behind by a forced close

    // High-resolution timer (Windows 10 1803+), with a normal one as fallback.
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    if (!timer) { restoreCursor(); return 1; }

    MSG msg;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        tick();
        LARGE_INTEGER due;
        due.QuadPart = gShown ? -80000 : -160000;  // 8 ms drawing, 16 ms idle
        SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        MsgWaitForMultipleObjects(1, &timer, FALSE, INFINITE, QS_ALLINPUT);
    }
}
