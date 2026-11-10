//
//  FontFallbackRuntime.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFallbackRuntime.h"
#include "HarfBuzzGlyphRunProduction.h"
#include "Font.h"

#include "DiagnosticTimer.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace md {
namespace {

std::string blobKey(const PlatformFontBridgeRequest& request) {
    std::ostringstream out;
    out << PlatformFontBridge::kindName(request.kind) << "|" << request.familyName << "|style=" << request.fontStyle << "|size=" << request.fontSize
        << "|lang=" << request.language << "|id=" << request.platformFontId << "|generation=" << request.fontGeneration;
    return out.str();
}

std::string coverageKey(const PlatformFontCoverageRequest& request) {
    return blobKey(request.font) + "|cp=" + std::to_string(request.codePoint);
}

std::string shapingKey(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontRequest& fontRequest, const HarfBuzzAdapterOptions& adapterOptions) {
    std::string key;
    key.reserve(text.size() + options.fontName.size() + fontRequest.familyName.size() + 192);
    key.append("text=").append(text);
    key.append("|family=").append(options.fontName);
    key.append("|style=").append(std::to_string(options.fontStyle));
    key.append("|size=").append(std::to_string(options.fontSize));
    key.append("|lang=").append(options.language);
    key.append("|direction=").append(std::to_string(static_cast<int>(options.direction)));
    key.append("|features=").append(options.featurePolicyKey());
    key.append("|script=").append(adapterOptions.script);
    key.append("|font=").append(fontRequest.familyName);
    key.append("|font-style=").append(std::to_string(fontRequest.fontStyle));
    key.append("|font-size=").append(std::to_string(fontRequest.fontSize));
    key.append("|font-lang=").append(fontRequest.language);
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
    std::ostringstream out;
    out << "text=" << text << "|primary=" << options.primaryFont.familyName << ":" << options.primaryFont.fontStyle << ":" << options.primaryFont.fontSize
        << "|fallback=" << options.fallbackFont.familyName << ":" << options.fallbackFont.fontStyle << ":" << options.fallbackFont.fontSize
        << "|emoji=" << options.emojiFont.familyName << ":" << options.emojiFont.fontStyle << ":" << options.emojiFont.fontSize
        << "|generation=" << fontGeneration << "|language=" << language << "|platform=" << static_cast<int>(platform);
    return out.str();
}

void remapFallbackSourceRanges(FontFallbackResolverResult& result, SourceRange targetRange) {
    if (!targetRange.isValid()) return;
    const int delta = targetRange.start;
    for (auto& run : result.plan.runs) {
        if (run.sourceRange.isValid()) {
            run.sourceRange.start += delta;
            run.sourceRange.end += delta;
        }
    }
    for (auto& point : result.codePoints) {
        if (point.sourceRange.isValid()) {
            point.sourceRange.start += delta;
            point.sourceRange.end += delta;
        }
    }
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
    HarfBuzzShapingTransactionResult transaction = HarfBuzzShapingTransactionResult::execute(text, options, fontRequest, provider, relativeOptions);
    HarfBuzzAdapterResult shaped = transaction.contract.adapterResult;
    const size_t cost = cacheBytes(shaped);
    auto retained = cacheOptions.maxShapingCacheEntries && cost <= cacheOptions.maxShapingCacheBytes
        ? std::make_shared<const HarfBuzzAdapterResult>(shaped) : nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        shapingCache_.insert(key, std::move(retained), cost, cacheOptions.maxShapingCacheEntries, cacheOptions.maxShapingCacheBytes);
    }
    remapSourceRanges(shaped.shapedRun, adapterOptions.sourceRange);
    shaped.request = HarfBuzzShapingRequest::build(text, options, shaped.fontHandle, adapterOptions.script, adapterOptions.sourceRange);
    return shaped;
}

FontFallbackResolverResult FontFallbackRuntime::resolveFallbackCached(const std::string& text, const FontFallbackOptions& options, const PlatformFontCoverageProvider& coverageProvider, SourceRange sourceRange, const FontFallbackRuntimeOptions& cacheOptions) const {
    const std::string key = fallbackPlanKey(text, options, cacheOptions.fontGeneration, cacheOptions.shaperOptions.language, cacheOptions.platform);
    std::shared_ptr<const FontFallbackResolverResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = fallbackPlanCache_.find(key, cacheOptions.maxFallbackPlanCacheEntries, cacheOptions.maxFallbackPlanCacheBytes);
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.fallbackPlanHits; else ++stats_.fallbackPlanMisses);
    }
    if (hit) {
        FontFallbackResolverResult cached = *hit;
        remapFallbackSourceRanges(cached, sourceRange);
        return cached;
    }

    FontFallbackResolverResult resolved = FontFallbackResolverResult::resolve(text, options, coverageProvider, SourceRange{0, static_cast<int>(text.size())});
    const size_t cost = cacheBytes(resolved);
    auto retained = cacheOptions.maxFallbackPlanCacheEntries && cost <= cacheOptions.maxFallbackPlanCacheBytes
        ? std::make_shared<const FontFallbackResolverResult>(resolved) : nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fallbackPlanCache_.insert(key, std::move(retained), cost, cacheOptions.maxFallbackPlanCacheEntries, cacheOptions.maxFallbackPlanCacheBytes);
    }
    remapFallbackSourceRanges(resolved, sourceRange);
    return resolved;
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
    const size_t cost = sizeof(blob) + blob.byteSize() + blob.familyName.capacity() + blob.fingerprint.capacity()
        + (blob.horizontalAdvances ? blob.horizontalAdvances->size() * sizeof(double) : 0);
    auto retained = std::make_shared<const HarfBuzzFontBlob>(blob);
    std::lock_guard<std::mutex> lock(mutex_);
    blobCache_.insert(key, std::move(retained), cost, options.maxBlobCacheEntries, options.maxBlobCacheBytes);
    return blob;
}

PlatformFontCoverageResult FontFallbackRuntime::resolveCoverage(const PlatformFontCoverageRequest& request, const PlatformFontCoverageProvider& explicitProvider, const FontFallbackRuntimeOptions& options) const {
    const std::string key = coverageKey(request);
    std::shared_ptr<const PlatformFontCoverageResult> hit;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hit = coverageCache_.find(key, options.maxCoverageCacheEntries, options.maxCoverageCacheBytes);
        MARKLINE_DIAGNOSTIC(if (hit) ++stats_.coverageHits; else ++stats_.coverageMisses);
    }
    if (hit) return *hit;

    PlatformFontCoverageResult result;
    result.request = request;
    if (explicitProvider) {
        result = PlatformFontBridge::resolveCoverage(request, explicitProvider);
    } else {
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

    PlatformFontCoverageProvider effectiveCoverage;
    if (coverageProvider_ || blobProvider_) {
        effectiveCoverage = [this, &options](const PlatformFontCoverageRequest& request) {
            return resolveCoverage(request, coverageProvider_, options);
        };
    }

    size_t coveredBytes = 0;
    for (const BidiRun& bidiRun : result.bidiParagraph.logicalRuns) {
        if (bidiRun.textEnd <= bidiRun.textStart || bidiRun.textEnd > item.text.size()) continue;
        const std::string bidiText = item.text.substr(bidiRun.textStart, bidiRun.textEnd - bidiRun.textStart);
        const SourceRange bidiSource = offsetRange(item.sourceRange, bidiRun.textStart, bidiRun.textEnd);
        const DiagnosticTimer fallbackTimer;
        FontFallbackResolverResult fallback = resolveFallbackCached(
            bidiText, styledOptions.fallbackOptions, effectiveCoverage, bidiSource, styledOptions);
        result.profile.fontResolutionNanoseconds += fallbackTimer.elapsedNanoseconds();
        for (const auto& resolution : fallback.codePoints) {
            if (!resolution.covered) ++result.missingGlyphCount;
        }

        for (const FontFallbackRun& fontRun : fallback.plan.runs) {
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
            result.runs.push_back(runtimeRun);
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
