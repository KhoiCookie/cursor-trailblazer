// The creations saved on this PC, one .cstr file each, in
// %APPDATA%\CursorTrailblazer\library. Also the small file helpers around it.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <utility>
#include "creation.h"

namespace library {

inline std::wstring wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)std::max(n, 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}
inline std::string utf8(const wchar_t* s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string out((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], n, nullptr, nullptr);
    return out;
}

// %APPDATA%\CursorTrailblazer, made if it isn't there yet.
inline std::wstring folder() {
    wchar_t appData[MAX_PATH] = L".";
    GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH);
    const std::wstring dir = std::wstring(appData) + L"\\CursorTrailblazer";
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW((dir + L"\\library").c_str(), nullptr);
    return dir;
}

inline long long fileSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return -1;
    return (long long)info.nFileSizeHigh << 32 | info.nFileSizeLow;
}

// Reads at most `most` bytes from the start of a file.
inline bool readFile(const std::wstring& path, size_t most, std::vector<uint8_t>& out) {
    const long long size = fileSize(path);
    if (size < 0) return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    out.resize((size_t)std::min<unsigned long long>((unsigned long long)size, most));
    DWORD got = 0;
    const bool ok = out.empty() || ReadFile(file, out.data(), (DWORD)out.size(), &got, nullptr);
    CloseHandle(file);
    out.resize(ok ? got : 0);
    return ok;
}

// Writes beside the target first, so a failure never leaves half a file.
inline bool writeFile(const std::wstring& path, const std::vector<uint8_t>& data) {
    const std::wstring part = path + L".part";
    HANDLE file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    bool ok = data.empty() || (WriteFile(file, data.data(), (DWORD)data.size(), &wrote, nullptr) &&
                               wrote == data.size());
    ok = CloseHandle(file) && ok;
    ok = ok && MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(part.c_str());
    return ok;
}

// Ids are the moment of creation, so sorting them puts creations in order.
inline std::string newId() {
    static unsigned long long last = 0;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    unsigned long long v = (unsigned long long)now.dwHighDateTime << 32 | now.dwLowDateTime;
    if (v <= last) v = last + 1;
    last = v;
    char text[24];
    std::snprintf(text, sizeof text, "%016llx", v);
    return text;
}

inline std::wstring pathFor(const std::string& id) { return folder() + L"\\library\\" + wide(id) + L".cstr"; }

inline bool store(const wk::Creation& c) { return !c.id.empty() && writeFile(pathFor(c.id), wk::save(c)); }
inline void erase(const std::string& id) {
    if (!id.empty()) DeleteFileW(pathFor(id).c_str());
}

// Everything in the folder that still reads as a creation, oldest first.
inline std::vector<wk::Creation> load() {
    std::vector<wk::Creation> out;
    const std::wstring dir = folder() + L"\\library\\";
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW((dir + L"*.cstr").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring name = found.cFileName;
        if (name.size() <= 5 || _wcsicmp(name.c_str() + name.size() - 5, L".cstr") != 0) continue;
        const long long size = fileSize(dir + name);
        std::vector<uint8_t> data;
        std::vector<wk::Creation> items;
        std::string why;
        if (size < 0 || (size_t)size > wk::kMaxFileBytes || !readFile(dir + name, (size_t)size, data)) continue;
        if (!wk::loadAny(data, items, why) || items.size() != 1) continue;
        items[0].id = utf8(name.substr(0, name.size() - 5).c_str());
        out.push_back(std::move(items[0]));
    } while (FindNextFileW(find, &found));
    FindClose(find);
    std::sort(out.begin(), out.end(), [](const wk::Creation& a, const wk::Creation& b) { return a.id < b.id; });
    return out;
}

}  // namespace library
