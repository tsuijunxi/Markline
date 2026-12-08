//
//  HarfBuzzTextShaper.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "TextShaper.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md {

struct HarfBuzzFontHandle;

class HarfBuzzTextShaper : public TextShaper {
public:
    explicit HarfBuzzTextShaper(GlyphAdvanceFunc fallbackAdvanceFunc = GlyphAdvanceFunc());
    ShapedTextRun shape(const InlineItem& item, const TextShaperOptions& options) const override;

    static bool available();
    static bool fontCoversCodePoint(const uint8_t* fontData, size_t fontDataSize, int32_t codePoint, unsigned int faceIndex = 0);
    static ShapedTextRun shapeFontBlob(const std::string& text, const uint8_t* fontData, size_t fontDataSize, const TextShaperOptions& options,
                                       SourceRange sourceRange = SourceRange());
    static ShapedTextRun shapeFontBlob(const std::string& text, const uint8_t* fontData, size_t fontDataSize, const TextShaperOptions& options,
                                       const std::string& script, SourceRange sourceRange = SourceRange());
    static ShapedTextRun shapeFontFace(const std::string& text, const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex,
                                       const TextShaperOptions& options, const std::string& script = std::string(), SourceRange sourceRange = SourceRange());
    static ShapedTextRun shapeFontFace(const std::string& text, const HarfBuzzFontHandle& font,
        const TextShaperOptions& options, const std::string& script = std::string(), SourceRange sourceRange = SourceRange());
    static ShapedTextRun shapeCachedFontFace(const std::string& text, const uint8_t* fontData, size_t fontDataSize, unsigned int faceIndex,
        const TextShaperOptions& options, const std::string& script, SourceRange sourceRange,
        const std::string& stableFontKey, uint64_t fontGeneration,
        std::shared_ptr<const std::vector<uint8_t>> sharedFontData = nullptr);
private:
    static ShapedTextRun mapGlyphs(const std::string& text, const std::vector<GlyphRecord>& glyphs, const TextShaperOptions& options,
                                   SourceRange sourceRange);
    GlyphAdvanceFunc fallbackAdvanceFunc;
};

}
