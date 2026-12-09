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

void remapSourceRanges(ShapedTextRun& run, SourceRange targetRange) {
    if (!targetRange.isValid()) return;
    const int delta = targetRange.start;
    for (auto& glyph : run.glyphs) {
        if (glyph.sourceRange.isValid()) {
            glyph.sourceRange.start += delta;
            glyph.sourceRange.end += delta;
        }
    }
    for (auto& cluster : run.clusters) {
        if (cluster.sourceRange.isValid()) {
            cluster.sourceRange.start += delta;
            cluster.sourceRange.end += delta;
        }
    }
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
    size_t bytes = sizeof(value) + value.request.text.capacity() + value.request.stableKey.capacity() + value.shapedRun.text.capacity();
    bytes += value.shapedRun.glyphs.capacity() * sizeof(GlyphPosition) + value.shapedRun.clusters.capacity() * sizeof(TextCluster);
    bytes += value.request.features.capacity() * sizeof(OpenTypeFeature) + value.fontHandle.blob.data.capacity();
    bytes += value.request.familyName.capacity() + value.request.language.capacity() + value.request.script.capacity();
    bytes += value.request.fontBlobFingerprint.capacity() + value.request.diagnostic.capacity() + value.diagnostic.capacity();
    bytes += value.fontHandle.cacheKey.capacity() + value.fontHandle.diagnostic.capacity() + value.fontHandle.request.familyName.capacity();
    for (const auto& feature : value.request.features) bytes += feature.tag.capacity();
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
    : blobProvider_(blobProvider), coverageProvider_(coverageProvider) {}

HarfBuzzAdapterResult FontFallbackRuntime::shapeCached(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontRequest& fontRequest, const HarfBuzzFontProvider& provider, const HarfBuzzAdapterOptions& adapterOptions, const FontFallbackRuntimeOptions& cacheOptions) const {
    const std::string key = shapingKey(text, options, fontRequest, adapterOptions);
    std::shared_ptr<const HarfBuzzAdapterResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = shapingCache_.find(key, cacheOptions.maxShapingCacheEntries, cacheOptions.maxShapingCacheBytes);
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.shapingHits; else ++stats_.shapingMisses);
    }
    if (hit) {
        HarfBuzzAdapterResult cached = *hit;
        remapSourceRanges(cached.shapedRun, adapterOptions.sourceRange);
        cached.request = HarfBuzzShapingRequest::build(text, options, cached.fontHandle, adapterOptions.script, adapterOptions.sourceRange);
        return cached;
    }

    HarfBuzzAdapterOptions relativeOptions = adapterOptions;
    relativeOptions.sourceRange = SourceRange{0, static_cast<int>(text.size())};
    auto validated = HarfBuzzGlyphRunProductionContract::shape(text, options, fontRequest, provider, relativeOptions);
    HarfBuzzAdapterResult shaped = std::move(validated.adapterResult);
    // The request is rebuilt below for the caller's source range. Discard it
    // before copying the cache payload, not after copying its text/features.
    shaped.request = HarfBuzzShapingRequest();
    const size_t cost = cacheBytes(shaped);
    auto retained = cacheOptions.maxShapingCacheEntries && cost <= cacheOptions.maxShapingCacheBytes
        ? std::make_shared<HarfBuzzAdapterResult>(shaped) : nullptr;
    const size_t retainedCost = retained ? cacheBytes(*retained) : cost;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shapingCache_.insert(key, std::move(retained), retainedCost, cacheOptions.maxShapingCacheEntries, cacheOptions.maxShapingCacheBytes);
    }
    remapSourceRanges(shaped.shapedRun, adapterOptions.sourceRange);
    shaped.request = HarfBuzzShapingRequest::build(text, options, shaped.fontHandle, adapterOptions.script, adapterOptions.sourceRange);
    return shaped;
}

std::shared_ptr<const FontFallbackResolverResult> FontFallbackRuntime::resolveFallbackCached(const std::string& text, const FontFallbackOptions& options, const PlatformFontCoverageProvider& coverageProvider, const FontFallbackRuntimeOptions& cacheOptions) const {
    const std::string key = fallbackPlanKey(text, options, cacheOptions.fontGeneration, cacheOptions.shaperOptions.language, cacheOptions.platform);
    std::shared_ptr<const FontFallbackResolverResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = fallbackPlanCache_.find(key, cacheOptions.maxFallbackPlanCacheEntries, cacheOptions.maxFallbackPlanCacheBytes);
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.fallbackPlanHits; else ++stats_.fallbackPlanMisses);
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
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.blobHits; else ++stats_.blobMisses);
    }
    if (hit) return *hit;

    HarfBuzzFontBlob blob = blobProvider_ ? blobProvider_(request) : HarfBuzzFontBlob();
    if (blob.isValid() && blob.fingerprint.empty()) {
        blob.fingerprint = HarfBuzzShapingRequest::computeFontBlobFingerprint(blob);
    }
    if (blob.isValid() && blob.sharedData) {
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
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.coverageHits; else ++stats_.coverageMisses);
    }
    if (hit) return *hit;

    PlatformFontCoverageResult result;
    if (coverageProvider_) {
        result = PlatformFontBridge::resolveCoverage(request, coverageProvider_);
    } else {
        result.request = request;
        const HarfBuzzFontBlob blob = resolveBlob(request.font, options);
        result.covered = blob.isValid() && HarfBuzzTextShaper::fontCoversCodePoint(blob.bytes(), blob.byteSize(), request.codePoint, blob.faceIndex);
        if (result.covered) result.resolvedFamilyName = request.font.familyName;
    }

    const size_t cost = sizeof(result) + result.resolvedFamilyName.capacity() + request.font.familyName.capacity() + request.font.language.capacity();
    auto retained = std::make_shared<const PlatformFontCoverageResult>(result);
    std::lock_guard<std::mutex> lock(mutex_);
    coverageCache_.insert(key, std::move(retained), cost, options.maxCoverageCacheEntries, options.maxCoverageCacheBytes);
    return result;
}

FontFallbackRuntimeResult FontFallbackRuntime::shapeParagraph(const InlineItem& item, const FontFallbackRuntimeOptions& options) const {
    FontFallbackRuntimeResult result;
    result.item = item;
    if (item.type != InlineItemType::TextRun || item.text.empty()) {
        result.issues.push_back("font fallback runtime requires a non-empty text run");
        return result;
    }

    FontFallbackRuntimeOptions styledOptions = options;
    const int style = (item.style.bold ? Font::BOLD : 0) | (item.style.italic ? Font::ITALIC : 0);
    styledOptions.shaperOptions.fontStyle |= style;
    styledOptions.fallbackOptions.primaryFont.fontStyle |= style;
    styledOptions.fallbackOptions.fallbackFont.fontStyle |= style;
    styledOptions.fallbackOptions.emojiFont.fontStyle |= style;
    const double fontScale = item.style.fontScale();
    if (fontScale != 1.0) {
        const auto scaledFontSize = [fontScale](int size) {
            return std::max(1, static_cast<int>(std::lround(size * fontScale)));
        };
        styledOptions.shaperOptions.fontSize = scaledFontSize(styledOptions.shaperOptions.fontSize);
        styledOptions.fallbackOptions.primaryFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.primaryFont.fontSize);
        styledOptions.fallbackOptions.fallbackFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.fallbackFont.fontSize);
        styledOptions.fallbackOptions.emojiFont.fontSize = scaledFontSize(styledOptions.fallbackOptions.emojiFont.fontSize);
    }
    const DiagnosticTimer bidiTimer;
    FriBidiResolver bidiResolver;
    result.bidiParagraph = options.paragraphBidi ? sliceBidiParagraph(*options.paragraphBidi, options.paragraphTextOffset,
                             options.paragraphTextOffset + item.text.size(), item.sourceRange)
        : bidiResolver.resolve(item.text, item.sourceRange);
    result.profile.bidiNanoseconds = bidiTimer.elapsedNanoseconds();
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
    } coverageLookup;
    PlatformFontCoverageProvider effectiveCoverage;
    if (coverageProvider_ || blobProvider_) {
        effectiveCoverage = [this, &options, &coverageLookup](const PlatformFontCoverageRequest& request) {
            if (coverageLookup.prefixSize == 0 || !sameCoverageFont(coverageLookup.font, request.font)) {
                coverageLookup.font = request.font;
                coverageLookup.key = blobKey(request.font);
                coverageLookup.key.append("|cp=");
                coverageLookup.prefixSize = coverageLookup.key.size();
            } else {
                coverageLookup.key.resize(coverageLookup.prefixSize);
            }
            coverageLookup.key.append(std::to_string(request.codePoint));
            return resolveCoverage(request, coverageLookup.key, options);
        };
    }

    size_t coveredBytes = 0;
    for (const BidiRun& bidiRun : result.bidiParagraph.logicalRuns) {
        if (bidiRun.textEnd <= bidiRun.textStart || bidiRun.textEnd > item.text.size()) continue;
        const std::string bidiText = item.text.substr(bidiRun.textStart, bidiRun.textEnd - bidiRun.textStart);
        const DiagnosticTimer fallbackTimer;
        const auto fallback = resolveFallbackCached(
            bidiText, styledOptions.fallbackOptions, effectiveCoverage, styledOptions);
        // Only run boundaries are adjusted here. Absolute/entity source mapping
        // is applied below when runtime runs and glyphs are produced.
        auto fontRuns = fallback->plan.runs;
        // Resolve ASCII spaces between Latin runs contextually (UAX #24, 5.1).
        // The cached raw coverage and per-code-point script records stay unchanged.
        joinLatinSpaceRuns(fontRuns, bidiText);
        result.profile.fontResolutionNanoseconds += fallbackTimer.elapsedNanoseconds();
        result.missingGlyphCount += fallback->missingGlyphCount;

        // The first resolved bidi span already tells us its font-run count.
        // Reserve once; later spans keep the vector's normal geometric growth.
        if (result.runs.empty()) result.runs.reserve(fontRuns.size());
        for (const FontFallbackRun& fontRun : fontRuns) {
            FontFallbackRuntimeRun runtimeRun;
            runtimeRun.textStart = bidiRun.textStart + fontRun.textStart;
            runtimeRun.textEnd = bidiRun.textStart + fontRun.textEnd;
            runtimeRun.text = item.text.substr(runtimeRun.textStart, runtimeRun.textEnd - runtimeRun.textStart);
            runtimeRun.sourceRange = offsetRange(item.sourceRange, runtimeRun.textStart, runtimeRun.textEnd);
            runtimeRun.font = fontRun.font;
            runtimeRun.script = fontRun.script;
            runtimeRun.direction = bidiRun.direction;
            runtimeRun.embeddingLevel = static_cast<unsigned int>(bidiRun.level);

            TextShaperOptions runOptions = styledOptions.shaperOptions;
            runOptions.fontName = fontRun.font.familyName;
            runOptions.fontStyle = fontRun.font.fontStyle;
            runOptions.fontSize = fontRun.font.fontSize;
            runOptions.direction = bidiRun.direction;
            const PlatformFontBridgeRequest platformRequest = bridgeRequest(fontRun.font, styledOptions);
            uint64_t blobNanoseconds = 0;
            HarfBuzzFontProvider provider = [this, platformRequest, &styledOptions, &blobNanoseconds](const HarfBuzzFontRequest&) {
                const DiagnosticTimer timer;
                auto blob = resolveBlob(platformRequest, styledOptions);
                blobNanoseconds += timer.elapsedNanoseconds();
                return blob;
            };
            HarfBuzzAdapterOptions adapterOptions;
            adapterOptions.script = UnicodeTextPreparer::scriptName(fontRun.script);
            adapterOptions.sourceRange = runtimeRun.sourceRange;
            adapterOptions.fontGeneration = styledOptions.fontGeneration;
            adapterOptions.allowFallback = styledOptions.allowFallbackShaper;
            const DiagnosticTimer shapingTimer;
            runtimeRun.shaping = shapeCached(runtimeRun.text, runOptions, PlatformFontBridge::harfBuzzRequest(platformRequest), provider, adapterOptions,
                                              styledOptions);
            // Cached shaping stays relative to displayed bytes. Project source
            // ranges only on the returned copy, so different entity maps can share glyphs.
            if (!item.textSourceRanges.empty()) {
                runtimeRun.sourceRange = item.sourceRangeForTextRange(runtimeRun.textStart, runtimeRun.textEnd);
                runtimeRun.shaping.request.sourceRange = runtimeRun.sourceRange;
                auto& shaped = runtimeRun.shaping.shapedRun;
                for (auto& cluster : shaped.clusters) {
                    cluster.sourceRange = item.sourceRangeForTextRange(
                        runtimeRun.textStart + cluster.textStart, runtimeRun.textStart + cluster.textEnd);
                    for (size_t glyph = cluster.glyphStart; glyph < std::min(cluster.glyphEnd, shaped.glyphs.size()); ++glyph) {
                        shaped.glyphs[glyph].sourceRange = cluster.sourceRange;
                    }
                }
            }
            const uint64_t shapingNanoseconds = shapingTimer.elapsedNanoseconds();
            result.profile.fontResolutionNanoseconds += blobNanoseconds;
            result.profile.shapingNanoseconds += shapingNanoseconds - std::min(shapingNanoseconds, blobNanoseconds);
            runtimeRun.stableFontId = runtimeRun.shaping.fontHandle.cacheKey;
            result.usedRealShaping = result.usedRealShaping || runtimeRun.shaping.usedRealShaper;
            result.usedFallbackShaping = result.usedFallbackShaping || runtimeRun.shaping.usedFallback;
            if (runtimeRun.shaping.productionTransactionCommitted) ++result.committedShapingTransactionCount;
            else ++result.abortedShapingTransactionCount;
            if (!runtimeRun.shaping.hasGlyphMapping()) {
                result.issues.push_back("shaping produced no glyph mapping for " + fontRun.font.familyName);
            }
            coveredBytes += runtimeRun.textEnd - runtimeRun.textStart;
            result.runs.push_back(std::move(runtimeRun));
        }
    }

    result.completeTextCoverage = coveredBytes == item.text.size();
    result.fontIdentityReady = !result.runs.empty() && std::all_of(result.runs.begin(), result.runs.end(), [](const FontFallbackRuntimeRun& run) {
            return run.shaping.fontHandle.valid() && run.stableFontId == run.shaping.fontHandle.cacheKey && run.sourceRange.isValid();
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
    stats_ = FontFallbackRuntimeStats();
}

FontFallbackRuntimeStats FontFallbackRuntime::stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto result = stats_;
    result.blobCacheBytes = blobCache_.bytes;
    result.coverageCacheBytes = coverageCache_.bytes;
    result.shapingCacheBytes = shapingCache_.bytes;
    result.fallbackPlanCacheBytes = fallbackPlanCache_.bytes;
    return result;
}

}
