#pragma once

#include "FontTypes.h"
#include "FontData.h"

#include <functional>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md { namespace adapters {

// Immutable font bytes and face; per-shape fonts and buffers remain private.
struct HarfBuzzFace;
std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFace(
    std::shared_ptr<const std::vector<uint8_t>> data, unsigned int faceIndex, bool applyFontTracking = true);
std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFaceFromData(
    std::shared_ptr<const FontData> data, unsigned int faceIndex, bool applyFontTracking = true);

// Each returned immutable table view owns its storage independently of the face.
using FontTableProvider = std::function<std::shared_ptr<const FontData>(uint32_t)>;
std::shared_ptr<const HarfBuzzFace> makeHarfBuzzFaceFromTables(
    FontTableProvider provider, unsigned int unitsPerEm, bool applyFontTracking = true);

// Read-only nominal lookup. The face owns one lazily initialized immutable font.
bool harfBuzzFaceCoversCodePoint(const std::shared_ptr<const HarfBuzzFace>& face, int32_t codePoint);

struct HarfBuzzShapeOptions {
    int fontSize = 10;
    TextDirection direction = TextDirection::LeftToRight;
    std::string language;
    std::string script;
    std::vector<OpenTypeFeature> features;
    std::shared_ptr<const std::vector<double>> horizontalAdvances;
    std::shared_ptr<const HarfBuzzFace> face;
    // Borrowed only for the synchronous shape call; the font handle owns both.
    const std::vector<FontVariationAxis>* variations = nullptr;
    const std::vector<FontVariationAxis>* variationOverrides = nullptr;
    bool applyFontTracking = true;
};

struct HarfBuzzOutline {
    uint32_t glyphId = 0;
    int unitsPerEm = 0;
    GlyphOutlineFormat format = GlyphOutlineFormat::Unknown;
    bool ready = false;
    bool formatSupported = false;
    std::vector<GlyphOutlineCommand> commands;
};

bool harfBuzzAvailable();

std::vector<GlyphRecord> shapeHarfBuzzText(const std::string& text, const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex, const HarfBuzzShapeOptions& options, TextVerticalMetrics* metrics = nullptr);

bool harfBuzzFontCoversCodePoint(
    const uint8_t* fontData,
    size_t fontDataSize,
    int32_t codePoint,
    unsigned int faceIndex = 0);

unsigned int harfBuzzFaceIndexForPostScriptName(
    const uint8_t* fontData,
    size_t fontDataSize,
    const std::string& postScriptName);

HarfBuzzOutline extractHarfBuzzGlyphOutline(
    const uint8_t* fontData,
    size_t fontDataSize,
    unsigned int faceIndex,
    uint32_t glyphId);

}}
