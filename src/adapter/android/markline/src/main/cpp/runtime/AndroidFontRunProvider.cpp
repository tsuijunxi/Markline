//
//  AndroidFontRunProvider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontRunProvider.h"
#include "CacheKeyFormatting.h"

#include "Font.h"
#include "UnicodePositionMap.h"

#include <utility>

namespace md {
namespace {

AndroidFontRunFailureKind runFailureForFallback(AndroidFontFallbackFailureKind kind) {
    switch (kind) {
        case AndroidFontFallbackFailureKind::AssetLoadFailed: return AndroidFontRunFailureKind::AssetLoadFailed;
        case AndroidFontFallbackFailureKind::StableIdentityMismatch: return AndroidFontRunFailureKind::StableIdentityMismatch;
        case AndroidFontFallbackFailureKind::CoverageMissing: return AndroidFontRunFailureKind::CoverageMissing;
        case AndroidFontFallbackFailureKind::None: return AndroidFontRunFailureKind::None;
        case AndroidFontFallbackFailureKind::InvalidScalar: return AndroidFontRunFailureKind::InvalidUtf8;
        case AndroidFontFallbackFailureKind::CatalogUnavailable: return AndroidFontRunFailureKind::CoverageMissing;
    }
    return AndroidFontRunFailureKind::CoverageMissing;
}

int32_t decodeScalar(const std::string& text, size_t start, size_t end) {
    if (start >= end || end > text.size()) return -1;
    const unsigned char lead = static_cast<unsigned char>(text[start]);
    if (lead < 0x80) return lead;
    const size_t length = end - start;
    int32_t value = lead & (length == 2 ? 0x1f : length == 3 ? 0x0f : 0x07);
    for (size_t i = start + 1; i < end; ++i) {
        value = (value << 6) | (static_cast<unsigned char>(text[i]) & 0x3f);
    }
    return value;
}

const ScriptLanguageRun* scriptRunAt(const std::vector<ScriptLanguageRun>& runs, size_t offset) {
    for (const ScriptLanguageRun& run : runs) {
        if (offset >= run.textStart && offset < run.textEnd) return &run;
    }
    return nullptr;
}

const BidiRun* bidiRunAt(const BidiParagraph* paragraph, size_t offset) {
    if (!paragraph) return nullptr;
    for (const BidiRun& run : paragraph->logicalRuns) {
        if (offset >= run.textStart && offset < run.textEnd) return &run;
    }
    return nullptr;
}

SourceRange offsetSourceRange(SourceRange range, size_t start, size_t end) {
    if (!range.isValid()) return SourceRange();
    return SourceRange{range.start + static_cast<int>(start), range.start + static_cast<int>(end)};
}

}

AndroidFontRunProvider::AndroidFontRunProvider(std::shared_ptr<const AndroidFontFallbackResolver> resolver) : resolver_(std::move(resolver)) {}

AndroidFontRunProviderResult AndroidFontRunProvider::build(const InlineItem& item, const AndroidFontCatalogRequest& baseRequest,
                                                           const TextShaperOptions& options, const ScriptLanguageResolveOptions& scriptOptions,
                                                           const std::shared_ptr<const BidiParagraph>& paragraphBidi, size_t paragraphTextOffset) const {
    AndroidFontRunProviderResult result;
    result.item = item;
    if (!resolver_) {
        result.failureKind = AndroidFontRunFailureKind::CoverageMissing;
        result.issues.push_back("font fallback resolver unavailable");
        return result;
    }
    if (item.type != InlineItemType::TextRun || item.text.empty()) {
        result.failureKind = AndroidFontRunFailureKind::InvalidText;
        result.issues.push_back("non-empty text run required");
        return result;
    }
    const UnicodePositionMap positions = UnicodePositionMap::build(item.text);
    if (!positions.ready()) {
        result.failureKind = AndroidFontRunFailureKind::InvalidUtf8;
        result.issues.push_back("valid UTF-8 position map required");
        return result;
    }
    const std::vector<ScriptLanguageRun> scripts = ScriptLanguageResolver::resolveRuns(item, scriptOptions);
    AndroidFontCatalogRequest request = baseRequest;
    const ScriptLanguageRun* previousScript = nullptr;
    AndroidFontFallbackResolver::RetainedCandidates candidates;
    for (const UnicodeScalarPositionRecord& record : positions.records) {
        const ScriptLanguageRun* scriptRun = scriptRunAt(scripts, record.utf8Start);
        if (!scriptRun) {
            result.failureKind = AndroidFontRunFailureKind::MissingScriptRun;
            result.issues.push_back("script/language run missing for scalar");
            return result;
        }
        if (scriptRun != previousScript) {
            request.script = UnicodeTextPreparer::scriptName(scriptRun->script);
            request.locale = scriptRun->language;
            request.emoji = scriptRun->script == UnicodeScript::Emoji;
            previousScript = scriptRun;
            candidates = resolver_->retainedCandidates(request);
        }
        const int32_t scalar = decodeScalar(item.text, record.utf8Start, record.utf8End);
        const bool shapingControl = scalar == 0x200c || scalar == 0x200d ||
            (scalar >= 0xfe00 && scalar <= 0xfe0f) || (scalar >= 0xe0100 && scalar <= 0xe01ef);
        if (shapingControl && !result.runs.empty()) {
            // Keep selectors and joiners with their base; they need no standalone cmap glyph.
            auto& run = result.runs.back();
            run.textEnd = record.utf8End;
            run.sourceRange = offsetSourceRange(item.sourceRange, run.textStart, run.textEnd);
            continue;
        }
        const AndroidOwnedFontBlob* selectedFont = resolver_->resolveRetained(candidates, scalar);
        AndroidFontFallbackResolution resolution;
        if (!selectedFont) {
            resolution = resolver_->resolve(request, scalar);
            if (!resolution.ready()) {
                result.failureKind = runFailureForFallback(resolution.failureKind);
                std::string issue;
                issue.reserve(resolution.diagnostic.size() + 80);
                issue.append("font fallback failed for U+");
                cachekey::appendHex(issue, static_cast<uint32_t>(scalar));
                issue.append(" at byte ").append(std::to_string(record.utf8Start)).append(": ").append(resolution.diagnostic);
                result.issues.push_back(std::move(issue));
                return result;
            }
            selectedFont = &resolution.selectedFont;
        }
        const BidiRun* bidiRun = bidiRunAt(paragraphBidi.get(), paragraphTextOffset + record.utf8Start);
        const TextDirection direction = bidiRun ? bidiRun->direction : options.direction;
        const unsigned int embeddingLevel = bidiRun ? static_cast<unsigned int>(bidiRun->level) : 0;

        const bool canMerge = !result.runs.empty() && result.runs.back().textEnd == record.utf8Start &&
                              result.runs.back().font.stableFontId == selectedFont->stableFontId && result.runs.back().script == scriptRun->script &&
                              result.runs.back().language == scriptRun->language && result.runs.back().direction == direction &&
                              result.runs.back().embeddingLevel == embeddingLevel;
        if (canMerge && result.runs.back().usedNotdefFallback == resolution.usedNotdefFallback) {
            result.runs.back().textEnd = record.utf8End;
            result.runs.back().sourceRange = offsetSourceRange(item.sourceRange, result.runs.back().textStart, result.runs.back().textEnd);
        } else {
            AndroidFontShapingRun run;
            run.textStart = record.utf8Start;
            run.textEnd = record.utf8End;
            run.sourceRange = offsetSourceRange(item.sourceRange, run.textStart, run.textEnd);
            run.script = scriptRun->script;
            run.direction = direction;
            run.embeddingLevel = embeddingLevel;
            run.language = scriptRun->language;
            run.font = *selectedFont;
            run.font.request.fontSize = options.fontSize;
            run.font.request.fontStyle = (request.weight >= 600 ? Font::BOLD : 0) | (request.italic ? Font::ITALIC : 0);
            run.usedNotdefFallback = resolution.usedNotdefFallback;
            result.runs.push_back(std::move(run));
        }
    }

    result.allScalarsMapped = !result.runs.empty();
    result.allScalarsCovered = !result.runs.empty();
    for (const AndroidFontShapingRun& run : result.runs) {
        result.allScalarsCovered = result.allScalarsCovered && !run.usedNotdefFallback;
    }
    result.rangesContinuous = !result.runs.empty();
    size_t cursor = 0;
    result.allRunsShaped = !result.runs.empty();
    for (AndroidFontShapingRun& run : result.runs) {
        result.rangesContinuous = result.rangesContinuous && run.textStart == cursor;
        TextShaperOptions runOptions = options;
        runOptions.fontName = run.font.request.familyName;
        runOptions.fontStyle = run.font.request.fontStyle;
        runOptions.language = run.language;
        runOptions.direction = run.direction;
        run.shaping = AndroidOwnedFontShaper::shape(run.font, item.text.substr(run.textStart, run.textEnd - run.textStart), runOptions,
                                               UnicodeTextPreparer::scriptName(run.script), run.sourceRange);
        result.allRunsShaped = result.allRunsShaped && run.shaping.ready();
        if (run.usedNotdefFallback) {
            for (auto& glyph : run.shaping.shapedRun.glyphs) {
                if (glyph.glyphId == 0) {
                    glyph.notdefFallback = true;
                    ++result.missingGlyphCount;
                }
            }
        }
        if (!run.shaping.ready()) result.issues.push_back(run.shaping.diagnostic);
        cursor = run.textEnd;
    }
    result.rangesContinuous = result.rangesContinuous && cursor == item.text.size();
    if (!result.allRunsShaped) result.failureKind = AndroidFontRunFailureKind::ShapingFailed;
    else if (!result.rangesContinuous) result.failureKind = AndroidFontRunFailureKind::RangeDiscontinuity;
    result.ready = result.allScalarsMapped && result.rangesContinuous && result.allRunsShaped && result.issues.empty();
    return result;
}

}
