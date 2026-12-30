//
//  FontFallbackPlan.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFallbackPlan.h"

#include "UnicodeTextPreparation.h"
#include "UnicodeUtil.h"

#include <vector>
#include <utility>

namespace md {

namespace {

struct ContextualFontAssignment {
    FontFallbackRole role = FontFallbackRole::Primary;
    UnicodeScript script = UnicodeScript::Unknown;
    bool defaultIgnorable = false;
};

bool isVariationSelector15(int32_t value) { return value == 0xFE0E; }
bool isVariationSelector16(int32_t value) { return value == 0xFE0F; }
bool isEmojiModifier(int32_t value) { return value >= 0x1F3FB && value <= 0x1F3FF; }
bool isEmojiJoiner(int32_t value) { return value == 0x200D; }
bool isKeycapCombiner(int32_t value) { return value == 0x20E3; }
bool isRegionalIndicator(int32_t value) { return value >= 0x1F1E6 && value <= 0x1F1FF; }

FontFallbackRole roleForCodePoint(int32_t codePoint) {
    const UnicodeScript script = UnicodeTextPreparer::detectScript(codePoint);
    if (script == UnicodeScript::Emoji) return FontFallbackRole::Emoji;
    if (script == UnicodeScript::Hebrew || script == UnicodeScript::Arabic || script == UnicodeScript::Devanagari ||
        script == UnicodeScript::Bengali || script == UnicodeScript::Tamil ||
        script == UnicodeScript::Telugu || script == UnicodeScript::Thai || script == UnicodeScript::Malayalam) {
        return FontFallbackRole::Fallback;
    }
    if (codePoint >= 0x2600 && codePoint <= 0x27BF) return FontFallbackRole::Emoji;
    return FontFallbackRole::Primary;
}

std::vector<ContextualFontAssignment> contextualAssignments(const std::vector<UnicodeCodePoint>& codePoints) {
    std::vector<ContextualFontAssignment> values;
    values.reserve(codePoints.size());
    for (const auto& codePoint : codePoints) {
        ContextualFontAssignment value;
        value.role = roleForCodePoint(codePoint.value);
        value.script = UnicodeTextPreparer::detectScript(codePoint.value);
        value.defaultIgnorable = (codePoint.value >= 0x2066 && codePoint.value <= 0x2069) ||
            (codePoint.value >= 0x202a && codePoint.value <= 0x202e) || codePoint.value == 0x061c ||
            codePoint.value == 0x200e || codePoint.value == 0x200f || isEmojiJoiner(codePoint.value) ||
            isVariationSelector15(codePoint.value) || isVariationSelector16(codePoint.value);
        if (value.role == FontFallbackRole::Emoji || isRegionalIndicator(codePoint.value)) {
            value.role = FontFallbackRole::Emoji;
            value.script = UnicodeScript::Emoji;
        }
        values.push_back(value);
    }

    for (size_t i = 0; i < codePoints.size(); ++i) {
        const int32_t codePoint = codePoints[i].value;
        // VS16 only requests emoji presentation for an emoji-capable base.
        // On ordinary text (including Han), keep it with that base's font;
        // an isolated selector must not create an empty emoji shaping run.
        if (isVariationSelector16(codePoint) && (i == 0 ||
            (roleForCodePoint(codePoints[i - 1].value) != FontFallbackRole::Emoji &&
             codePoints[i - 1].value != '#' && codePoints[i - 1].value != '*' &&
             !(codePoints[i - 1].value >= '0' && codePoints[i - 1].value <= '9')))) {
            if (i > 0) values[i] = values[i - 1];
            else { values[i].role = FontFallbackRole::Primary; values[i].script = UnicodeScript::Common; }
            values[i].defaultIgnorable = true;
            continue;
        }
        if (isVariationSelector16(codePoint) || isEmojiModifier(codePoint) || isKeycapCombiner(codePoint)) {
            values[i].role = FontFallbackRole::Emoji;
            values[i].script = UnicodeScript::Emoji;
            if (i > 0) {
                values[i - 1].role = FontFallbackRole::Emoji;
                values[i - 1].script = UnicodeScript::Emoji;
            }
        }
    }
    for (size_t i = 0; i < codePoints.size(); ++i) {
        if (!isEmojiJoiner(codePoints[i].value)) continue;
        const bool emojiBefore = i > 0 && values[i - 1].role == FontFallbackRole::Emoji;
        const bool emojiAfter = i + 1 < values.size() && values[i + 1].role == FontFallbackRole::Emoji;
        if (!emojiBefore && !emojiAfter) continue;
        values[i].role = FontFallbackRole::Emoji;
        values[i].script = UnicodeScript::Emoji;
        if (i > 0) {
            values[i - 1].role = FontFallbackRole::Emoji;
            values[i - 1].script = UnicodeScript::Emoji;
        }
        if (i + 1 < values.size()) {
            values[i + 1].role = FontFallbackRole::Emoji;
            values[i + 1].script = UnicodeScript::Emoji;
        }
    }
    for (size_t i = 0; i < codePoints.size(); ++i) {
        if (!isVariationSelector15(codePoints[i].value)) continue;
        values[i].role = FontFallbackRole::Primary;
        values[i].script = UnicodeScript::Common;
        if (i > 0) {
            values[i - 1].role = FontFallbackRole::Primary;
            values[i - 1].script = UnicodeTextPreparer::detectScript(codePoints[i - 1].value);
            if (values[i - 1].script == UnicodeScript::Emoji) values[i - 1].script = UnicodeScript::Common;
        }
    }
    return values;
}

}


FontFallbackOptions FontFallbackOptions::fromShapingOptions(const TextShaperOptions& shapingOptions) {
    FontFallbackOptions options;
    options.primaryFont.familyName = shapingOptions.fontName.empty() ? "System" : shapingOptions.fontName;
    options.primaryFont.fontStyle = shapingOptions.fontStyle;
    options.primaryFont.fontSize = shapingOptions.fontSize;
    options.primaryFont.role = FontFallbackRole::Primary;

    options.fallbackFont.familyName = "SystemFallback";
    options.fallbackFont.fontStyle = shapingOptions.fontStyle;
    options.fallbackFont.fontSize = shapingOptions.fontSize;
    options.fallbackFont.role = FontFallbackRole::Fallback;

    options.emojiFont.familyName = "Emoji";
    options.emojiFont.fontStyle = shapingOptions.fontStyle;
    options.emojiFont.fontSize = shapingOptions.fontSize;
    options.emojiFont.role = FontFallbackRole::Emoji;
    return options;
}

static FontFallbackCandidate candidateForRole(FontFallbackRole role, const FontFallbackOptions& options) {
    switch (role) {
        case FontFallbackRole::Primary: return options.primaryFont;
        case FontFallbackRole::Fallback: return options.fallbackFont;
        case FontFallbackRole::Emoji: return options.emojiFont;
    }
    return options.primaryFont;
}

static PlatformFontBridgeRequest bridgeRequestForCandidate(const FontFallbackCandidate& candidate) {
    PlatformFontBridgeRequest request;
    request.kind = PlatformFontBridgeKind::Unknown;
    request.familyName = candidate.familyName;
    request.fontStyle = candidate.fontStyle;
    request.fontSize = candidate.fontSize;
    return request;
}

static std::vector<FontFallbackCandidate> orderedCandidatesForRole(FontFallbackRole role, const FontFallbackOptions& options) {
    std::vector<FontFallbackCandidate> candidates;
    candidates.push_back(candidateForRole(role, options));
    for (const auto& candidate : std::vector<FontFallbackCandidate>{options.primaryFont, options.fallbackFont, options.emojiFont}) {
        bool exists = false;
        for (const auto& current : candidates) {
            if (current.familyName == candidate.familyName && current.role == candidate.role) {
                exists = true;
                break;
            }
        }
        if (!exists) candidates.push_back(candidate);
    }
    return candidates;
}

template<bool KeepCodePoints>
static FontFallbackResolverResult resolveFallback(const std::string& text, const FontFallbackOptions& options,
    const PlatformFontCoverageProvider& coverageProvider, SourceRange sourceRange) {
    FontFallbackResolverResult result;
    result.usedCoverageProvider = static_cast<bool>(coverageProvider);
    result.plan.candidates = {options.primaryFont, options.fallbackFont, options.emojiFont};

    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    const std::vector<ContextualFontAssignment> assignments = contextualAssignments(codePoints);
    if (KeepCodePoints) result.codePoints.reserve(codePoints.size());
    // The options stay fixed throughout this resolution. Reuse each ordered
    // candidate chain instead of rebuilding it for every code point.
    const auto primaryChain = orderedCandidatesForRole(FontFallbackRole::Primary, options);
    const auto fallbackChain = orderedCandidatesForRole(FontFallbackRole::Fallback, options);
    const auto emojiChain = orderedCandidatesForRole(FontFallbackRole::Emoji, options);
    FontFallbackRun current;
    bool hasRun = false;
    // One synchronous resolution owns this request. Only the code point changes
    // while the selected candidate and script stay the same.
    PlatformFontCoverageRequest coverageRequest;
    const FontFallbackCandidate* coverageCandidate = nullptr;
    UnicodeScript coverageScript = UnicodeScript::Unknown;

    for (size_t index = 0; index < codePoints.size(); ++index) {
        const auto& codePoint = codePoints[index];
        FontFallbackRole role = assignments[index].role;
        UnicodeScript script = assignments[index].script;
        size_t textEnd = codePoint.offset + (codePoint.length == 0 ? 1 : codePoint.length);

        FontFallbackCodePointResolution resolution;
        resolution.textStart = codePoint.offset;
        resolution.textEnd = textEnd;
        resolution.codePoint = codePoint.value;
        resolution.script = script;
        if (sourceRange.isValid()) {
            resolution.sourceRange.start = sourceRange.start + static_cast<int>(codePoint.offset);
            resolution.sourceRange.end = sourceRange.start + static_cast<int>(textEnd);
        }

        const auto& chain = role == FontFallbackRole::Emoji ? emojiChain :
            role == FontFallbackRole::Fallback ? fallbackChain : primaryChain;
        for (const auto& candidate : chain) {
            if (KeepCodePoints) resolution.attemptedChain.push_back(candidate);
            bool covered = assignments[index].defaultIgnorable && candidate.role == role;
            FontFallbackCandidate resolvedCandidate = candidate;
            if (!covered) covered = !coverageProvider;
            if (coverageProvider) {
                if (!covered) {
                    if (!coverageCandidate || coverageScript != script) {
                        coverageRequest.script = UnicodeTextPreparer::scriptName(script);
                        coverageScript = script;
                    }
                    if (coverageCandidate != &candidate) {
                        coverageRequest.font = bridgeRequestForCandidate(candidate);
                        coverageCandidate = &candidate;
                    }
                    coverageRequest.codePoint = codePoint.value;
                    const PlatformFontCoverageResult coverage = PlatformFontBridge::resolveCoverage(coverageRequest, coverageProvider);
                    covered = coverage.covered;
                    if (covered && !coverage.resolvedFamilyName.empty()) {
                        resolvedCandidate.familyName = coverage.resolvedFamilyName;
                    }
                }
            }
            if (covered) {
                resolution.resolvedFont = std::move(resolvedCandidate);
                resolution.covered = true;
                break;
            }
        }

        if (!resolution.covered && !chain.empty()) {
            resolution.resolvedFont = chain.front();
        }
        if (!resolution.covered) ++result.missingGlyphCount;
        if (!hasRun || current.font.familyName != resolution.resolvedFont.familyName || current.script != script) {
            if (hasRun) result.plan.runs.push_back(current);
            current = FontFallbackRun();
            current.textStart = codePoint.offset;
            current.font = resolution.resolvedFont;
            current.script = script;
            hasRun = true;
        }
        current.textEnd = textEnd;
        if (sourceRange.isValid()) {
            current.sourceRange.start = sourceRange.start + static_cast<int>(current.textStart);
            current.sourceRange.end = sourceRange.start + static_cast<int>(current.textEnd);
        }
        if (KeepCodePoints) result.codePoints.push_back(std::move(resolution));
    }

    if (hasRun) result.plan.runs.push_back(current);
    return result;
}

FontFallbackResolverResult FontFallbackResolverResult::resolve(const std::string& text, const FontFallbackOptions& options,
    const PlatformFontCoverageProvider& coverageProvider, SourceRange sourceRange) {
    return resolveFallback<true>(text, options, coverageProvider, sourceRange);
}

FontFallbackResolverResult FontFallbackResolverResult::resolvePlan(const std::string& text, const FontFallbackOptions& options,
    const PlatformFontCoverageProvider& coverageProvider, SourceRange sourceRange) {
    return resolveFallback<false>(text, options, coverageProvider, sourceRange);
}

}
