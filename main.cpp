// Cursor Trailblazer: a click-through cursor trail for Windows.
// Built twice: with the app window, and (-DTRAY_ONLY) as a tray icon only.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>
#include <cstdio>
#include <memory>
#include <algorithm>
#include "engine.h"
#include "images_win.h"
#include "library_win.h"
#include "model.h"
#ifndef TRAY_ONLY
#include "window.h"
#endif

namespace {

constexpr UINT WM_TRAY = WM_APP + 1, WM_OPEN = WM_APP + 2;
enum { ID_STYLE = 100, ID_COLOR = 200, ID_LENGTH = 300, ID_SIZE = 400,
       ID_PAUSE = 500, ID_STARTUP, ID_EXIT, ID_DOT, ID_OPEN,
       ID_CREATION = 1000 };  // plus the creation's place in the list
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kAppName = L"CursorTrailblazer";
#ifdef TRAY_ONLY
const wchar_t* kClass = L"CursorTrailblazerTrayOnly";
#else
const wchar_t* kClass = L"CursorTrailblazerApp";
#endif

Model gModel;
HWND gWnd;  // hidden window that owns the tray icon
float gScale = 1.f;
UINT gTaskbarCreated;
wchar_t gIni[MAX_PATH];
bool gDialog = false;  // a file dialog is open

// Reload the user's own cursor scheme from Windows settings.
void restoreCursor() { SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0); }

// A 32-bit bitmap from straight-alpha pixels.
HBITMAP makeBitmap(const fx::Pixels& p) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = p.w;
    bi.bmiHeader.biHeight = -p.h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (color) memcpy(bits, p.px.data(), p.px.size() * 4);
    return color;
}

// An icon, or with `cursor` a cursor whose hot spot is the middle.
HICON makeHandle(const fx::Pixels& p, bool cursor) {
    HBITMAP color = makeBitmap(p);
    if (!color) return nullptr;
    static const BYTE zeros[256 * 256 / 8] = {};
    HBITMAP mask = CreateBitmap(p.w, p.h, 1, 1, zeros);
    ICONINFO ii = {cursor ? FALSE : TRUE, (DWORD)(p.w / 2), (DWORD)(p.h / 2), mask, color};
    HICON handle = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    return handle;
}

// Is the pointer replaced at all? A creation's picture always is; the plain dot
// only when "Dot Cursor" is on.
bool wantsCursor(const fx::Look& look) { return !gModel.paused && (gModel.dot || look.cursorImage); }

// Swap the pointing cursors for the dot or the creation's picture. Text, resize
// and busy cursors are left alone so you can still tell what the mouse will do.
void applyCursor() {
    restoreCursor();
    const fx::Look look = gModel.look();
    if (!wantsCursor(look)) return;
    // Windows plays a spinning cursor itself, from an animated cursor file.
    std::wstring ani;
    int side = 0;
    if (look.cursorImage && look.cursorSpinning && std::fabs(look.cursorSpin) >= 1) {
        side = fx::cursorImage(look, gScale, 0).w;
        ani = library::folder() + L"\\cursor.ani";
        if (!library::writeFile(ani, fx::aniFile(look, gScale, look.cursorSpin))) ani.clear();
    }
    const fx::Pixels still = fx::cursorImage(look, gScale, look.cursorSpinning ? 0 : look.cursorSpin);
    // Arrow, cross, up arrow, hand, help, app starting.
    const DWORD ids[] = {32512, 32515, 32516, 32649, 32651, 32650};
    for (DWORD id : ids) {
        HCURSOR cursor = nullptr;  // SetSystemCursor takes ownership
        if (!ani.empty())
            cursor = (HCURSOR)LoadImageW(nullptr, ani.c_str(), IMAGE_CURSOR, side, side, LR_LOADFROMFILE);
        if (!cursor) cursor = (HCURSOR)makeHandle(still, true);
        if (cursor && !SetSystemCursor(cursor, id)) DestroyCursor(cursor);
    }
}

LONG WINAPI onCrash(EXCEPTION_POINTERS*) {
    restoreCursor();
    return EXCEPTION_CONTINUE_SEARCH;
}

// The creation's tray icon, or a little comet in the trail's color.
HICON makeIcon() {
    const int n = 32;
    const fx::Look look = gModel.look();
    fx::Pixels p;
    p.w = p.h = n;
    p.px.assign(n * n, 0);
    trail::Canvas c{p.px.data(), n, n, n, 0, 0};
    if (look.trayIcon) look.trayIcon->draw(c, n / 2.f, n / 2.f, (float)n, 0, 1);
    else trail::capsule(c, 8, 24, 9, 0.6f, 20, 12, 18, 1.f, look.head);
    for (uint32_t& v : p.px) {  // Windows wants straight alpha
        const uint32_t a = v >> 24;
        if (!a) { v = 0; continue; }
        const uint32_t r = std::min<uint32_t>(255, (v >> 16 & 255) * 255 / a),
                       g = std::min<uint32_t>(255, (v >> 8 & 255) * 255 / a),
                       blue = std::min<uint32_t>(255, (v & 255) * 255 / a);
        v = a << 24 | r << 16 | g << 8 | blue;
    }
    HICON icon = makeHandle(p, false);
    return icon ? icon : CopyIcon(LoadIcon(nullptr, IDI_APPLICATION));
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
        wcscpy(nid.szTip, gModel.paused ? L"Cursor Trailblazer (paused)" : L"Cursor Trailblazer");
    }
    Shell_NotifyIconW(action, &nid);
    if (current) DestroyIcon(current);
    current = icon;
}

// Which creations are in use, kept beside the other settings.
struct Slot { const wchar_t* key; std::string Model::*id; int kind; };
const Slot kSlots[3] = {{L"usecolor", &Model::colorId, wk::COLOR},
                        {L"usestyle", &Model::styleId, wk::STYLE},
                        {L"usefull", &Model::fullId, wk::FULL}};

void loadSettings() {
    wchar_t dir[MAX_PATH] = L".";
    GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    swprintf(gIni, MAX_PATH, L"%ls\\CursorTrailblazer.ini", dir);
    auto read = [](const wchar_t* key, int def, int max) {
        int v = (int)GetPrivateProfileIntW(L"trail", key, def, gIni);
        return (v < 0 || v > max) ? def : v;
    };
    gModel.s.style = read(L"style", 0, 1);
    gModel.s.color = read(L"color", 0, trail::kRainbow);
    gModel.s.length = read(L"length", 1, 2);
    gModel.s.size = read(L"size", 1, 2);
    gModel.dot = read(L"dot", 1, 1) != 0;
    gModel.toTray = read(L"tray", 1, 1) != 0;

    // Favorites: "b0".."b7" for the built-in cursors, "u" + id for creations.
    std::vector<wchar_t> list(8192, L'\0');
    GetPrivateProfileStringW(L"trail", L"favorites", L"", list.data(), (DWORD)list.size(), gIni);
    gModel.favorites.clear();
    for (const wchar_t *at = list.data(), *end; *at; at = *end ? end + 1 : end) {
        end = wcschr(at, L',');
        if (!end) end = at + wcslen(at);
        const std::string key = library::utf8(std::wstring(at, end).c_str());
        if (key.size() >= 2 && key.size() <= 40 && (key[0] == 'b' || key[0] == 'u') &&
            std::find(gModel.favorites.begin(), gModel.favorites.end(), key) == gModel.favorites.end())
            gModel.favorites.push_back(key);
    }

    gModel.creations = library::load();
    for (const Slot& slot : kSlots) {
        wchar_t text[64];
        GetPrivateProfileStringW(L"trail", slot.key, L"", text, 64, gIni);
        const wk::Creation* c = gModel.find(library::utf8(text));
        if (c && c->kind == slot.kind) gModel.*slot.id = c->id;
    }
}

void saveSettings() {
    auto write = [](const wchar_t* key, int v) {
        wchar_t buf[16];
        swprintf(buf, 16, L"%d", v);
        WritePrivateProfileStringW(L"trail", key, buf, gIni);
    };
    write(L"style", gModel.s.style);
    write(L"color", gModel.s.color);
    write(L"length", gModel.s.length);
    write(L"size", gModel.s.size);
    write(L"dot", gModel.dot);
    write(L"tray", gModel.toTray);
    for (const Slot& slot : kSlots)
        WritePrivateProfileStringW(L"trail", slot.key, library::wide(gModel.*slot.id).c_str(), gIni);
    std::string favorites;
    for (const std::string& key : gModel.favorites) favorites += (favorites.empty() ? "" : ",") + key;
    if (favorites.size() > 8000) favorites.resize(favorites.rfind(',', 8000));  // far more than anyone ticks
    WritePrivateProfileStringW(L"trail", L"favorites", library::wide(favorites).c_str(), gIni);
}

// Changes the Windows cursor only when something about it changed.
void updateCursor(bool force) {
    static std::string last;
    static std::shared_ptr<const fx::Sprite> picture;  // kept, so its address isn't reused
    const fx::Look look = gModel.look();
    char key[160] = "";
    if (wantsCursor(look))
        std::snprintf(key, sizeof key, "%p %d %.3f %.1f %d %.0f %.0f %.0f %d", (const void*)look.cursorImage.get(),
                      look.base.size, look.cursorScale, look.cursorSpin, (int)look.cursorSpinning,
                      look.head[0], look.head[1], look.head[2], (int)look.rainbow);
    if (force || last != key) applyCursor();
    last = key;
    picture = look.cursorImage;
}

void applySettings() {
    saveSettings();
    engine::set(gModel.look(), gModel.paused);
    updateCursor(false);
    updateTray(NIM_MODIFY);
#ifndef TRAY_ONLY
    window::refresh();
#endif
}

// The command Windows runs at sign-in. The window edition starts in the tray.
void startupCommand(wchar_t* out, size_t n) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
#ifdef TRAY_ONLY
    swprintf(out, n, L"\"%ls\"", path);
#else
    swprintf(out, n, L"\"%ls\" --tray", path);
#endif
}

bool startsWithWindows() {
    return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kAppName, RRF_RT_REG_SZ,
                        nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

void writeStartup(bool enabled) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
    if (enabled) {
        wchar_t command[MAX_PATH + 16];
        startupCommand(command, MAX_PATH + 16);
        RegSetValueExW(key, kAppName, 0, REG_SZ, (const BYTE*)command,
                       (DWORD)((wcslen(command) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, kAppName);
    }
    RegCloseKey(key);
}

// v0.1 registered this file without --tray; add it so sign-in stays quiet.
void upgradeStartup() {
    wchar_t value[MAX_PATH + 16], path[MAX_PATH], old[MAX_PATH + 16];
    DWORD bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kAppName, RRF_RT_REG_SZ, nullptr, value,
                     &bytes) != ERROR_SUCCESS) return;
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    swprintf(old, MAX_PATH + 16, L"\"%ls\"", path);
    if (_wcsicmp(value, old) == 0) writeStartup(true);
}

#ifndef TRAY_ONLY
constexpr ULONG_PTR kFilesMessage = 0x43535452;  // "CSTR": tags a list of files sent to a running copy

bool isCreationFile(const std::wstring& path) {
    std::wstring low = path;
    for (wchar_t& c : low) c = (wchar_t)towlower(c);
    auto ends = [&](const wchar_t* e) {
        const size_t n = wcslen(e);
        return low.size() >= n && low.compare(low.size() - n, n, e) == 0;
    };
    return ends(L".cstr") || ends(L".cstrpak");
}

// The .cstr and .cstrpak files named on the command line, as full paths.
std::vector<std::wstring> fileArguments() {
    std::vector<std::wstring> files;
    int count = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!argv) return files;
    for (int i = 1; i < count && files.size() < (size_t)wk::kMaxPackItems; ++i) {
        if (argv[i][0] == L'-' || !isCreationFile(argv[i])) continue;
        wchar_t full[MAX_PATH * 2];
        const DWORD n = GetFullPathNameW(argv[i], MAX_PATH * 2, full, nullptr);
        files.push_back(n > 0 && n < MAX_PATH * 2 ? std::wstring(full) : std::wstring(argv[i]));
    }
    LocalFree(argv);
    return files;
}

// Sets one registry text value (the default one when `name` is null). True if it changed.
bool setText(const std::wstring& subkey, const wchar_t* name, const std::wstring& value) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return false;
    wchar_t old[2 * MAX_PATH + 64] = L"";
    DWORD bytes = sizeof(old);
    const bool same = RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, old, &bytes) == ERROR_SUCCESS &&
                      value == old;
    if (!same)
        RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(), (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return !same;
}

// Gives .cstr and .cstrpak files their icons and makes a double click open them
// here. Only the current user's settings are touched, and only when they differ.
void registerFileTypes() {
    wchar_t exe[MAX_PATH];
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
    struct Type { const wchar_t *extension, *progId, *title; int icon; };
    const Type types[] = {{L".cstr", L"CursorTrailblazer.Creation", L"Cursor Trailblazer creation", 2},
                          {L".cstrpak", L"CursorTrailblazer.Pack", L"Cursor Trailblazer pack", 3}};
    bool changed = false;
    for (const Type& t : types) {
        const std::wstring classes = L"Software\\Classes\\", id = classes + t.progId;
        changed |= setText(classes + t.extension, nullptr, t.progId);
        changed |= setText(id, nullptr, t.title);
        changed |= setText(id + L"\\DefaultIcon", nullptr, std::wstring(L"\"") + exe + L"\",-" + std::to_wstring(t.icon));
        changed |= setText(id + L"\\shell\\open\\command", nullptr, std::wstring(L"\"") + exe + L"\" \"%1\"");
    }
    if (changed) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

// The Windows "Open" dialog. `filter` is pairs of names and patterns.
std::vector<std::string> openDialog(const wchar_t* filter, bool many) {
    std::vector<wchar_t> buffer(32768, L'\0');
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof(o);
    o.hwndOwner = window::handle();
    o.lpstrFilter = filter;
    o.lpstrFile = buffer.data();
    o.nMaxFile = (DWORD)buffer.size();
    o.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY |
              (many ? OFN_ALLOWMULTISELECT : 0);
    gDialog = true;
    const bool picked = GetOpenFileNameW(&o) != FALSE;
    gDialog = false;
    std::vector<std::string> paths;
    if (!picked) return paths;
    // One file comes as its full path; several as the folder, then each name.
    const std::wstring first = buffer.data();
    const wchar_t* next = buffer.data() + first.size() + 1;
    if (!many || !*next) {
        paths.push_back(library::utf8(first.c_str()));
        return paths;
    }
    for (; *next; next += wcslen(next) + 1) paths.push_back(library::utf8((first + L"\\" + next).c_str()));
    return paths;
}

std::string saveDialog(const std::string& name, bool pack) {
    std::vector<wchar_t> buffer(32768, L'\0');
    const std::wstring suggested = library::wide(name);
    wcsncpy(buffer.data(), suggested.c_str(), buffer.size() - 1);
    OPENFILENAMEW o = {};
    o.lStructSize = sizeof(o);
    o.hwndOwner = window::handle();
    o.lpstrFilter = pack ? L"Cursor Trailblazer pack (*.cstrpak)\0*.cstrpak\0"
                         : L"Cursor Trailblazer creation (*.cstr)\0*.cstr\0";
    o.lpstrDefExt = pack ? L"cstrpak" : L"cstr";
    o.lpstrFile = buffer.data();
    o.nMaxFile = (DWORD)buffer.size();
    o.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    gDialog = true;
    const bool picked = GetSaveFileNameW(&o) != FALSE;
    gDialog = false;
    return picked ? library::utf8(buffer.data()) : std::string();
}
#endif

class App : public Host {
public:
    Model& model() override { return gModel; }
    void apply() override { applySettings(); }
    void toggleStartup() override {
        writeStartup(!startsWithWindows());
        gModel.startup = startsWithWindows();
    }
    void quit() override {
#ifdef TRAY_ONLY
        DestroyWindow(gWnd);
#else
        window::close(true, gWnd);
#endif
    }
    void closeWindow() override {
#ifndef TRAY_ONLY
        window::close(!gModel.toTray, gWnd);
#endif
    }
    void minimizeWindow() override {
#ifndef TRAY_ONLY
        window::minimize();
#endif
    }
    void toggleMaximize() override {
#ifndef TRAY_ONLY
        window::toggleMaximize();
#endif
    }

    std::vector<std::string> pickImage() override {
#ifdef TRAY_ONLY
        return {};
#else
        return openDialog(L"Pictures (PNG, JPG)\0*.png;*.jpg;*.jpeg\0All files\0*.*\0", false);
#endif
    }
    std::vector<std::string> pickImport() override {
#ifdef TRAY_ONLY
        return {};
#else
        return openDialog(L"Creations and packs (*.cstr, *.cstrpak)\0*.cstr;*.cstrpak\0All files\0*.*\0", true);
#endif
    }
    std::string pickSave(const std::string& name, bool pack) override {
#ifdef TRAY_ONLY
        (void)name;
        (void)pack;
        return {};
#else
        return saveDialog(name, pack);
#endif
    }
    long long fileSize(const std::string& path) override { return library::fileSize(library::wide(path)); }
    bool readFile(const std::string& path, size_t most, std::vector<uint8_t>& out) override {
        return library::readFile(library::wide(path), most, out);
    }
    bool writeFile(const std::string& path, const std::vector<uint8_t>& data) override {
        return library::writeFile(library::wide(path), data);
    }
    bool store(const wk::Creation& c) override { return library::store(c); }
    void erase(const std::string& id) override { library::erase(id); }
    std::string newId() override { return library::newId(); }
} gApp;

void openWindow() {
#ifndef TRAY_ONLY
    gModel.startup = startsWithWindows();
    window::open();
#endif
}

HMENU choiceMenu(int base, const wchar_t* const* names, int count, int selected) {
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < count; ++i)
        AppendMenuW(m, MF_STRING, base + i, names[i]);
    if (selected >= 0) CheckMenuRadioItem(m, base, base + count - 1, base + selected, MF_BYCOMMAND);
    return m;
}

// The newest creations of one kind, listed under the built-ins.
void addCreations(HMENU menu, int kind, const std::string& selected) {
    int added = 0;
    for (int i = (int)gModel.creations.size() - 1; i >= 0 && added < 30; --i) {
        const wk::Creation& c = gModel.creations[i];
        if (c.kind != kind) continue;
        if (!added++ && GetMenuItemCount(menu) > 0) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        std::wstring name;
        for (wchar_t ch : library::wide(wk::trimmed(c.name).empty() ? "Untitled" : c.name)) {
            name += ch;
            if (ch == L'&') name += ch;  // a single & would underline the next letter
        }
        AppendMenuW(menu, MF_STRING | (c.id == selected ? MF_CHECKED : 0), ID_CREATION + i, name.c_str());
    }
}

void showMenu() {
    static const wchar_t* styles[] = {L"Glow ribbon", L"Classic dots"};
    static const wchar_t* colors[] = {L"Cyan", L"Pink", L"Gold", L"Purple", L"Green", L"Rainbow"};
    static const wchar_t* lengths[] = {L"Short", L"Medium", L"Long"};
    static const wchar_t* sizes[] = {L"Small", L"Medium", L"Large"};
    HMENU menu = CreatePopupMenu();
    auto sub = [&](const wchar_t* title, HMENU m) { AppendMenuW(menu, MF_POPUP, (UINT_PTR)m, title); };
#ifndef TRAY_ONLY
    AppendMenuW(menu, MF_STRING, ID_OPEN, L"Open");
    SetMenuDefaultItem(menu, ID_OPEN, FALSE);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
#endif
    // A full creation brings its own style and color.
    const bool full = !gModel.fullId.empty();
    HMENU styleMenu = choiceMenu(ID_STYLE, styles, 2, !full && gModel.styleId.empty() ? gModel.s.style : -1);
    HMENU colorMenu = choiceMenu(ID_COLOR, colors, 6, !full && gModel.colorId.empty() ? gModel.s.color : -1);
    addCreations(styleMenu, wk::STYLE, full ? std::string() : gModel.styleId);
    addCreations(colorMenu, wk::COLOR, full ? std::string() : gModel.colorId);
    sub(L"Style", styleMenu);
    sub(L"Color", colorMenu);
    HMENU fullMenu = CreatePopupMenu();
    addCreations(fullMenu, wk::FULL, gModel.fullId);
    if (GetMenuItemCount(fullMenu) > 0) sub(L"Full custom", fullMenu);
    else DestroyMenu(fullMenu);
    sub(L"Length", choiceMenu(ID_LENGTH, lengths, 3, gModel.s.length));
    sub(L"Size", choiceMenu(ID_SIZE, sizes, 3, gModel.s.size));
    AppendMenuW(menu, MF_STRING | (gModel.dot ? MF_CHECKED : 0), ID_DOT, L"Dot cursor");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (gModel.paused ? MF_CHECKED : 0), ID_PAUSE, L"Pause");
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
        if (gDialog) return 0;  // finish with the file dialog first
#ifdef TRAY_ONLY
        if (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP) showMenu();
#else
        if (lp == WM_LBUTTONUP) openWindow();
        else if (lp == WM_RBUTTONUP) showMenu();
#endif
        return 0;
    case WM_OPEN:
        if (!gDialog) openWindow();
        return 0;
#ifndef TRAY_ONLY
    case WM_COPYDATA: {  // another copy was started on a .cstr file and handed it over
        const COPYDATASTRUCT* data = (const COPYDATASTRUCT*)lp;
        if (!data || data->dwData != kFilesMessage || !data->lpData || data->cbData < 4 || data->cbData > 65536)
            return FALSE;
        const wchar_t* text = (const wchar_t*)data->lpData;
        const size_t chars = data->cbData / sizeof(wchar_t);
        std::vector<std::string> paths;
        for (size_t at = 0; at < chars && paths.size() < (size_t)wk::kMaxPackItems;) {
            size_t len = 0;
            while (at + len < chars && text[at + len]) ++len;
            if (!len) break;
            const std::wstring path(text + at, len);
            at += len + 1;
            if (isCreationFile(path)) paths.push_back(library::utf8(path.c_str()));
        }
        if (!paths.empty() && !gDialog) window::openFiles(paths);
        return TRUE;
    }
#endif
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_EXIT) { gApp.quit(); return 0; }
        if (id == ID_OPEN) { openWindow(); return 0; }
        if (id == ID_STARTUP) { gApp.toggleStartup(); return 0; }
        if (id >= ID_CREATION) {
            if (id - ID_CREATION >= (int)gModel.creations.size()) return 0;
            const wk::Creation& c = gModel.creations[id - ID_CREATION];
            if (c.kind == wk::COLOR) gModel.colorId = c.id;
            if (c.kind == wk::STYLE) gModel.styleId = c.id;
            if (c.kind == wk::FULL) gModel.fullId = c.id;
            else gModel.fullId.clear();
        } else if (id == ID_PAUSE) {
            gModel.paused = !gModel.paused;
        } else if (id == ID_DOT) {
            gModel.dot = !gModel.dot;
        } else if (id >= ID_SIZE) {
            gModel.s.size = id - ID_SIZE;
        } else if (id >= ID_LENGTH) {
            gModel.s.length = id - ID_LENGTH;
        } else if (id >= ID_COLOR) {
            gModel.s.color = id - ID_COLOR;
            gModel.colorId.clear();
            gModel.fullId.clear();
        } else if (id >= ID_STYLE) {
            gModel.s.style = id - ID_STYLE;
            gModel.styleId.clear();
            gModel.fullId.clear();
        }
        applySettings();
        return 0;
    }
    case WM_DISPLAYCHANGE: updateCursor(true); break;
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

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int) {
    bool quiet = wcsstr(args, L"--tray") != nullptr;
    CreateMutexW(nullptr, FALSE, L"Local\\CursorTrailblazerSingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
#ifndef TRAY_ONLY
        if (HWND other = FindWindowW(kClass, nullptr)) {
            DWORD process = 0;
            GetWindowThreadProcessId(other, &process);
            AllowSetForegroundWindow(process);
            const std::vector<std::wstring> files = fileArguments();
            if (!files.empty()) {  // hand the files to the running copy
                std::wstring joined;
                for (const std::wstring& f : files) joined += f + L'\0';
                joined += L'\0';
                COPYDATASTRUCT data = {kFilesMessage, (DWORD)(joined.size() * sizeof(wchar_t)), (void*)joined.data()};
                DWORD_PTR result = 0;
                SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 3000, &result);
            } else {
                PostMessageW(other, WM_OPEN, 0, 0);
            }
            return 0;
        }
#endif
        if (!quiet)
            MessageBoxW(nullptr,
                        L"Cursor Trailblazer is already running.\n\n"
                        L"To switch versions, exit it from its tray icon first.",
                        L"Cursor Trailblazer", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    // Use real pixel coordinates on scaled and mixed-DPI displays.
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    using SetCtx = BOOL(WINAPI*)(HANDLE);
    auto setCtx = (SetCtx)(void*)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
    if (!setCtx || !setCtx((HANDLE)-4)) SetProcessDPIAware();
    HDC screen = GetDC(nullptr);
    gScale = GetDeviceCaps(screen, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, screen);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // the file dialogs expect it
    // GDI+ reads the pictures inside creations.
    Gdiplus::GdiplusStartupInput gdiplus;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &gdiplus, nullptr);
    gModel.art.decode = images::decode;

    loadSettings();
    upgradeStartup();
#ifndef TRAY_ONLY
    registerFileTypes();
#endif
    gModel.startup = startsWithWindows();

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);
    gWnd = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, kAppName, WS_POPUP, 0, 0, 0, 0,
                           nullptr, nullptr, inst, nullptr);
    if (!gWnd) return 1;
    engine::set(gModel.look(), gModel.paused);
    if (!engine::start(inst, gScale)) return 1;
    gTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    updateTray(NIM_ADD);
    SetUnhandledExceptionFilter(onCrash);
    updateCursor(true);  // also repairs a cursor left behind by a forced close

#ifndef TRAY_ONLY
    if (!window::init(inst, gApp, gScale)) {
        MessageBoxW(nullptr, L"The app window could not be created. The tray menu still works.",
                    L"Cursor Trailblazer", MB_OK | MB_ICONWARNING);
    } else {
        std::vector<std::string> opened;
        for (const std::wstring& f : fileArguments()) opened.push_back(library::utf8(f.c_str()));
        if (!opened.empty()) {  // started by a double click on a .cstr or .cstrpak
            gModel.startup = startsWithWindows();
            window::openFiles(opened);
        } else if (!quiet) {
            openWindow();
        }
    }
#endif

    MSG msg;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
#ifndef TRAY_ONLY
                window::shutdown();
#endif
                engine::stop();
                DeleteFileW((library::folder() + L"\\cursor.ani").c_str());
                Gdiplus::GdiplusShutdown(token);
                CoUninitialize();
                return 0;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        int wait = -1;
#ifndef TRAY_ONLY
        wait = window::frame();
#endif
        // Sleeps until there is input or the next frame is due.
        MsgWaitForMultipleObjects(0, nullptr, FALSE, wait < 0 ? INFINITE : (DWORD)wait, QS_ALLINPUT);
    }
}
