// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_simsun.h"
#include <cstring>
#include <CoreText/CoreText.h>
#include <CoreGraphics/CoreGraphics.h>

// Use the installed font's outlines between and beyond the bitmap sizes.
// No registration with macOS and no host font substitution. The renderer
// consumes one packed 1-bit cell at a time, just like the embedded strikes.
namespace HostSimSunMac {
using namespace HostSimSun;
constexpr U MaxSize = 96;
struct Cache {
    CTFontRef face = nullptr;
    CGColorSpaceRef gray = nullptr;
    struct Slot {
        U id = 0, size = 0;
        unsigned char bits[MaxSize * MaxSize / 8]{};
    } cells[256];
    ~Cache() {
        if (face) CFRelease(face);
        if (gray) CGColorSpaceRelease(gray);
    }
    bool Open() {
        if (face) return gray != nullptr;
        CFDataRef data = CFDataCreate(nullptr, font.data(), font.size());
        if (!data) return false;
        CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
        CFRelease(data);
        if (!provider) return false;
        CGFontRef cg = CGFontCreateWithDataProvider(provider);
        CGDataProviderRelease(provider);
        if (!cg) return false;
        face = CTFontCreateWithGraphicsFont(cg, 1.0, nullptr, nullptr);
        CGFontRelease(cg);
        if (!face) return false;
        gray = CGColorSpaceCreateDeviceGray();
        return gray != nullptr;
    }
    Glyph Raster(U id, U size) {
        Slot &slot = cells[(id * 31 + size) % 256];
        if (slot.id == id && slot.size == size) return {slot.bits, size};
        CGPathRef outline = CTFontCreatePathForGlyph(face, CGGlyph(id), nullptr);
        if (!outline) return {};
        unsigned char pixels[MaxSize * MaxSize]{};
        CGContextRef ctx = CGBitmapContextCreate(pixels, size, size, 8, MaxSize, gray, kCGImageAlphaNone);
        if (!ctx) { CGPathRelease(outline); return {}; }
        CGContextSetGrayFillColor(ctx, 1, 1);
        CGContextTranslateCTM(ctx, 0, CTFontGetDescent(face) * size);
        CGContextScaleCTM(ctx, size, size);
        CGContextAddPath(ctx, outline);
        CGContextFillPath(ctx);
        CGPathRelease(outline);
        CGContextRelease(ctx);
        slot.id = id;
        slot.size = size;
        memset(slot.bits, 0, sizeof slot.bits);
        for (U y = 0; y < size; ++y)
            for (U x = 0; x < size; ++x) {
                const U bit = y * size + x;
                if (pixels[y * MaxSize + x] >= (size < 32 ? 72 : 112))
                    slot.bits[bit / 8] |= 0x80 >> (bit & 7);
            }
        return {slot.bits, size};
    }
};
inline Glyph LookupAtSize(U code, U height) {
    const Glyph bitmap = HostSimSun::Lookup(code, height);
    if (bitmap.size == height || height < 8) return bitmap;
    const U id = glyphIds[code & 65535];
    if (!id) return bitmap;
    static Cache cache;
    if (!cache.Open()) return bitmap;
    const Glyph scaled = cache.Raster(id, height > MaxSize ? MaxSize : height);
    return scaled.bits ? scaled : bitmap;
}
}
