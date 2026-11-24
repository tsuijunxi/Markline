//
//  diagnostics_build_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DiagnosticTrace.h"
#include "DiagnosticTimer.h"
#include "FontCacheDiagnostics.h"
#include "StreamDocumentBuildContext.h"
#include "jni_log.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>

int __android_log_print(int, const char*, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int written = std::vfprintf(stderr, format, arguments);
    va_end(arguments);
    return written;
}

int main() {
    md::DiagnosticTimer timer;
    md::RenderBuildMetrics metrics;
    metrics.commandCount = 17;
    int effects = 0;
    MARKLINE_DIAGNOSTIC(++effects);
    LOGD("jni-debug-%d\n", ++effects);
    LOGI("jni-info-%d\n", ++effects);
    LOGE("jni-error-%d\n", ++effects);
#if MARKLINE_DEBUG_DIAGNOSTICS
    assert(effects == 4);
    assert(metrics.values().at("commandCount") == 17);
#else
    assert(effects == 1);
    assert(timer.elapsedNanoseconds() == 0);
    assert(metrics.values().empty());
#endif
    md::FontCacheDiagnostics font;
    font.dataHit(); font.dataMiss(); font.dataLoaded(); font.bytesLoaded(4096);
    font.coverageHit(); font.coverageMiss(); font.coverageEvaluated(); font.memoryPurged();
    const auto counts = font.snapshot();
#if MARKLINE_DEBUG_DIAGNOSTICS
    assert(counts.hits == 1 && counts.misses == 1 && counts.loads == 1 && counts.loadedBytes == 4096);
    assert(counts.coverageHits == 1 && counts.coverageMisses == 1 && counts.coverageEvaluations == 1);
    assert(counts.memoryPressurePurges == 1);
    font.clear(false);
    assert(font.snapshot().hits == 0 && font.snapshot().memoryPressurePurges == 1);
#else
    assert(sizeof(md::FontCacheDiagnostics) == 1);
    assert(counts.hits == 0 && counts.loadedBytes == 0 && counts.memoryPressurePurges == 0);
#endif
    font.clear(true);
    assert(font.snapshot().memoryPressurePurges == 0);
    md::StreamBuildProfile profile;
    md::diagnostics::streamBuild(7, profile, true, true);
    md::diagnostics::streamCommit(7, profile);
    md::diagnostics::streamPublication(7, "PUBLISHED");
    md::diagnostics::astReuseRejected("test-reason");
    md::diagnostics::renderPlanRejected("test-reason");
    md::diagnostics::CodeBlockTrace code;
    code.highlighted(); code.lineCompleted(); code.finish("cpp", 12, 1);
}
