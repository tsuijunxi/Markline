//
//  FontFallbackPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"
#include "TextShaper.h"
#include "UnicodeTextPreparation.h"
#include "PlatformFontBridge.h"

#include <string>
#include <cstddef>
#include <vector>

namespace md {

enum class FontFallbackRole {
    Primary,
    Fallback,
    Emoji
};

struct FontFallbackOptions;

struct FontFallbackCandidate {
    std::string familyName;
    int fontStyle = 0;
    int fontSize = 10;
    FontFallbackRole role = FontFallbackRole::Primary;
};

struct FontFallbackRun {
    size_t textStart = 0;
    size_t textEnd = 0;
    FontFallbackCandidate font;
    UnicodeScript script = UnicodeScript::Unknown;
    SourceRange sourceRange;
};

struct FontFallbackCodePointResolution {
    size_t textStart = 0;
    size_t textEnd = 0;
    int32_t codePoint = 0;
    UnicodeScript script = UnicodeScript::Unknown;
    std::vector<FontFallbackCandidate> attemptedChain;
    FontFallbackCandidate resolvedFont;
    bool covered = false;
    SourceRange sourceRange;
};

struct FontFallbackPlan {
    std::vector<FontFallbackCandidate> candidates;
    std::vector<FontFallbackRun> runs;
};

struct FontFallbackResolverResult {
    FontFallbackPlan plan;
    std::vector<FontFallbackCodePointResolution> codePoints;
    bool usedCoverageProvider = false;
    size_t missingGlyphCount = 0;

    // Full diagnostic result, including each code point and attempted chain.
    static FontFallbackResolverResult resolve(const std::string& text, const FontFallbackOptions& options,
        const PlatformFontCoverageProvider& coverageProvider = PlatformFontCoverageProvider(),
        SourceRange sourceRange = SourceRange());

    // Same font decisions and missing count; omit per-code-point diagnostics.
    static FontFallbackResolverResult resolvePlan(const std::string& text, const FontFallbackOptions& options,
        const PlatformFontCoverageProvider& coverageProvider = PlatformFontCoverageProvider(),
        SourceRange sourceRange = SourceRange());
};

struct FontFallbackOptions {
    FontFallbackCandidate primaryFont;
    FontFallbackCandidate fallbackFont;
    FontFallbackCandidate emojiFont;

    static FontFallbackOptions fromShapingOptions(const TextShaperOptions& shapingOptions);
};

}
