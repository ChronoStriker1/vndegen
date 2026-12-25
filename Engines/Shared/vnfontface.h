#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#if __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#else
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H
#endif

namespace vnfont {

struct FontSource {
    std::vector<uint8_t> data;
    int face = 0;
};

#if __APPLE__

class Face {
public:
    explicit Face(const FontSource *src) {
        if (!src) return;
        CFDataRef data = CFDataCreate(nullptr, src->data.data(), CFIndex(src->data.size()));
        CFArrayRef list = CTFontManagerCreateFontDescriptorsFromData(data);
        CFRelease(data);
        if (!list) return;
        CFIndex n = CFArrayGetCount(list);
        if (n > 0) {
            descriptor_ = static_cast<CTFontDescriptorRef>(CFArrayGetValueAtIndex(list, std::min<CFIndex>(src->face, n - 1)));
            CFRetain(descriptor_);
        }
        CFRelease(list);
    }
    ~Face() {
        for (auto &[k, f] : fonts_)
            if (f) CFRelease(f);
        for (auto &[k, f] : hiragino_)
            if (f) CFRelease(f);
        if (descriptor_) CFRelease(descriptor_);
    }
    Face(const Face &) = delete;
    Face &operator=(const Face &) = delete;

    bool ok() const { return descriptor_ != nullptr; }

    template <typename Glyph>
    bool glyph(uint32_t cp, int px, bool bold, Glyph &out) {
        UniChar chars[2];
        CFIndex n = 1;
        if (cp >= 0x10000) {
            chars[0] = UniChar(0xD800 + ((cp - 0x10000) >> 10));
            chars[1] = UniChar(0xDC00 + ((cp - 0x10000) & 0x3FF));
            n = 2;
        } else {
            chars[0] = UniChar(cp);
        }
        CGGlyph glyphs[2] = {0, 0};
        CTFontRef font = fontFor(px), h = hiraginoFor(px), use = nullptr, fallback = nullptr;
        if (font && CTFontGetGlyphsForCharacters(font, chars, glyphs, n) && glyphs[0]) use = font;
        if (!use && h && CTFontGetGlyphsForCharacters(h, chars, glyphs, n) && glyphs[0]) use = h;
        CTFontRef base = font ? font : h;
        if (!use && base) {
            CFStringRef s = CFStringCreateWithCharacters(nullptr, chars, n);
            fallback = CTFontCreateForString(base, s, CFRangeMake(0, n));
            CFRelease(s);
            if (fallback && CTFontGetGlyphsForCharacters(fallback, chars, glyphs, n) && glyphs[0]) use = fallback;
        }
        if (!use) {
            if (fallback) CFRelease(fallback);
            return false;
        }
        CGSize adv;
        CTFontGetAdvancesForGlyphs(use, kCTFontOrientationHorizontal, glyphs, &adv, 1);
        CGRect box = CTFontGetBoundingRectsForGlyphs(use, kCTFontOrientationHorizontal, glyphs, nullptr, 1);
        int pad = bold ? 2 : 1;
        out.left = int(std::floor(box.origin.x)) - pad;
        int bottom = int(std::floor(box.origin.y)) - pad;
        out.w = int(std::ceil(box.origin.x + box.size.width)) + pad - out.left;
        out.top = int(std::ceil(box.origin.y + box.size.height)) + pad;
        out.h = out.top - bottom;
        out.advance = int(std::lround(adv.width));
        out.coverage.assign(size_t(std::max(0, out.w)) * std::max(0, out.h), 0);
        if (out.w > 0 && out.h > 0) {
            CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
            CGContextRef ctx = CGBitmapContextCreate(out.coverage.data(), size_t(out.w), size_t(out.h), 8,
                                                     size_t(out.w), gray, kCGImageAlphaNone);
            CGColorSpaceRelease(gray);
            CGContextSetGrayFillColor(ctx, 1, 1);
            if (bold) {
                CGContextSetTextDrawingMode(ctx, kCGTextFillStroke);
                CGContextSetGrayStrokeColor(ctx, 1, 1);
                CGContextSetLineWidth(ctx, std::max(1.0, px / 24.0));
            }
            CGPoint pos = CGPointMake(-out.left, -bottom);
            CTFontDrawGlyphs(use, glyphs, &pos, 1, ctx);
            CGContextRelease(ctx);
        }
        if (fallback) CFRelease(fallback);
        return true;
    }

    int ascent(int px) {
        CTFontRef f = fontFor(px);
        if (!f) f = hiraginoFor(px);
        return f ? int(std::lround(CTFontGetAscent(f))) : px * 86 / 100;
    }

private:
    CTFontRef fontFor(int px) {
        if (!descriptor_) return nullptr;
        auto it = fonts_.find(px);
        if (it != fonts_.end()) return it->second;
        return fonts_[px] = CTFontCreateWithFontDescriptor(descriptor_, px, nullptr);
    }
    CTFontRef hiraginoFor(int px) {
        auto it = hiragino_.find(px);
        if (it != hiragino_.end()) return it->second;
        return hiragino_[px] = CTFontCreateWithName(CFSTR("HiraginoSans-W3"), px, nullptr);
    }
    CTFontDescriptorRef descriptor_ = nullptr;
    std::map<int, CTFontRef> fonts_, hiragino_;
};

#else

inline FT_Library library() {
    static FT_Library lib = [] {
        FT_Library l = nullptr;
        FT_Init_FreeType(&l);
        return l;
    }();
    return lib;
}

class Face {
public:
    explicit Face(const FontSource *src) {
        if (src) {
            src_ = *src;
            if (FT_New_Memory_Face(library(), src_.data.data(), FT_Long(src_.data.size()), src_.face, &face_)) face_ = nullptr;
        }
    }
    explicit Face(FontSource &&src) : src_(std::move(src)) {
        if (FT_New_Memory_Face(library(), src_.data.data(), FT_Long(src_.data.size()), src_.face, &face_)) face_ = nullptr;
    }
    ~Face() {
        if (face_) FT_Done_Face(face_);
    }
    Face(const Face &) = delete;
    Face &operator=(const Face &) = delete;

    bool ok() const { return face_ != nullptr; }

    template <typename Glyph>
    bool glyph(uint32_t cp, int px, bool bold, Glyph &out) {
        if (!face_) return false;
        FT_UInt index = FT_Get_Char_Index(face_, cp);
        if (!index) return false;
        FT_Set_Pixel_Sizes(face_, 0, FT_UInt(px));
        if (FT_Load_Glyph(face_, index, FT_LOAD_NO_BITMAP)) return false;
        if (bold) FT_GlyphSlot_Embolden(face_->glyph);
        if (FT_Render_Glyph(face_->glyph, FT_RENDER_MODE_NORMAL)) return false;
        const FT_Bitmap &b = face_->glyph->bitmap;
        if (b.pixel_mode != FT_PIXEL_MODE_GRAY) return false;
        out.w = int(b.width);
        out.h = int(b.rows);
        out.left = face_->glyph->bitmap_left;
        out.top = face_->glyph->bitmap_top;
        out.advance = int(face_->glyph->advance.x >> 6);
        out.coverage.resize(size_t(out.w) * out.h);
        for (int y = 0; y < out.h; y++)
            std::memcpy(out.coverage.data() + size_t(y) * out.w, b.buffer + ptrdiff_t(y) * b.pitch, size_t(out.w));
        return true;
    }

    int ascent(int px) {
        if (!face_) return px * 86 / 100;
        FT_Set_Pixel_Sizes(face_, 0, FT_UInt(px));
        return int(face_->size->metrics.ascender >> 6);
    }

private:
    FontSource src_;
    FT_Face face_ = nullptr;
};

#endif

}
