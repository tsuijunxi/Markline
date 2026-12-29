#pragma once

#include "FontData.h"
#include "hb.h"
#include "hb-ot.h"
#include <native_drawing/drawing_font.h>
#include <native_drawing/drawing_font_mgr.h>
#include <native_drawing/drawing_path.h>
#include <native_drawing/drawing_rect.h>
#include <native_drawing/drawing_typeface.h>
#include <native_drawing/drawing_text_font_descriptor.h>
#include <native_drawing/drawing_text_typography.h>
#include <bitset>
#include <cmath>
#include <cstring>
#include <mutex>

namespace md {
namespace harmony_fonts {

using TypefacePtr = std::unique_ptr<OH_Drawing_Typeface, decltype(&OH_Drawing_TypefaceDestroy)>;

// Color strikes have no reliable vector outline. Only share a known,
// unambiguous installed family backed by the very same file as HarfBuzz.
struct EmojiFamily {
    const char* path;
    const char* family;
    const char* sequence;

    static const EmojiFamily* forFile(const char* path) {
        static const EmojiFamily families[] = {
            {"/system/fonts/HMOSColorEmojiCompat.ttf", "HMOS Color Emoji", u8"👩‍💻"},
            {"/system/fonts/HMOSColorEmojiFlags.ttf", "HMOS Color Emoji Flags", u8"🇨🇳"}
        };
        for (const auto& item : families)
            if (std::strcmp(item.path, path) == 0) return &item;
        return nullptr;
    }

    bool identifies(hb_face_t* layout) const {
        if (!hb_ot_color_has_png(layout)) return false;
        char name[128]{};
        unsigned length = sizeof(name) - 1;
        auto full = hb_ot_name_get_utf8(layout, HB_OT_NAME_ID_POSTSCRIPT_NAME,
                                       HB_LANGUAGE_INVALID, &length, name);
        if (!length || length != full) return false;

        auto* query = OH_Drawing_CreateFontDescriptor();
        if (!query) return false;
        // The descriptor owns its default strings. Restore the borrowed field
        // before destruction, even if the lookup returned no candidates.
        auto* previous = query->fontFamily;
        query->fontFamily = const_cast<char*>(family);
        size_t count = 0;
        auto* found = OH_Drawing_MatchFontDescriptors(query, &count);
        query->fontFamily = previous;
        OH_Drawing_DestroyFontDescriptor(query);
        if (!found) return false;
        const bool ok = count == 1 && found->path && found->fontFamily && found->postScriptName &&
            std::strcmp(found->path, path) == 0 && std::strcmp(found->fontFamily, family) == 0 &&
            std::strcmp(found->postScriptName, name) == 0;
        OH_Drawing_DestroyFontDescriptors(found, count);
        return ok;
    }
};

// A system name alone does not identify a font. Even the same letter can
// have different IDs in two system faces. Compare the whole nominal cmap
// once and check metrics of actual shaped IDs (including substitutions).
class FontIdentity {
    std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)> source_{nullptr, hb_font_destroy};
    std::unique_ptr<OH_Drawing_Font, decltype(&OH_Drawing_FontDestroy)> font_{
        OH_Drawing_FontCreate(), OH_Drawing_FontDestroy};
    std::bitset<65536> checked_;
    bool bitmap_ = false;

    bool checkSequence(const char* sequence) {
        std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)> buffer(hb_buffer_create(), hb_buffer_destroy);
        hb_buffer_add_utf8(buffer.get(), sequence, -1, 0, -1);
        hb_buffer_guess_segment_properties(buffer.get());
        hb_shape(source_.get(), buffer.get(), nullptr, 0);
        unsigned count = 0;
        auto* info = hb_buffer_get_glyph_infos(buffer.get(), &count);
        return hb_buffer_allocation_successful(buffer.get()) && count == 1 && info && accept(info->codepoint);
    }

    bool checkBitmap(uint16_t id, float width) const {
        if (id >= hb_face_get_glyph_count(hb_font_get_face(source_.get()))) return false;
        // A CBDT strike can round the hmtx advance. Native Drawing reports
        // its strike width in design units. Check the same bitmap's extent.
        hb_glyph_extents_t box{};
        if (!std::isfinite(width) || !hb_font_get_glyph_extents(source_.get(), id, &box) ||
            box.width <= 0 || box.height >= 0 || std::abs(width - box.width) >= 0.5f) return false;
        std::unique_ptr<hb_blob_t, decltype(&hb_blob_destroy)> png(
            hb_ot_color_glyph_reference_png(source_.get(), id), hb_blob_destroy);
        unsigned size = 0;
        auto* bytes = hb_blob_get_data(png.get(), &size);
        return size >= 33 && bytes && std::memcmp(bytes, "\x89PNG\r\n\x1a\n", 8) == 0;
    }

    bool sameCmap(hb_face_t* face) const {
        std::unique_ptr<hb_set_t, decltype(&hb_set_destroy)> codes(hb_set_create(), hb_set_destroy);
        hb_face_collect_unicodes(face, codes.get());
        if (!hb_set_allocation_successful(codes.get()) || hb_set_is_empty(codes.get())) return false;
        hb_codepoint_t cp = HB_SET_VALUE_INVALID;
        uint32_t batch[256];
        uint16_t ids[256];
        for (;;) {
            unsigned n = 0;
            while (n < 256 && hb_set_next(codes.get(), &cp)) batch[n++] = cp;
            if (!n) return true;
            if (OH_Drawing_FontTextToGlyphs(font_.get(), batch, n * sizeof(uint32_t),
                    TEXT_ENCODING_UTF32, ids, n) != n) return false;
            for (unsigned i = 0; i < n; ++i) {
                hb_codepoint_t expected = 0;
                if (!hb_font_get_nominal_glyph(source_.get(), batch[i], &expected) ||
                    !expected || expected != ids[i]) return false;
            }
            if (n < 256) return true;
        }
    }

public:
    // data belongs to the enclosing MappedFont, which outlives this check.
    bool matches(const FontData& data, OH_Drawing_Typeface* face, const char32_t* probes,
                 const EmojiFamily* emoji = nullptr) {
        if (!probes || !face || !font_ || data.empty() || data.size() > UINT32_MAX) return false;
        std::unique_ptr<hb_blob_t, decltype(&hb_blob_destroy)> blob(hb_blob_create(
            reinterpret_cast<const char*>(data.data()), static_cast<unsigned>(data.size()),
            HB_MEMORY_MODE_READONLY, nullptr, nullptr), hb_blob_destroy);
        std::unique_ptr<hb_face_t, decltype(&hb_face_destroy)> layout(hb_face_create(blob.get(), 0), hb_face_destroy);
        if (!hb_face_get_glyph_count(layout.get())) return false;
        if (emoji && !emoji->identifies(layout.get())) return false;
        bitmap_ = emoji != nullptr;
        checked_.reset();
        source_.reset(hb_font_create(layout.get()));
        hb_ot_font_set_funcs(source_.get());
        OH_Drawing_FontSetTypeface(font_.get(), face);
        OH_Drawing_FontSetTextSize(font_.get(), hb_face_get_upem(layout.get()));
        OH_Drawing_FontSetSubpixel(font_.get(), true);
        OH_Drawing_FontSetLinearText(font_.get(), true);
        if (!sameCmap(layout.get())) return false;
        if (emoji && !checkSequence(emoji->sequence)) return false;
        for (auto p = probes; *p; ++p) {
            hb_codepoint_t id = 0;
            if (!hb_font_get_nominal_glyph(source_.get(), *p, &id) || !accept(id)) return false;
        }
        return true;
    }

    bool accept(uint32_t id) {
        if (!id || id > UINT16_MAX || !source_) return false;
        if (checked_[id]) return true;
        const uint16_t glyph = static_cast<uint16_t>(id);
        float width = -1;
        OH_Drawing_FontGetWidths(font_.get(), &glyph, 1, &width);
        if (bitmap_) {
            if (!checkBitmap(glyph, width)) return false;
            checked_.set(id);
            return true;
        }
        hb_glyph_extents_t box{};
        // Drawing quantizes outlines. Require agreement to the nearest design unit.
        auto same = [](float a, int b) { return std::isfinite(a) && std::abs(a - b) < 0.5f; };
        if (!same(width, hb_font_get_glyph_h_advance(source_.get(), id)) ||
            !hb_font_get_glyph_extents(source_.get(), id, &box)) return false;
        std::unique_ptr<OH_Drawing_Path, decltype(&OH_Drawing_PathDestroy)> path(
            OH_Drawing_PathCreate(), OH_Drawing_PathDestroy);
        std::unique_ptr<OH_Drawing_Rect, decltype(&OH_Drawing_RectDestroy)> bounds(
            OH_Drawing_RectCreate(0, 0, 0, 0), OH_Drawing_RectDestroy);
        if (!path || !bounds ||
            OH_Drawing_FontGetPathForGlyph(font_.get(), glyph, path.get()) != OH_DRAWING_SUCCESS) return false;
        OH_Drawing_PathGetBounds(path.get(), bounds.get());
        if (!same(OH_Drawing_RectGetLeft(bounds.get()), box.x_bearing) ||
            !same(OH_Drawing_RectGetRight(bounds.get()), box.x_bearing + box.width) ||
            !same(OH_Drawing_RectGetTop(bounds.get()), -box.y_bearing) ||
            !same(OH_Drawing_RectGetBottom(bounds.get()), -box.y_bearing - box.height)) return false;
        checked_.set(id);
        return true;
    }
};

class DrawingFaces {
    const char* path_;
    TypefacePtr original_{nullptr, OH_Drawing_TypefaceDestroy};
    TypefacePtr candidate_{nullptr, OH_Drawing_TypefaceDestroy};
    std::mutex mutex_;
    std::unique_ptr<FontIdentity> check_;

public:
    DrawingFaces(const char* path, const FontData& data) : path_(path) {
        const bool sc = std::strcmp(path, "/system/fonts/HarmonyOS_Sans_SC.ttf") == 0;
        const bool latin = std::strcmp(path, "/system/fonts/HarmonyOS_Sans.ttf") == 0;
        const auto* emoji = EmojiFamily::forFile(path);
        if (!sc && !latin && !emoji) return;
        std::unique_ptr<OH_Drawing_FontMgr, decltype(&OH_Drawing_FontMgrDestroy)> manager(
            OH_Drawing_FontMgrCreate(), OH_Drawing_FontMgrDestroy);
        if (!manager) return;
        OH_Drawing_FontStyleStruct regular{FONT_WEIGHT_400, FONT_WIDTH_NORMAL, FONT_STYLE_NORMAL};
        const char* family = emoji ? emoji->family : (sc ? "HarmonyOS Sans SC" : "HarmonyOS-Sans");
        TypefacePtr face(OH_Drawing_FontMgrMatchFamilyStyle(manager.get(), family, regular),
                         OH_Drawing_TypefaceDestroy);
        if (!face) return;
        auto check = std::make_unique<FontIdentity>();
        // Regional indicators form flags in pairs. The shaped sequence
        // above checks the final flag glyph, not a standalone indicator.
        const char32_t* probes = sc ? U"中国风。" : (latin ? U"AaW0" : U"");
        if (!check->matches(data, face.get(), probes, emoji)) return;
        candidate_ = std::move(face);
        check_ = std::move(check);
    }

    // A borrowed face stays alive for earlier blobs even if a later run fails.
    // Opening a file face during validation can itself allocate a custom font.
    template<class Glyphs>
    OH_Drawing_Typeface* select(const Glyphs& glyphs) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (check_) {
            for (const auto& glyph : glyphs) {
                if (!check_->accept(glyph.glyphId)) { check_.reset(); break; }
            }
            if (check_) return candidate_.get();
        }
        if (!original_) original_.reset(OH_Drawing_TypefaceCreateFromFile(path_, 0));
        return original_.get();
    }
};

} // namespace harmony_fonts
} // namespace md
