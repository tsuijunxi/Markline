//
//  FontCacheDiagnostics.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontCacheDiagnostics.h"
#if MARKLINE_DEBUG_DIAGNOSTICS
namespace md {
void FontCacheDiagnostics::dataHit() { fontDataCacheHits_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::dataMiss() { fontDataCacheMisses_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::dataLoaded() { fontDataCacheLoads_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::bytesLoaded(size_t bytes) { fontDataCacheLoadedBytes_.fetch_add(bytes, std::memory_order_relaxed); }
void FontCacheDiagnostics::coverageHit() { fontCoverageCacheHits_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::coverageMiss() { fontCoverageCacheMisses_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::coverageEvaluated() { fontCoverageEvaluations_.fetch_add(1, std::memory_order_relaxed); }
void FontCacheDiagnostics::memoryPurged() { memoryPressurePurges_.fetch_add(1, std::memory_order_relaxed); }

CoreTextFontDataCacheStats FontCacheDiagnostics::snapshot() const {
    CoreTextFontDataCacheStats stats;
    stats.hits = fontDataCacheHits_.load(std::memory_order_relaxed);
    stats.misses = fontDataCacheMisses_.load(std::memory_order_relaxed);
    stats.loads = fontDataCacheLoads_.load(std::memory_order_relaxed);
    stats.loadedBytes = fontDataCacheLoadedBytes_.load(std::memory_order_relaxed);
    stats.coverageHits = fontCoverageCacheHits_.load(std::memory_order_relaxed);
    stats.coverageMisses = fontCoverageCacheMisses_.load(std::memory_order_relaxed);
    stats.coverageEvaluations = fontCoverageEvaluations_.load(std::memory_order_relaxed);
    stats.memoryPressurePurges = memoryPressurePurges_.load(std::memory_order_relaxed);
    return stats;
}

void FontCacheDiagnostics::clear(bool resetPurgeCount) {
    fontDataCacheHits_.store(0, std::memory_order_relaxed);
    fontDataCacheMisses_.store(0, std::memory_order_relaxed);
    fontDataCacheLoads_.store(0, std::memory_order_relaxed);
    fontDataCacheLoadedBytes_.store(0, std::memory_order_relaxed);
    fontCoverageCacheHits_.store(0, std::memory_order_relaxed);
    fontCoverageCacheMisses_.store(0, std::memory_order_relaxed);
    fontCoverageEvaluations_.store(0, std::memory_order_relaxed);
    if (resetPurgeCount) memoryPressurePurges_.store(0, std::memory_order_relaxed);
}
} // namespace md
#endif
