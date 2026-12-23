//
//  HarfBuzz.cpp
//  Markline
//
//  Created by tsuijunxi on 11/06/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzz.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>

#include "hb.h"
#include "hb-ot.h"

namespace md { namespace adapters {

struct HarfBuzzFace {
    std::shared_ptr<const FontData> data;
    unsigned int index;
    bool applyFontTracking;
    hb_face_t* value;
    mutable std::once_flag coverageInit;
    mutable hb_font_t* coverageFont = nullptr;

    HarfBuzzFace(std::shared_ptr<const FontData> bytes, unsigned int faceIndex, hb_face_t* face, bool tracking)
        : data(std::move(bytes)), index(faceIndex), applyFontTracking(tracking), value(face) {}
    ~HarfBuzzFace() {
        if (coverageFont) hb_font_destroy(coverageFont);
        hb_face_destroy(value);
    }
};

namespace {

struct BlobDeleter {
    void operator()(hb_blob_t* value) const { if (value) hb_blob_destroy(value); }
};
struct FaceDeleter {
    void operator()(hb_face_t* value) const { if (value) hb_face_destroy(value); }
};
struct FontDeleter {
    void operator()(hb_font_t* value) const { if (value) hb_font_destroy(value); }
};
struct BufferDeleter {
    void operator()(hb_buffer_t* value) const { if (value) hb_buffer_destroy(value); }
};
struct DrawFuncsDeleter {
    void operator()(hb_draw_funcs_t* value) const { if (value) hb_draw_funcs_destroy(value); }
};
using Blob = std::unique_ptr<hb_blob_t, BlobDeleter>;
using Face = std::unique_ptr<hb_face_t, FaceDeleter>;
using Font = std::unique_ptr<hb_font_t, FontDeleter>;
using Buffer = std::unique_ptr<hb_buffer_t, BufferDeleter>;
using DrawFuncs = std::unique_ptr<hb_draw_funcs_t, DrawFuncsDeleter>;

struct FontHandle {
    // Keep the backing bytes alive until all HB objects have been destroyed.
    std::shared_ptr<const HarfBuzzFace> retainedFace;
    Blob blob{nullptr};
    Face face{nullptr};
    Font font{nullptr};
};

class PlatformGlyphMetrics final {
public:
    static void install(hb_font_t* font, const std::vector<double>* advances) {
        static hb_font_funcs_t* functions = [] {
            hb_font_funcs_t* value = hb_font_funcs_create();
            hb_font_funcs_set_glyph_h_advance_func(value, advance, nullptr, nullptr);
            hb_font_funcs_make_immutable(value);
            return value;
        }();
        hb_font_set_funcs(font, functions, const_cast<std::vector<double>*>(advances), nullptr);
    }

private:
    static hb_position_t advance(hb_font_t* font, void* data, hb_codepoint_t glyph, void*) {
        const auto& advances = *static_cast<const std::vector<double>*>(data);
        return glyph < advances.size() ? static_cast<hb_position_t>(advances[glyph] * 64.0 + 0.5)
                                      : hb_font_get_glyph_h_advance(hb_font_get_parent(font), glyph);
    }
};

// A per-face table view preserves original font bytes and all shaping tables.
// Hosts whose default text style has no font tracking can suppress only trak.
hb_face_t* withoutFontTracking(hb_face_t* face) {
    return hb_face_create_for_tables([](hb_face_t*, hb_tag_t tag, void* data) -> hb_blob_t* {
        if (tag == HB_TAG('t', 'r', 'a', 'k')) return hb_blob_get_empty();
        return hb_face_reference_table(static_cast<hb_face_t*>(data), tag);
    }, hb_face_reference(face), [](void* data) { hb_face_destroy(static_cast<hb_face_t*>(data)); });
}

FontHandle makeFont(const uint8_t* data, size_t size, unsigned int faceIndex,
                    const std::shared_ptr<const HarfBuzzFace>& retainedFace = nullptr, bool applyFontTracking = true) {
    FontHandle result;
    if (retainedFace && (!retainedFace->data || (retainedFace->data->data() == data &&
        retainedFace->data->size() == size)) && retainedFace->index == faceIndex &&
        retainedFace->applyFontTracking == applyFontTracking) {
        result.retainedFace = retainedFace;
        result.face.reset(hb_face_reference(retainedFace->value));
    } else {
        if (!data || !size || size > std::numeric_limits<unsigned int>::max()) return result;
        result.blob.reset(hb_blob_create(reinterpret_cast<const char*>(data),
                                     static_cast<unsigned int>(size),
                                     HB_MEMORY_MODE_READONLY, nullptr, nullptr));
        result.face.reset(hb_face_create(result.blob.get(), faceIndex));
        if (!applyFontTracking) result.face.reset(withoutFontTracking(result.face.get()));
    }
    result.font.reset(hb_font_create(result.face.get()));
    if (result.font) hb_ot_font_set_funcs(result.font.get());
    return result;
}

std::vector<hb_feature_t> parseFeatures(const std::vector<OpenTypeFeature>& features) {
    std::vector<hb_feature_t> result;
    result.reserve(features.size());
    for (const auto& feature : features) {
        hb_feature_t parsed;
        if (!hb_feature_from_string(feature.tag.c_str(), -1, &parsed)) continue;
        parsed.value = feature.enabled ? 1 : 0;
        parsed.start = feature.start;
        parsed.end = feature.end;
        result.push_back(parsed);
    }
    return result;
}

void moveTo(hb_draw_funcs_t*, void* data, hb_draw_state_t*, float x, float y, void*) {
    auto* outline = static_cast<HarfBuzzOutline*>(data);
    outline->commands.push_back({GlyphOutlineVerb::MoveTo, x, y});
}
void lineTo(hb_draw_funcs_t*, void* data, hb_draw_state_t*, float x, float y, void*) {
    auto* outline = static_cast<HarfBuzzOutline*>(data);
    outline->commands.push_back({GlyphOutlineVerb::LineTo, x, y});
}
void quadraticTo(hb_draw_funcs_t*, void* data, hb_draw_state_t*,
                 float cx, float cy, float x, float y, void*) {
    auto* outline = static_cast<HarfBuzzOutline*>(data);
    outline->commands.push_back({GlyphOutlineVerb::QuadTo, cx, cy, x, y});
}
void cubicTo(hb_draw_funcs_t*, void* data, hb_draw_state_t*,
             float c1x, float c1y, float c2x, float c2y, float x, float y, void*) {
    auto* outline = static_cast<HarfBuzzOutline*>(data);
    outline->commands.push_back({GlyphOutlineVerb::CubicTo, c1x, c1y, c2x, c2y, x, y});
}
void closePath(hb_draw_funcs_t*, void* data, hb_draw_state_t*, void*) {
    static_cast<HarfBuzzOutline*>(data)->commands.push_back(
        {GlyphOutlineVerb::Close});
}

bool hasTable(hb_face_t* face, hb_tag_t tag) {
    Blob table(hb_face_reference_table(face, tag));
    return table && hb_blob_get_length(table.get()) > 0;
}

GlyphOutlineFormat outlineFormat(hb_face_t* face) {
    if (hasTable(face, HB_TAG('C','O','L','R'))) return GlyphOutlineFormat::ColorLayers;
    if (hasTable(face, HB_TAG('C','B','D','T')) || hasTable(face, HB_TAG('s','b','i','x'))) {
        return GlyphOutlineFormat::BitmapColor;
    }
    if (hasTable(face, HB_TAG('S','V','G',' '))) return GlyphOutlineFormat::SvgColor;
    if (hasTable(face, HB_TAG('g','l','y','f'))) return GlyphOutlineFormat::TrueTypeGlyf;
    if (hasTable(face, HB_TAG('C','F','F','2'))) return GlyphOutlineFormat::Cff2;
    if (hasTable(face, HB_TAG('C','F','F',' '))) return GlyphOutlineFormat::Cff;
    return GlyphOutlineFormat::Unknown;
}

}

std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFace(
    std::shared_ptr<const std::vector<uint8_t>> data, unsigned int faceIndex, bool applyFontTracking) {
    return makeHarfBuzzFaceFromData(FontData::fromVector(std::move(data)), faceIndex, applyFontTracking);
}

std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFaceFromData(
    std::shared_ptr<const FontData> data, unsigned int faceIndex, bool applyFontTracking) {
    if (!data || data->empty() || data->size() > std::numeric_limits<unsigned int>::max()) return nullptr;
    Blob blob(hb_blob_create(reinterpret_cast<const char*>(data->data()),
                            static_cast<unsigned int>(data->size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr));
    Face face(hb_face_create(blob.get(), faceIndex));
    if (face.get() == hb_face_get_empty()) return nullptr;
    if (!applyFontTracking) face.reset(withoutFontTracking(face.get()));
    hb_face_make_immutable(face.get());
    auto retained = std::make_shared<const HarfBuzzFace>(std::move(data), faceIndex, face.get(), applyFontTracking);
    face.release();
    return retained;
}

std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFaceFromTables(
    FontTableProvider provider, unsigned int unitsPerEm, bool applyFontTracking) {
    if (!provider || !unitsPerEm) return nullptr;
    Face face(hb_face_create_for_tables([](hb_face_t*, hb_tag_t tag, void* context) -> hb_blob_t* {
        auto table = (*static_cast<FontTableProvider*>(context))(tag);
        if (!table || table->empty() || table->size() > std::numeric_limits<unsigned int>::max()) return hb_blob_get_empty();
        auto* owner = new std::shared_ptr<const FontData>(std::move(table));
        return hb_blob_create(reinterpret_cast<const char*>((*owner)->data()),
            static_cast<unsigned int>((*owner)->size()), HB_MEMORY_MODE_READONLY, owner,
            [](void* value) { delete static_cast<std::shared_ptr<const FontData>*>(value); });
    }, new FontTableProvider(std::move(provider)), [](void* value) { delete static_cast<FontTableProvider*>(value); }));
    if (face.get() == hb_face_get_empty()) return nullptr;
    hb_face_set_upem(face.get(), unitsPerEm);
    if (!applyFontTracking) face.reset(withoutFontTracking(face.get()));
    hb_face_make_immutable(face.get());
    auto retained = std::make_shared<const HarfBuzzFace>(nullptr, 0, face.get(), applyFontTracking);
    face.release();
    return retained;
}

bool harfBuzzFaceHasColorGlyphs(const std::shared_ptr<const HarfBuzzFace>& face) {
    return face && (hb_ot_color_has_png(face->value) || hb_ot_color_has_layers(face->value) ||
        hb_ot_color_has_paint(face->value) || hb_ot_color_has_svg(face->value));
}

bool harfBuzzFaceCoversCodePoint(const std::shared_ptr<const HarfBuzzFace>& face, int32_t codePoint) {
    if (!face || codePoint < 0 || codePoint > 0x10FFFF) return false;
    std::call_once(face->coverageInit, [&] {
        face->coverageFont = hb_font_create(face->value);
        hb_ot_font_set_funcs(face->coverageFont);
        hb_font_make_immutable(face->coverageFont);
    });
    hb_codepoint_t glyph = 0;
    return hb_font_get_nominal_glyph(face->coverageFont, static_cast<hb_codepoint_t>(codePoint), &glyph) && glyph != 0;
}

bool harfBuzzAvailable() {
    return true;
}

std::vector<GlyphRecord> shapeHarfBuzzText(const std::string& text, const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex, const HarfBuzzShapeOptions& options, TextVerticalMetrics* metrics) {
    if (metrics) *metrics = {};
    if (text.empty()) return {};
    FontHandle handle = makeFont(fontData, fontDataSize, faceIndex, options.face, options.applyFontTracking);
    if (!handle.face || !handle.font) return {};

    const int scale = std::max(1, options.fontSize) * 64;
    hb_font_set_scale(handle.font.get(), scale, scale);
    hb_font_set_ptem(handle.font.get(), static_cast<float>(std::max(1, options.fontSize)));
    const auto applyVariations = [&](const std::vector<FontVariationAxis>* axes) {
        if (!axes) return;
        for (const auto& axis : *axes) {
            if (axis.tag.size() != 4) continue;
            hb_font_set_variation(handle.font.get(), hb_tag_from_string(axis.tag.data(), 4), static_cast<float>(axis.value));
        }
    };
    applyVariations(options.variations);
    applyVariations(options.variationOverrides);
    if (options.horizontalAdvances) {
        Font font(hb_font_create_sub_font(handle.font.get()));
        PlatformGlyphMetrics::install(font.get(), options.horizontalAdvances.get());
        handle.font = std::move(font);
    }
    if (metrics) {
        hb_font_extents_t extents;
        if (hb_font_get_h_extents(handle.font.get(), &extents)) {
            metrics->ascent = std::max(0.0, extents.ascender / 64.0);
            metrics->descent = std::max(0.0, -extents.descender / 64.0);
            metrics->lineGap = std::max(0.0, extents.line_gap / 64.0);
            metrics->leading = metrics->lineGap;
            metrics->lineHeight = metrics->ascent + metrics->descent + metrics->leading;
            metrics->baseline = metrics->ascent + metrics->leading * 0.5;
            metrics->source = VerticalMetricsSource::HarfBuzzFont;
        }
    }
    Buffer buffer(hb_buffer_create());
    if (!buffer) return {};

    hb_buffer_set_direction(buffer.get(),
        options.direction == TextDirection::RightToLeft ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    if (!options.language.empty()) {
        hb_buffer_set_language(buffer.get(),
            hb_language_from_string(options.language.c_str(), -1));
    }
    if (!options.script.empty()) {
        hb_buffer_set_script(buffer.get(),
            hb_script_from_string(options.script.c_str(), -1));
    }
    hb_buffer_set_cluster_level(buffer.get(), HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES);
    hb_buffer_set_flags(buffer.get(), static_cast<hb_buffer_flags_t>(
        HB_BUFFER_FLAG_BOT | HB_BUFFER_FLAG_EOT));
    hb_buffer_add_utf8(buffer.get(), text.data(), static_cast<int>(text.size()), 0,
                       static_cast<int>(text.size()));
    hb_buffer_guess_segment_properties(buffer.get());

    const std::vector<hb_feature_t> parsed = parseFeatures(options.features);
    hb_shape(handle.font.get(), buffer.get(), parsed.empty() ? nullptr : parsed.data(),
             static_cast<unsigned int>(parsed.size()));

    unsigned int count = 0;
    hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer.get(), &count);
    hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer.get(), &count);
    std::vector<GlyphRecord> result;
    result.reserve(count);
    for (unsigned int index = 0; index < count; ++index) {
        result.push_back({
            infos[index].codepoint,
            infos[index].cluster,
            positions[index].x_advance / 64.0,
            positions[index].y_advance / 64.0,
            positions[index].x_offset / 64.0,
            positions[index].y_offset / 64.0
        });
    }
    return result;
}

bool harfBuzzFontCoversCodePoint(const uint8_t* fontData, size_t fontDataSize,
                                  int32_t codePoint, unsigned int faceIndex) {
    if (!fontData || fontDataSize == 0 || codePoint < 0) return false;
    FontHandle handle = makeFont(fontData, fontDataSize, faceIndex);
    if (!handle.face || !handle.font) return false;
    hb_codepoint_t glyph = 0;
    return hb_font_get_nominal_glyph(handle.font.get(),
        static_cast<hb_codepoint_t>(codePoint), &glyph) && glyph != 0;
}

unsigned int harfBuzzFaceIndexForPostScriptName(
    const uint8_t* fontData, size_t fontDataSize,
    const std::string& postScriptName) {
    if (!fontData || fontDataSize == 0 || postScriptName.empty()) return 0;
    Blob blob(hb_blob_create(reinterpret_cast<const char*>(fontData),
                             static_cast<unsigned int>(fontDataSize),
                             HB_MEMORY_MODE_READONLY, nullptr, nullptr));
    if (!blob) return 0;
    const unsigned int faceCount = hb_face_count(blob.get());
    for (unsigned int index = 0; index < faceCount; ++index) {
        Face face(hb_face_create(blob.get(), index));
        if (!face) continue;
        unsigned int entryCount = 0;
        const hb_ot_name_entry_t* entries =
            hb_ot_name_list_names(face.get(), &entryCount);
        for (unsigned int entryIndex = 0; entryIndex < entryCount; ++entryIndex) {
            const hb_ot_name_entry_t& entry = entries[entryIndex];
            if (entry.name_id != HB_OT_NAME_ID_POSTSCRIPT_NAME) continue;
            unsigned int size = 0;
            hb_ot_name_get_utf8(face.get(), entry.name_id, entry.language,
                                &size, nullptr);
            if (size == 0) continue;
            std::string name(size + 1, '\0');
            unsigned int capacity = static_cast<unsigned int>(name.size());
            hb_ot_name_get_utf8(face.get(), entry.name_id, entry.language,
                                &capacity, &name[0]);
            name.resize(capacity);
            if (name == postScriptName) return index;
        }
    }
    return 0;
}

HarfBuzzOutline extractHarfBuzzGlyphOutline(
    const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex,
    uint32_t glyphId) {
    HarfBuzzOutline result;
    result.glyphId = glyphId;
    FontHandle handle = makeFont(fontData, fontDataSize, faceIndex);
    if (!handle.face || !handle.font) return result;
    result.unitsPerEm = static_cast<int>(hb_face_get_upem(handle.face.get()));
    result.format = outlineFormat(handle.face.get());
    result.formatSupported = result.format == GlyphOutlineFormat::TrueTypeGlyf ||
                             result.format == GlyphOutlineFormat::Cff ||
                             result.format == GlyphOutlineFormat::Cff2;
    if (!result.formatSupported) return result;

    hb_font_set_scale(handle.font.get(), result.unitsPerEm, result.unitsPerEm);
    DrawFuncs funcs(hb_draw_funcs_create());
    if (!funcs) return result;
    hb_draw_funcs_set_move_to_func(funcs.get(), moveTo, nullptr, nullptr);
    hb_draw_funcs_set_line_to_func(funcs.get(), lineTo, nullptr, nullptr);
    hb_draw_funcs_set_quadratic_to_func(funcs.get(), quadraticTo, nullptr, nullptr);
    hb_draw_funcs_set_cubic_to_func(funcs.get(), cubicTo, nullptr, nullptr);
    hb_draw_funcs_set_close_path_func(funcs.get(), closePath, nullptr, nullptr);
    result.ready = hb_font_draw_glyph_or_fail(handle.font.get(), glyphId, funcs.get(), &result);
    return result;
}

HarfBuzzGlyphDrawing extractHarfBuzzGlyphDrawing(
    const std::shared_ptr<const HarfBuzzFace>& face, uint32_t glyphId,
    const std::vector<FontVariationAxis>* variations) {
    HarfBuzzGlyphDrawing result;
    if (!face) return result;
    auto handle = makeFont(face->data ? face->data->data() : nullptr,
        face->data ? face->data->size() : 0, face->index, face, face->applyFontTracking);
    if (!handle.face || !handle.font) return result;
    auto& outline = result.outline;
    outline.glyphId = glyphId;
    outline.unitsPerEm = static_cast<int>(hb_face_get_upem(handle.face.get()));
    if (outline.unitsPerEm <= 0) return result;
    hb_font_set_scale(handle.font.get(), outline.unitsPerEm, outline.unitsPerEm);
    if (variations) {
        std::vector<hb_variation_t> axes;
        for (const auto& axis : *variations) if (axis.tag.size() == 4) {
            axes.push_back({HB_TAG(axis.tag[0], axis.tag[1], axis.tag[2], axis.tag[3]), static_cast<float>(axis.value)});
        }
        if (!axes.empty()) hb_font_set_variations(handle.font.get(), axes.data(), static_cast<unsigned int>(axes.size()));
    }
    hb_glyph_extents_t ink;
    if (hb_font_get_glyph_extents(handle.font.get(), glyphId, &ink)) {
        result.imageX = ink.x_bearing; result.imageY = -ink.y_bearing;
        result.imageWidth = ink.width; result.imageHeight = -ink.height;
    }
    Blob png(hb_ot_color_glyph_reference_png(handle.font.get(), glyphId));
    unsigned int pngSize = 0;
    const char* pngData = hb_blob_get_data(png.get(), &pngSize);
    if (pngSize) {
        hb_glyph_extents_t extents;
        if (!hb_font_get_glyph_extents(handle.font.get(), glyphId, &extents)) return result;
        result.png.assign(reinterpret_cast<const uint8_t*>(pngData), reinterpret_cast<const uint8_t*>(pngData) + pngSize);
        result.imageX = extents.x_bearing;
        result.imageY = -extents.y_bearing;
        result.imageWidth = extents.width;
        result.imageHeight = -extents.height;
        outline.format = GlyphOutlineFormat::BitmapColor;
        result.ready = result.imageWidth > 0 && result.imageHeight > 0;
        return result;
    }
    unsigned int layerCount = 0;
    Blob svg(hb_ot_color_glyph_reference_svg(handle.face.get(), glyphId));
    if (hb_blob_get_length(svg.get()) || hb_ot_color_glyph_has_paint(handle.face.get(), glyphId) ||
        hb_ot_color_glyph_get_layers(handle.face.get(), glyphId, 0, &layerCount, nullptr) > 0) return result;
    outline.format = outlineFormat(handle.face.get());
    DrawFuncs funcs(hb_draw_funcs_create());
    hb_draw_funcs_set_move_to_func(funcs.get(), moveTo, nullptr, nullptr);
    hb_draw_funcs_set_line_to_func(funcs.get(), lineTo, nullptr, nullptr);
    hb_draw_funcs_set_quadratic_to_func(funcs.get(), quadraticTo, nullptr, nullptr);
    hb_draw_funcs_set_cubic_to_func(funcs.get(), cubicTo, nullptr, nullptr);
    hb_draw_funcs_set_close_path_func(funcs.get(), closePath, nullptr, nullptr);
    outline.ready = hb_font_draw_glyph_or_fail(handle.font.get(), glyphId, funcs.get(), &outline);
    // A genuine empty glyph (e.g. space) has no contours but still carries advance.
    if (!outline.ready) {
        hb_glyph_extents_t extents;
        outline.ready = hb_font_get_glyph_extents(handle.font.get(), glyphId, &extents) && extents.width == 0 && extents.height == 0;
    }
    outline.formatSupported = outline.ready;
    result.ready = outline.ready;
    return result;
}

}}
