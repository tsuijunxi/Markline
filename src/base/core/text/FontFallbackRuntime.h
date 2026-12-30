//
//  FontFallbackRuntime.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "FontFallbackPlan.h"
#include "FriBidiResolver.h"
#include "HarfBuzzShaperAdapter.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

namespace md {

struct FontFallbackRuntimeOptions {
    FontFallbackOptions fallbackOptions;
    TextShaperOptions shaperOptions;
    PlatformFontBridgeKind platform = PlatformFontBridgeKind::Unknown;
    bool allowFallbackShaper = true;
    bool requireRealShaping = false;
    uint64_t fontGeneration = 0;
    size_t maxBlobCacheEntries = 16;
    size_t maxCoverageCacheEntries = 4096;
    size_t maxShapingCacheEntries = 512;
    size_t maxFallbackPlanCacheEntries = 512;
    size_t maxBlobCacheBytes = 64 * 1024 * 1024;
    size_t maxCoverageCacheBytes = 2 * 1024 * 1024;
    size_t maxShapingCacheBytes = 16 * 1024 * 1024;
    size_t maxFallbackPlanCacheBytes = 16 * 1024 * 1024;
    std::shared_ptr<const BidiParagraph> paragraphBidi;
    size_t paragraphTextOffset = 0;
};

// Source mapping belongs to a request; cached glyphs remain relative and immutable.
struct ShapingSourceRanges {
    std::vector<SourceRange> glyphs;
    std::vector<SourceRange> clusters;
};

struct FontFallbackRuntimeRun {
    size_t textStart = 0;
    size_t textEnd = 0;
    SourceRange sourceRange;
    FontFallbackCandidate font;
    UnicodeScript script = UnicodeScript::Unknown;
    TextDirection direction = TextDirection::LeftToRight;
    unsigned int embeddingLevel = 0;
    std::shared_ptr<const HarfBuzzAdapterResult> shaping;
    int sourceRangeOffset = 0;
    std::shared_ptr<const ShapingSourceRanges> sourceRanges;

    // The immutable shaping owner retains the font identity for this run.
    const std::string& stableFontId() const { return shapingResult().retainedFont.cacheKey; }

    const HarfBuzzAdapterResult& shapingResult() const {
        if (shaping) return *shaping;
        static const HarfBuzzAdapterResult empty;
        return empty;
    }
    SourceRange glyphSourceRange(size_t index) const {
        if (sourceRanges && index < sourceRanges->glyphs.size()) return sourceRanges->glyphs[index];
        return bindSource(shapingResult().shapedRun.glyphs[index].sourceRange);
    }
    SourceRange clusterSourceRange(size_t index) const {
        if (sourceRanges && index < sourceRanges->clusters.size()) return sourceRanges->clusters[index];
        return bindSource(shapingResult().shapedRun.clusters[index].sourceRange);
    }
private:
    SourceRange bindSource(SourceRange range) const {
        if (range.isValid()) { range.start += sourceRangeOffset; range.end += sourceRangeOffset; }
        return range;
    }
};

#if defined(DEBUG) && DEBUG
struct FontFallbackRuntimeProfile {
    uint64_t bidiNanoseconds = 0;
    uint64_t fontResolutionNanoseconds = 0;
    uint64_t shapingNanoseconds = 0;
    size_t reusedShapingRuns = 0;
    size_t reusedCoverageBytes = 0;
};

#endif

struct FontFallbackRuntimeResult {
    BidiParagraph bidiParagraph;
    std::vector<FontFallbackRuntimeRun> runs;
    size_t missingGlyphCount = 0;
    bool usedFriBidi = false;
    bool usedRealShaping = false;
    bool usedFallbackShaping = false;
    size_t committedShapingTransactionCount = 0;
    size_t abortedShapingTransactionCount = 0;
    bool completeTextCoverage = false;
    bool bidiSourceMapReady = false;
    bool fontFallbackCommitReady = false;
    bool fontIdentityReady = false;
    bool ready = false;
#if defined(DEBUG) && DEBUG
    FontFallbackRuntimeProfile profile;
#endif
    std::vector<std::string> issues;
};

struct FontFallbackRuntimeStats {
    size_t blobHits = 0;
    size_t blobMisses = 0;
    size_t coverageHits = 0;
    size_t coverageMisses = 0;
    size_t shapingHits = 0;
    size_t shapingMisses = 0;
    size_t fallbackPlanHits = 0;
    size_t fallbackPlanMisses = 0;
    size_t blobCacheBytes = 0;
    size_t coverageCacheBytes = 0;
    size_t shapingCacheBytes = 0;
    size_t fallbackPlanCacheBytes = 0;
};

// Only opt in when a nominal glyph authoritatively selects the requested family.
// Custom provider callbacks keep their existing decisions by default.
enum class FontCoveragePolicy { ProviderOnly, LoadedFaceThenProvider };

class FontFallbackRuntime {
public:
    FontFallbackRuntime(PlatformFontBlobProvider blobProvider = PlatformFontBlobProvider(), PlatformFontCoverageProvider coverageProvider = PlatformFontCoverageProvider());

    FontFallbackRuntime(PlatformFontBlobProvider blobProvider, PlatformFontCoverageProvider coverageProvider, FontCoveragePolicy coveragePolicy);

    FontFallbackRuntimeResult shapeParagraph(const InlineItem& item, const FontFallbackRuntimeOptions& options) const;
    void clearCaches();
    FontFallbackRuntimeStats stats() const;

private:
    friend class ParagraphLayoutTransactionExecutor;
    // Only the projection executor has verified the unchanged runtime,
    // typography, generation, source start and input prefix.
    FontFallbackRuntimeResult shapeWithPrevious(const InlineItem& item, const FontFallbackRuntimeOptions& options,
                                                const FontFallbackRuntimeResult* previous, size_t* copiedBytes) const;
    FontFallbackRuntimeResult shapeResolvedParagraph(const InlineItem& item, const FontFallbackRuntimeOptions& options,
                                                     const FontFallbackRuntimeResult* previous, size_t* copiedBytes) const;
    HarfBuzzFontBlob resolveBlob(const PlatformFontBridgeRequest& request, const FontFallbackRuntimeOptions& options) const;
    PlatformFontCoverageResult resolveCoverage(const PlatformFontCoverageRequest& request, const std::string& key, const FontFallbackRuntimeOptions& options) const;
    std::shared_ptr<const HarfBuzzAdapterResult> shapeCached(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontRequest& fontRequest, const HarfBuzzFontProvider& provider, const HarfBuzzAdapterOptions& adapterOptions, const FontFallbackRuntimeOptions& cacheOptions) const;
    // Keeps per-code-point coverage records immutable; callers copy only the runs they adjust.
    std::shared_ptr<const FontFallbackResolverResult> resolveFallbackCached(const std::string& text, const FontFallbackOptions& options, const PlatformFontCoverageProvider& coverageProvider, const FontFallbackRuntimeOptions& cacheOptions) const;

    // Caller holds mutex_. Values are immutable so copying/remapping can happen after unlocking.
    template<class Value> struct Cache {
        struct Entry { std::shared_ptr<const Value> value; size_t cost; };
        std::unordered_map<std::string, Entry> entries;
        size_t bytes = 0;

        void trim(size_t count, size_t budget) {
            while (!entries.empty() && (entries.size() > count || bytes > budget)) {
                auto entry = entries.begin();
                bytes -= entry->second.cost;
                entries.erase(entry);
            }
        }

        std::shared_ptr<const Value> find(const std::string& key, size_t count, size_t budget) {
            if (!count || !budget) return {};
            trim(count, budget);
            auto found = entries.find(key);
            return found == entries.end() ? nullptr : found->second.value;
        }

        void insert(const std::string& key, std::shared_ptr<const Value> value, size_t payloadBytes, size_t count, size_t budget) {
            if (!value || !count || !budget) return;
            const size_t cost = sizeof(Entry) + key.size() + payloadBytes;
            auto old = entries.find(key);
            if (old != entries.end()) { bytes -= old->second.cost; entries.erase(old); }
            trim(count, budget);
            if (cost > budget) return;
            trim(count - 1, budget - cost);
            entries.emplace(key, Entry{std::move(value), cost});
            bytes += cost;
        }

        void clear() {
            entries.clear();
            bytes = 0;
        }
    };

    PlatformFontBlobProvider blobProvider_;
    PlatformFontCoverageProvider coverageProvider_;
    mutable std::mutex mutex_;
    mutable Cache<HarfBuzzFontBlob> blobCache_;
    mutable Cache<PlatformFontCoverageResult> coverageCache_;
    mutable Cache<HarfBuzzAdapterResult> shapingCache_;
    mutable Cache<FontFallbackResolverResult> fallbackPlanCache_;
#if defined(DEBUG) && DEBUG
    mutable FontFallbackRuntimeStats stats_;
#endif
    FontCoveragePolicy coveragePolicy_ = FontCoveragePolicy::ProviderOnly;
};


}
