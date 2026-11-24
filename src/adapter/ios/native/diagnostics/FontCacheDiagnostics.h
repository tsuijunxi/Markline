//
//  FontCacheDiagnostics.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "DiagnosticConfig.h"
#include <cstddef>
#include <cstdint>
#if MARKLINE_DEBUG_DIAGNOSTICS
#include <atomic>
#endif

namespace md {
struct CoreTextFontDataCacheStats {
    size_t hits = 0;
    size_t misses = 0;
    size_t loads = 0;
    size_t loadedBytes = 0;
    size_t maxEntries = 0;
    size_t maxBytes = 0;
    size_t coverageHits = 0;
    size_t coverageMisses = 0;
    size_t coverageEvaluations = 0;
    size_t maxCoverageEntries = 0;
    size_t memoryPressurePurges = 0;
    uint64_t lastRolloverGeneration = 0;
    uint64_t rolloverNotificationSequence = 0;
    size_t rolloverObserverCount = 0;
};

// Cache ownership, limits and generation tracking remain with the font provider.
class FontCacheDiagnostics final {
public:
#if MARKLINE_DEBUG_DIAGNOSTICS
    void dataHit();
    void dataMiss();
    void dataLoaded();
    void bytesLoaded(size_t bytes);
    void coverageHit();
    void coverageMiss();
    void coverageEvaluated();
    void memoryPurged();
    CoreTextFontDataCacheStats snapshot() const;
    void clear(bool resetPurgeCount);
private:
    std::atomic<size_t> fontDataCacheHits_{0};
    std::atomic<size_t> fontDataCacheMisses_{0};
    std::atomic<size_t> fontDataCacheLoads_{0};
    std::atomic<size_t> fontDataCacheLoadedBytes_{0};
    std::atomic<size_t> fontCoverageCacheHits_{0};
    std::atomic<size_t> fontCoverageCacheMisses_{0};
    std::atomic<size_t> fontCoverageEvaluations_{0};
    std::atomic<size_t> memoryPressurePurges_{0};
#else
    void dataHit() {}
    void dataMiss() {}
    void dataLoaded() {}
    void bytesLoaded(size_t) {}
    void coverageHit() {}
    void coverageMiss() {}
    void coverageEvaluated() {}
    void memoryPurged() {}
    CoreTextFontDataCacheStats snapshot() const { return {}; }
    void clear(bool) {}
#endif
};
} // namespace md
