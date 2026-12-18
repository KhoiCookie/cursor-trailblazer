// Decodes the PNG and JPG pictures inside creations, using GDI+.
// GDI+ has to be running (see main.cpp).
#pragma once
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <cstring>
#include <vector>
#include <cstdint>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>
#include "effects.h"

namespace images {

inline bool decode(const std::vector<uint8_t>& bytes, fx::Pixels& out) {
    if (bytes.empty() || bytes.size() > wk::kMaxImageBytes) return false;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
    if (!memory) return false;
    void* target = GlobalLock(memory);
    if (!target) {
        GlobalFree(memory);
        return false;
    }
    std::memcpy(target, bytes.data(), bytes.size());
    GlobalUnlock(memory);
    IStream* stream = nullptr;
    if (CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK) {  // the stream now owns the memory
        GlobalFree(memory);
        return false;
    }
    bool ok = false;
    {
        Gdiplus::Bitmap bitmap(stream);
        const UINT w = bitmap.GetWidth(), h = bitmap.GetHeight();
        if (bitmap.GetLastStatus() == Gdiplus::Ok && w && h && w <= (UINT)wk::kMaxImageSide &&
            h <= (UINT)wk::kMaxImageSide) {
            Gdiplus::Rect all(0, 0, (INT)w, (INT)h);
            Gdiplus::BitmapData data;
            if (bitmap.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
                out.w = (int)w;
                out.h = (int)h;
                out.px.resize((size_t)w * h);
                for (UINT y = 0; y < h; ++y)
                    std::memcpy(out.px.data() + (size_t)y * w, (const BYTE*)data.Scan0 + (INT_PTR)y * data.Stride,
                                (size_t)w * 4);
                bitmap.UnlockBits(&data);
                ok = true;
            }
        }
    }
    stream->Release();
    return ok;
}

}  // namespace images
