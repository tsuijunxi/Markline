//
//  FontFallbackRuntime.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFallbackRuntime.h"
#include "HarfBuzzGlyphRunProduction.h"
#include "HarfBuzz.h"
#include "Font.h"
#include "CacheKeyFormatting.h"

#include "DiagnosticTimer.h"
#include "utf8proc.h"

#include <algorithm>
#include <cmath>

namespace md {
namespace {

bool sameFallbackFont(const FontFallbackCandidate& left, const FontFallbackCandidate& right) {
    return left.familyName == right.familyName && left.fontStyle == right.fontStyle && left.fontSize == right.fontSize && left.role == right.role;
}

void joinLatinSpaceRuns(std::vector<FontFallbackRun>& runs, const std::string& text) {
    if (runs.size() < 3) return;
    size_t write = 0;
    for (size_t read = 0; read < runs.size();) {
        if (write > 0 && read + 1 < runs.size()) {
            auto& left = runs[write - 1];
            const auto& gap = runs[read];
            const auto& right = runs[read + 1];
            if (left.script == UnicodeScript::Latin && gap.script == UnicodeScript::Common && right.script == UnicodeScript::Latin &&
                left.textEnd == gap.textStart && gap.textEnd == right.textStart && gap.textStart < gap.textEnd && gap.textEnd <= text.size() &&
                text.find_first_not_of(' ', gap.textStart) >= gap.textEnd &&
                sameFallbackFont(left.font, gap.font) && sameFallbackFont(left.font, right.font) &&
                left.sourceRange.isValid() && gap.sourceRange.isValid() && right.sourceRange.isValid() &&
                left.sourceRange.end == gap.sourceRange.start && gap.sourceRange.end == right.sourceRange.start) {
                left.textEnd = right.textEnd;
                left.sourceRange.end = right.sourceRange.end;
                read += 2;
                continue;
            }
        }
        if (write != read) runs[write] = std::move(runs[read]);
        ++write;
        ++read;
    }
    runs.resize(write);
}

bool isHanPunctuation(const FontFallbackRun& run, const std::string& text) {
    if (run.script == UnicodeScript::Common) return true;
    if (run.script != UnicodeScript::Unknown || run.textEnd > text.size()) return false;
    for (size_t offset = run.textStart; offset < run.textEnd;) {
        utf8proc_int32_t cp = 0;
        const auto length = utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t*>(text.data() + offset), run.textEnd - offset, &cp);
        if (length <= 0) return false;
        const bool punctuationBlock = (cp >= 0x2000 && cp <= 0x206F) || (cp >= 0x3000 && cp <= 0x303F) || (cp >= 0xFF00 && cp <= 0xFF65);
        if (!punctuationBlock) return false;
        switch (utf8proc_category(cp)) {
            case UTF8PROC_CATEGORY_PC: case UTF8PROC_CATEGORY_PD: case UTF8PROC_CATEGORY_PS:
            case UTF8PROC_CATEGORY_PE: case UTF8PROC_CATEGORY_PI: case UTF8PROC_CATEGORY_PF:
            case UTF8PROC_CATEGORY_PO: break;
            default: return false;
        }
        offset += length;
    }
    return run.textEnd > run.textStart;
}

// Keep adjacent Han text and its punctuation in one shaping context when
// font/style/size and source continuity agree. Do not absorb other unknown scripts.
void joinHanPunctuationRuns(std::vector<FontFallbackRun>& runs, const std::string& text) {
    size_t write = 0;
    for (size_t read = 0; read < runs.size(); ++read) {
        const auto& next = runs[read];
        if (write > 0) {
            auto& previous = runs[write - 1];
            const bool hanContext =
                (previous.script == UnicodeScript::Han && (next.script == UnicodeScript::Han || isHanPunctuation(next, text))) ||
                (isHanPunctuation(previous, text) && next.script == UnicodeScript::Han);
            if (hanContext && previous.textEnd == next.textStart && sameFallbackFont(previous.font, next.font) &&
                previous.sourceRange.isValid() && next.sourceRange.isValid() && previous.sourceRange.end == next.sourceRange.start) {
                previous.textEnd = next.textEnd;
                previous.sourceRange.end = next.sourceRange.end;
                previous.script = UnicodeScript::Han;
                continue;
            }
        }
        if (write != read) runs[write] = std::move(runs[read]);
        ++write;
    }
    runs.resize(write);
}

std::string blobKey(const PlatformFontBridgeRequest& request) {
    std::string key;
    key.reserve(request.familyName.size() + request.language.size() + request.platformFontId.size() + 128);
    key.append(PlatformFontBridge::kindName(request.kind)).push_back('|');
    cachekey::appendField(key, request.familyName);
    key.append("|style=").append(std::to_string(request.fontStyle)).append("|size=").append(std::to_string(request.fontSize));
    key.append("|lang=");
    cachekey::appendField(key, request.language);
    key.append("|id=");
    cachekey::appendField(key, request.platformFontId);
    key.append("|generation=").append(std::to_string(request.fontGeneration));
    return key;
}

bool sameCoverageFont(const PlatformFontBridgeRequest& left, const PlatformFontBridgeRequest& right) {
    return left.kind == right.kind && left.familyName == right.familyName && left.fontStyle == right.fontStyle &&
        left.fontSize == right.fontSize && left.language == right.language && left.platformFontId == right.platformFontId &&
        left.fontGeneration == right.fontGeneration;
}

std::string shapingKey(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontRequest& fontRequest, const HarfBuzzAdapterOptions& adapterOptions) {
    std::string key;
    key.reserve(text.size() + options.fontName.size() + fontRequest.familyName.size() + options.language.size() + fontRequest.language.size() + adapterOptions.script.size() + options.features.size() * 40 + 256);
    key.append("text=");
    cachekey::appendField(key, text);
    key.append("|family=");
    cachekey::appendField(key, options.fontName);
    key.append("|style=").append(std::to_string(options.fontStyle));
    key.append("|size=").append(std::to_string(options.fontSize));
    key.append("|lang=");
    cachekey::appendField(key, options.language);
    key.append("|direction=").append(std::to_string(static_cast<int>(options.direction)));
    key.append("|features=");
    cachekey::appendField(key, options.featurePolicyKey());
    key.append("|script=");
    cachekey::appendField(key, adapterOptions.script);
    key.append("|font=");
    cachekey::appendField(key, fontRequest.familyName);
    key.append("|font-style=").append(std::to_string(fontRequest.fontStyle));
    key.append("|font-size=").append(std::to_string(fontRequest.fontSize));
    key.append("|font-lang=");
    cachekey::appendField(key, fontRequest.language);
    key.append("|generation=").append(std::to_string(adapterOptions.fontGeneration));
    return key;
}

std::string fallbackPlanKey(const std::string& text, const FontFallbackOptions& options, uint64_t fontGeneration, const std::string& language, PlatformFontBridgeKind platform) {
    std::string key;
    key.reserve(text.size() + options.primaryFont.familyName.size() + options.fallbackFont.familyName.size() + options.emojiFont.familyName.size() + language.size() + 160);
    key.append("text=");
    cachekey::appendField(key, text);
    const auto appendFont = [&key](const char* prefix, const FontFallbackCandidate& font) {
        key.append(prefix);
        cachekey::appendField(key, font.familyName);
        key.append(":").append(std::to_string(font.fontStyle)).append(":").append(std::to_string(font.fontSize));
    };
    appendFont("|primary=", options.primaryFont);
    appendFont("|fallback=", options.fallbackFont);
    appendFont("|emoji=", options.emojiFont);
    key.append("|generation=").append(std::to_string(fontGeneration)).append("|language=");
    cachekey::appendField(key, language);
    key.append("|platform=").append(std::to_string(static_cast<int>(platform)));
    return key;
}

SourceRange offsetRange(SourceRange paragraphRange, size_t start, size_t end) {
    if (!paragraphRange.isValid()) return SourceRange();
    return SourceRange{paragraphRange.start + static_cast<int>(start), paragraphRange.start + static_cast<int>(end)};
}

PlatformFontBridgeRequest bridgeRequest(const FontFallbackCandidate& font, const FontFallbackRuntimeOptions& options) {
    PlatformFontBridgeRequest request;
    request.kind = options.platform;
    request.familyName = font.familyName;
    request.fontStyle = font.fontStyle;
    request.fontSize = font.fontSize;
    request.language = options.shaperOptions.language;
    request.fontGeneration = options.fontGeneration;
    return request;
}

size_t cacheBytes(const HarfBuzzAdapterResult& value) {
    // Shared font backing is accounted by the blob cache, not once per text entry.
    size_t bytes = sizeof(value) + value.shapedRun.text.capacity();
    bytes += value.shapedRun.glyphs.capacity() * sizeof(GlyphPosition) + value.shapedRun.clusters.capacity() * sizeof(TextCluster);
    bytes += value.retainedFont.data.capacity();
#if defined(DEBUG) && DEBUG
    bytes += value.diagnostic.capacity();
#endif
    bytes += value.retainedFont.cacheKey.capacity();
    return bytes;
}

size_t cacheBytes(const FontFallbackResolverResult& value) {
    size_t bytes = sizeof(value) + value.plan.candidates.capacity() * sizeof(FontFallbackCandidate)
        + value.plan.runs.capacity() * sizeof(FontFallbackRun) + value.codePoints.capacity() * sizeof(FontFallbackCodePointResolution);
    for (const auto& font : value.plan.candidates) bytes += font.familyName.capacity();
    for (const auto& run : value.plan.runs) bytes += run.font.familyName.capacity();
    for (const auto& point : value.codePoints) {
        bytes += point.resolvedFont.familyName.capacity() + point.attemptedChain.capacity() * sizeof(FontFallbackCandidate);
        for (const auto& font : point.attemptedChain) bytes += font.familyName.capacity();
    }
    return bytes;
}

}

FontFallbackRuntime::FontFallbackRuntime(PlatformFontBlobProvider blobProvider, PlatformFontCoverageProvider coverageProvider)
    : blobProvider_(std::move(blobProvider)), coverageProvider_(std::move(coverageProvider)) {}

FontFallbackRuntime::FontFallbackRuntime(PlatformFontBlobProvider blobProvider, PlatformFontCoverageProvider coverageProvider, FontCoveragePolicy coveragePolicy)
    : FontFallbackRuntime(std::move(blobProvider), std::move(coverageProvider)) {
    coveragePolicy_ = coveragePolicy;
}

std::shared_ptr<const HarfBuzzAdapterResult> FontFallbackRuntime::shapeCached(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontRequest& fontRequest, const HarfBuzzFontProvider& provider, const HarfBuzzAdapterOptions& adapterOptions, const FontFallbackRuntimeOptions& cacheOptions) const {
    const std::string key = shapingKey(text, options, fontRequest, adapterOptions);
    std::shared_ptr<const HarfBuzzAdapterResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = shapingCache_.find(key, cacheOptions.maxShapingCacheEntries, cacheOptions.maxShapingCacheBytes);
#if defined(DEBUG) && DEBUG
        if (hit) ++stats_.shapingHits; else ++stats_.shapingMisses;
#endif
    }
    if (hit) return hit;

    HarfBuzzAdapterOptions relativeOptions = adapterOptions;
    relativeOptions.sourceRange = SourceRange{0, static_cast<int>(text.size())};
    auto validated = HarfBuzzGlyphRunProductionContract::shape(text, options, fontRequest, provider, relativeOptions);
    HarfBuzzAdapterResult shaped = std::move(validated.adapterResult);
    // The cache owns one complete immutable result, including font lifetime.
    // Per-request source mapping is kept in FontFallbackRuntimeRun instead.
    auto retained = std::make_shared<const HarfBuzzAdapterResult>(std::move(shaped));
    const size_t cost = cacheBytes(*retained);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shapingCache_.insert(key, retained, cost, cacheOptions.maxShapingCacheEntries, cacheOptions.maxShapingCacheBytes);
    }
    return retained;
}

std::shared_ptr<const FontFallbackResolverResult> FontFallbackRuntime::resolveFallbackCached(const std::string& text, const FontFallbackOptions& options, const PlatformFontCoverageProvider& coverageProvider, const FontFallbackRuntimeOptions& cacheOptions) const {
    const std::string key = fallbackPlanKey(text, options, cacheOptions.fontGeneration, cacheOptions.shaperOptions.language, cacheOptions.platform);
    std::shared_ptr<const FontFallbackResolverResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = fallbackPlanCache_.find(key, cacheOptions.maxFallbackPlanCacheEntries, cacheOptions.maxFallbackPlanCacheBytes);
#if defined(DEBUG) && DEBUG
        if (hit) ++stats_.fallbackPlanHits; else ++stats_.fallbackPlanMisses;
#endif
    }
    if (hit) return hit;

    FontFallbackResolverResult resolved = FontFallbackResolverResult::resolvePlan(text, options, coverageProvider, SourceRange{0, static_cast<int>(text.size())});
    const size_t cost = cacheBytes(resolved);
    auto retained = std::make_shared<const FontFallbackResolverResult>(std::move(resolved));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fallbackPlanCache_.insert(key, retained, cost, cacheOptions.maxFallbackPlanCacheEntries, cacheOptions.maxFallbackPlanCacheBytes);
    }
    return retained;
}

HarfBuzzFontBlob FontFallbackRuntime::resolveBlob(const PlatformFontBridgeRequest& request, const FontFallbackRuntimeOptions& options) const {
    const std::string key = blobKey(request);
    std::shared_ptr<const HarfBuzzFontBlob> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = blobCache_.find(key, options.maxBlobCacheEntries, options.maxBlobCacheBytes);
#if defined(DEBUG) && DEBUG
        if (hit) ++stats_.blobHits; else ++stats_.blobMisses;
#endif
    }
    if (hit) return *hit;

    HarfBuzzFontBlob blob = blobProvider_ ? blobProvider_(request) : HarfBuzzFontBlob();
    if (blob.isValid() && blob.fingerprint.empty()) {
        blob.fingerprint = HarfBuzzShapingRequest::computeFontBlobFingerprint(blob);
    }
    if (blob.isValid() && blob.backing) {
        blob.face = adapters::makeHarfBuzzFaceFromData(blob.backing, blob.faceIndex, blob.applyFontTracking);
    } else if (blob.isValid() && blob.sharedData) {
        blob.face = adapters::makeHarfBuzzFace(blob.sharedData, blob.faceIndex, blob.applyFontTracking);
    }
    const size_t cost = sizeof(blob) + blob.byteSize() + blob.familyName.capacity() + blob.fingerprint.capacity()
        + (blob.horizontalAdvances ? blob.horizontalAdvances->size() * sizeof(double) : 0)
        + (blob.variations ? blob.variations->size() * sizeof(FontVariationAxis) : 0);
    auto retained = std::make_shared<const HarfBuzzFontBlob>(blob);
    std::lock_guard<std::mutex> lock(mutex_);
    blobCache_.insert(key, std::move(retained), cost, options.maxBlobCacheEntries, options.maxBlobCacheBytes);
    return blob;
}

PlatformFontCoverageResult FontFallbackRuntime::resolveCoverage(const PlatformFontCoverageRequest& request, const std::string& key, const FontFallbackRuntimeOptions& options) const {
    std::shared_ptr<const PlatformFontCoverageResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = coverageCache_.find(key, options.maxCoverageCacheEntries, options.maxCoverageCacheBytes);
#if defined(DEBUG) && DEBUG
        if (hit) ++stats_.coverageHits; else ++stats_.coverageMisses;
#endif
    }
    if (hit) return *hit;

    PlatformFontCoverageResult result;
    if (coverageProvider_) {
        result = PlatformFontBridge::resolveCoverage(request, coverageProvider_);
    } else {
        result.request = request;
        const HarfBuzzFontBlob blob = resolveBlob(request.font, options);
        result.covered = blob.isValid() && (blob.face ? adapters::harfBuzzFaceCoversCodePoint(blob.face, request.codePoint)
            : HarfBuzzTextShaper::fontCoversCodePoint(blob.bytes(), blob.byteSize(), request.codePoint, blob.faceIndex));
        if (result.covered) result.resolvedFamilyName = request.font.familyName;
    }

    const size_t cost = sizeof(result) + result.resolvedFamilyName.capacity() + request.font.familyName.capacity() + request.font.language.capacity();
    auto retained = std::make_shared<const PlatformFontCoverageResult>(result);
    std::lock_guard<std::mutex> lock(mutex_);
    coverageCache_.insert(key, std::move(retained), cost, options.maxCoverageCacheEntries, options.maxCoverageCacheBytes);
    return result;
}

FontFallbackRuntimeResult FontFallbackRuntime::shapeParagraph(const InlineItem& item, const FontFallbackRuntimeOptions& options) const {
    return shapeWithPrevious(item, options, nullptr, nullptr);
}

FontFallbackRuntimeResult FontFallbackRuntime::shapeWithPrevious(const InlineItem& item,
    const FontFallbackRuntimeOptions& options, const FontFallbackRuntimeResult* previous, size_t* copiedBytes) const {
    if (item.type != InlineItemType::TextRun || item.text.empty()) {
        FontFallbackRuntimeResult result;
        result.issues.push_back("font fallback runtime requires a non-empty text run");
        return result;
    }
    const int style = (item.style.bold ? Font::BOLD : 0) | (item.style.italic ? Font::ITALIC : 0);
    const double fontScale = item.style.fontScale();
    if (style == 0 && fontScale == 1.0) return shapeResolvedParagraph(item, options, previous, copiedBytes);

    FontFallbackRuntimeOptions styledOptions = options;
    styledOptions.shaperOptions.fontStyle |= style;
    styledOptions.fallbackOptions.primaryFont.fontStyle |= style;
    styledOptions.fallbackOptions.fallbackFont.fontStyle |= style;
    styledOptions.fallbackOptions.emojiFont.fontStyle |= style;
    if (fontScale != 1.0) {
        const auto scaledFontSize = [fontScale](int size) {
            return std::max(1, static_cast<int>(std::lround(size * fontScale)));
        };
        styledOptions.shaperOptions.fontSize = scaledFontSize(styledOptions.shaperOptions.fontSize);
        styledOptions.fallbackOptions.primaryFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.primaryFont.fontSize);
        styledOptions.fallbackOptions.fallbackFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.fallbackFont.fontSize);
        styledOptions.fallbackOptions.emojiFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.emojiFont.fontSize);
    }
    return shapeResolvedParagraph(item, styledOptions, previous, copiedBytes);
}

FontFallbackRuntimeResult FontFallbackRuntime::shapeResolvedParagraph(const InlineItem& item,
    const FontFallbackRuntimeOptions& options, const FontFallbackRuntimeResult* previous, size_t* copiedBytes) const {
    FontFallbackRuntimeResult result;
    const DiagnosticTimer bidiTimer;
    FriBidiResolver bidiResolver;
    result.bidiParagraph = options.paragraphBidi ? sliceBidiParagraph(*options.paragraphBidi, options.paragraphTextOffset,
                             options.paragraphTextOffset + item.text.size(), item.sourceRange)
        : bidiResolver.resolve(item.text, item.sourceRange);
#if defined(DEBUG) && DEBUG
    result.profile.bidiNanoseconds = bidiTimer.elapsedNanoseconds();
#endif
    for (auto& run : result.bidiParagraph.logicalRuns) {
        run.sourceRange = item.sourceRangeForTextRange(run.textStart, run.textEnd);
    }
    for (auto& run : result.bidiParagraph.visualRuns) {
        run.sourceRange = item.sourceRangeForTextRange(run.textStart, run.textEnd);
    }
    result.usedFriBidi = FriBidiResolver::available();
    auto validRun = [&item](const BidiRun& run) {
        return run.textStart < run.textEnd && run.textEnd <= item.text.size() && (!item.sourceRange.isValid() || run.sourceRange.isValid());
    };
    std::vector<std::pair<size_t, size_t>> logicalRanges;
    std::vector<std::pair<size_t, size_t>> visualRanges;
    for (const auto& run : result.bidiParagraph.logicalRuns) {
        if (!validRun(run)) continue;
        logicalRanges.emplace_back(run.textStart, run.textEnd);
    }
    for (const auto& run : result.bidiParagraph.visualRuns) {
        if (!validRun(run)) continue;
        visualRanges.emplace_back(run.textStart, run.textEnd);
    }
    std::sort(logicalRanges.begin(), logicalRanges.end());
    std::sort(visualRanges.begin(), visualRanges.end());
    result.bidiSourceMapReady = !logicalRanges.empty() && logicalRanges == visualRanges &&
                                result.bidiParagraph.logicalRuns.size() == result.bidiParagraph.visualRuns.size();
    if (!result.bidiSourceMapReady) result.issues.push_back("bidi logical-to-visual source map is incomplete");
    if (result.bidiParagraph.visualRuns.empty()) {
        result.issues.push_back("bidi resolver returned no visual runs");
        return result;
    }

    // This buffer belongs to one synchronous shapeParagraph call. Cache entries
    // retain their own keys; concurrent calls never share the mutable buffer.
    struct {
        PlatformFontBridgeRequest font;
        std::string key;
        size_t prefixSize = 0;
        std::shared_ptr<const adapters::HarfBuzzFace> face;
    } coverageLookup;
    PlatformFontCoverageProvider effectiveCoverage;
    if (coverageProvider_ || blobProvider_) {
        effectiveCoverage = [this, &options, &coverageLookup](const PlatformFontCoverageRequest& request) {
            if (coverageLookup.prefixSize == 0 || !sameCoverageFont(coverageLookup.font, request.font)) {
                coverageLookup.font = request.font;
                coverageLookup.key = blobKey(request.font);
                coverageLookup.key.append("|cp=");
                coverageLookup.prefixSize = coverageLookup.key.size();
                coverageLookup.face.reset();
                if (coveragePolicy_ == FontCoveragePolicy::LoadedFaceThenProvider) {
                    auto font = request.font;
                    font.kind = options.platform;
                    font.fontGeneration = options.fontGeneration;
                    font.language = options.shaperOptions.language;
                    const auto key = blobKey(font);
                    std::lock_guard<std::mutex> lock(mutex_);
                    const auto cached = blobCache_.find(key, options.maxBlobCacheEntries, options.maxBlobCacheBytes);
                    if (cached) coverageLookup.face = cached->face;
                }
            } else {
                coverageLookup.key.resize(coverageLookup.prefixSize);
            }
            // Do not load new fonts here. Missing/unloaded glyphs still use the provider.
            if (adapters::harfBuzzFaceCoversCodePoint(coverageLookup.face, request.codePoint)) {
                PlatformFontCoverageResult result;
                result.covered = true;
                result.resolvedFamilyName = request.font.familyName;
                return result;
            }
            coverageLookup.key.append(std::to_string(request.codePoint));
            return resolveCoverage(request, coverageLookup.key, options);
        };
    }

    // shapeWithPrevious is exclusive to the validated plain LTR append
    // path. Start fresh coverage at a Latin run after Han, never inside a
    // Latin-space-Latin join, a Han punctuation group or a shaped run.
    // Leave the last runs open to contextual changes. Opaque text runtime
    // providers and nontrivial source maps never use this checkpoint.
    size_t prefixRuns = 0;
    if (previous && previous->ready && !previous->abortedShapingTransactionCount &&
        !previous->usedFallbackShaping && previous->committedShapingTransactionCount == previous->runs.size() &&
        item.textSourceRanges.empty() &&
        result.bidiParagraph.logicalRuns.size() == 1 && previous->bidiParagraph.logicalRuns.size() == 1 &&
        result.bidiParagraph.logicalRuns.front().level == 0 && result.bidiParagraph.logicalRuns.front().textStart == 0 &&
        options.shaperOptions.language.empty() && options.shaperOptions.features.empty() &&
        options.maxCoverageCacheEntries && options.maxCoverageCacheBytes) {
        const auto& old = previous->runs;
        for (size_t i = old.size(); i > 2; --i) {
            const auto& first = old[i - 2];
            const auto& left = old[i - 3];
            // A space with a different font may occupy its own run.
            const bool afterHan = left.script == UnicodeScript::Han ||
                (left.script == UnicodeScript::Common && i >= 4 && old[i - 4].script == UnicodeScript::Han);
            if (!afterHan || first.script != UnicodeScript::Latin ||
                left.textEnd != first.textStart || first.textStart >= item.text.size()) continue;
            const auto c = item.text[first.textStart];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
                prefixRuns = i - 2;
                break;
            }
        }
    }
    size_t coveredBytes = 0;
    for (const BidiRun& bidiRun : result.bidiParagraph.logicalRuns) {
        if (bidiRun.textEnd <= bidiRun.textStart || bidiRun.textEnd > item.text.size()) continue;
        const size_t start = prefixRuns ? previous->runs[prefixRuns].textStart : bidiRun.textStart;
        const std::string bidiText = item.text.substr(start, bidiRun.textEnd - start);
        const DiagnosticTimer fallbackTimer;
        const auto fallback = resolveFallbackCached(
            bidiText, options.fallbackOptions, effectiveCoverage, options);
        // Only run boundaries are adjusted here. Absolute/entity source mapping
        // is applied below when runtime runs and glyphs are produced.
        auto fontRuns = fallback->plan.runs;
        // Resolve ASCII spaces between Latin runs contextually (UAX #24, 5.1).
        // The cached raw coverage and per-code-point script records stay unchanged.
        joinLatinSpaceRuns(fontRuns, bidiText);
        // Explicit language/features retain their original shaping boundaries.
        if (options.shaperOptions.language.empty() && options.shaperOptions.features.empty()) {
            joinHanPunctuationRuns(fontRuns, bidiText);
        }
#if defined(DEBUG) && DEBUG
        result.profile.fontResolutionNanoseconds += fallbackTimer.elapsedNanoseconds();
#endif
        result.missingGlyphCount += fallback->missingGlyphCount;

        // The first resolved bidi span already tells us its font-run count.
        // Reserve once; later spans keep the vector's normal geometric growth.
        if (result.runs.empty()) result.runs.reserve(prefixRuns + fontRuns.size());
        if (prefixRuns) {
            result.runs.insert(result.runs.end(), previous->runs.begin(), previous->runs.begin() + prefixRuns);
            // Only these runs are copied verbatim from the validated prior request.
            if (copiedBytes) *copiedBytes = start;
            coveredBytes = start;
            result.usedRealShaping = std::any_of(result.runs.begin(), result.runs.end(),
                [](const auto& run) { return run.shapingResult().usedRealShaper; });
            result.committedShapingTransactionCount = prefixRuns;
#if defined(DEBUG) && DEBUG
            result.profile.reusedShapingRuns += prefixRuns;
            result.profile.reusedCoverageBytes = start;
#endif
        }
        for (const FontFallbackRun& fontRun : fontRuns) {
            FontFallbackRuntimeRun runtimeRun;
            runtimeRun.textStart = start + fontRun.textStart;
            runtimeRun.textEnd = start + fontRun.textEnd;
            runtimeRun.sourceRange = offsetRange(item.sourceRange, runtimeRun.textStart, runtimeRun.textEnd);
            runtimeRun.font = fontRun.font;
            runtimeRun.script = fontRun.script;
            runtimeRun.direction = bidiRun.direction;
            runtimeRun.embeddingLevel = static_cast<unsigned int>(bidiRun.level);

            // Decide only after fresh fallback and contextual punctuation
            // joining. Never slice a cached run (e.g. "of" growing to "office").
            const DiagnosticTimer shapingTimer;
            uint64_t blobNanoseconds = 0;
            const size_t length = runtimeRun.textEnd - runtimeRun.textStart;
            if (previous && result.runs.size() < previous->runs.size()) {
                const auto& old = previous->runs[result.runs.size()];
                if (old.textStart == runtimeRun.textStart && old.textEnd == runtimeRun.textEnd &&
                    old.direction == runtimeRun.direction && old.embeddingLevel == runtimeRun.embeddingLevel &&
                    old.script == runtimeRun.script && sameFallbackFont(old.font, runtimeRun.font) &&
                    old.shaping && !old.sourceRanges && old.shaping->productionTransactionCommitted &&
                    item.text.compare(runtimeRun.textStart, length, old.shaping->shapedRun.text) == 0) {
                    runtimeRun.shaping = old.shaping;
#if defined(DEBUG) && DEBUG
                    ++result.profile.reusedShapingRuns;
#endif
                }
            }
            if (!runtimeRun.shaping) {
                const std::string runText = item.text.substr(runtimeRun.textStart, length);
                TextShaperOptions runOptions = options.shaperOptions;
                runOptions.fontName = fontRun.font.familyName;
                runOptions.fontStyle = fontRun.font.fontStyle;
                runOptions.fontSize = fontRun.font.fontSize;
                runOptions.direction = bidiRun.direction;
                const PlatformFontBridgeRequest platformRequest = bridgeRequest(fontRun.font, options);
                HarfBuzzFontProvider provider = [this, platformRequest, &options, &blobNanoseconds](const HarfBuzzFontRequest&) {
                    const DiagnosticTimer timer;
                    auto blob = resolveBlob(platformRequest, options);
                    blobNanoseconds += timer.elapsedNanoseconds();
                    return blob;
                };
                HarfBuzzAdapterOptions adapterOptions;
                adapterOptions.script = UnicodeTextPreparer::scriptName(fontRun.script);
                adapterOptions.sourceRange = runtimeRun.sourceRange;
                adapterOptions.fontGeneration = options.fontGeneration;
                adapterOptions.allowFallback = options.allowFallbackShaper;
                runtimeRun.shaping = shapeCached(runText, runOptions, PlatformFontBridge::harfBuzzRequest(platformRequest), provider, adapterOptions,
                                                  options);
            }
            runtimeRun.sourceRangeOffset = runtimeRun.sourceRange.isValid() ? runtimeRun.sourceRange.start : 0;
            const auto& shaped = runtimeRun.shapingResult().shapedRun;
            if (!item.textSourceRanges.empty()) {
                runtimeRun.sourceRange = item.sourceRangeForTextRange(runtimeRun.textStart, runtimeRun.textEnd);
                auto ranges = std::make_shared<ShapingSourceRanges>();
                ranges->clusters.reserve(shaped.clusters.size());
                ranges->glyphs.reserve(shaped.glyphs.size());
                for (size_t i = 0; i < shaped.glyphs.size(); ++i) ranges->glyphs.push_back(runtimeRun.glyphSourceRange(i));
                for (const auto& cluster : shaped.clusters) {
                    const auto source = item.sourceRangeForTextRange(
                        runtimeRun.textStart + cluster.textStart, runtimeRun.textStart + cluster.textEnd);
                    ranges->clusters.push_back(source);
                    for (size_t glyph = cluster.glyphStart; glyph < std::min<size_t>(cluster.glyphEnd, shaped.glyphs.size()); ++glyph)
                        ranges->glyphs[glyph] = source;
                }
                runtimeRun.sourceRanges = std::move(ranges);
            }
#if defined(DEBUG) && DEBUG
            const uint64_t shapingNanoseconds = shapingTimer.elapsedNanoseconds();
            result.profile.fontResolutionNanoseconds += blobNanoseconds;
            result.profile.shapingNanoseconds += shapingNanoseconds - std::min(shapingNanoseconds, blobNanoseconds);
#endif
            result.usedRealShaping = result.usedRealShaping || runtimeRun.shapingResult().usedRealShaper;
            result.usedFallbackShaping = result.usedFallbackShaping || runtimeRun.shapingResult().usedFallback;
            if (runtimeRun.shapingResult().productionTransactionCommitted) ++result.committedShapingTransactionCount;
            else ++result.abortedShapingTransactionCount;
            if (!runtimeRun.shapingResult().hasGlyphMapping()) {
                result.issues.push_back("shaping produced no glyph mapping for " + fontRun.font.familyName);
            }
            coveredBytes += runtimeRun.textEnd - runtimeRun.textStart;
            result.runs.push_back(std::move(runtimeRun));
        }
    }

    result.completeTextCoverage = coveredBytes == item.text.size();
    result.fontIdentityReady = !result.runs.empty() && std::all_of(result.runs.begin(), result.runs.end(), [](const FontFallbackRuntimeRun& run) {
            return run.shapingResult().retainedFont.valid() && !run.stableFontId().empty() && run.sourceRange.isValid();
        });
    result.fontFallbackCommitReady = result.completeTextCoverage && result.fontIdentityReady && result.missingGlyphCount == 0;
    if (!result.completeTextCoverage) result.issues.push_back("runtime runs do not cover the complete UTF-8 input");
    if (!result.fontIdentityReady) result.issues.push_back("font fallback runs do not expose stable provider identity");
    if (result.missingGlyphCount > 0) result.issues.push_back("font fallback chain contains missing glyphs");
    if (options.requireRealShaping && !result.usedRealShaping) result.issues.push_back("real HarfBuzz shaping was required but unavailable");
    result.ready = !result.runs.empty() && result.completeTextCoverage && result.bidiSourceMapReady &&
                   result.fontFallbackCommitReady && result.missingGlyphCount == 0 &&
                   (!options.requireRealShaping || result.usedRealShaping);
    return result;
}

void FontFallbackRuntime::clearCaches() {
    std::lock_guard<std::mutex> lock(mutex_);
    blobCache_.clear();
    coverageCache_.clear();
    shapingCache_.clear();
    fallbackPlanCache_.clear();
#if defined(DEBUG) && DEBUG
    stats_ = FontFallbackRuntimeStats();
#endif
}

FontFallbackRuntimeStats FontFallbackRuntime::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
#if defined(DEBUG) && DEBUG
    auto result = stats_;
#else
    FontFallbackRuntimeStats result;
#endif
    result.blobCacheBytes = blobCache_.bytes;
    result.coverageCacheBytes = coverageCache_.bytes;
    result.shapingCacheBytes = shapingCache_.bytes;
    result.fallbackPlanCacheBytes = fallbackPlanCache_.bytes;
    return result;
}

}
