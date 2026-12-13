//
//  diagnostics_build_test.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DiagnosticTrace.h"
#include "PlatformFontBridge.h"
#include "HarfBuzzShapingRequest.h"
#include "HarfBuzzShaperAdapter.h"
#include "DiagnosticTimer.h"
#include "FontCacheDiagnostics.h"
#include "StreamDocumentBuildContext.h"
#include "RenderDocumentBuilder.h"
#include "ParagraphLayoutTransaction.h"
#include "RenderPlan.h"
#include "jni_log.h"
#include "AndroidOpaqueHandleRegistry.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <type_traits>

template<class T> auto hasDiagnostic(int) -> decltype(&T::diagnostic, std::true_type{});
template<class T> std::false_type hasDiagnostic(...);
template<class T> auto hasStableKey(int) -> decltype(&T::stableKey, std::true_type{});
template<class T> std::false_type hasStableKey(...);
#if defined(DEBUG) && DEBUG
static_assert(decltype(hasDiagnostic<md::HarfBuzzShapingRequest>(0))::value, "Debug retains shaping diagnostics");
static_assert(decltype(hasDiagnostic<md::PlatformFontCoverageResult>(0))::value, "Debug retains coverage diagnostics");
static_assert(decltype(hasStableKey<md::HarfBuzzShapingRequest>(0))::value, "Debug retains the serialized request key");
static_assert(decltype(hasDiagnostic<md::HarfBuzzFontHandle>(0))::value, "Debug retains font diagnostics");
static_assert(decltype(hasDiagnostic<md::HarfBuzzAdapterResult>(0))::value, "Debug retains adapter diagnostics");
#else
static_assert(!decltype(hasDiagnostic<md::HarfBuzzShapingRequest>(0))::value, "Release removes shaping diagnostics");
static_assert(!decltype(hasDiagnostic<md::PlatformFontCoverageResult>(0))::value, "Release removes coverage diagnostics");
static_assert(!decltype(hasStableKey<md::HarfBuzzShapingRequest>(0))::value, "Release removes the serialized request key");
static_assert(!decltype(hasDiagnostic<md::HarfBuzzFontHandle>(0))::value, "Release removes font diagnostics");
static_assert(!decltype(hasDiagnostic<md::HarfBuzzAdapterResult>(0))::value, "Release must not retain the diagnostic member");
#endif

template<class T> auto hasStyleToken(int) -> decltype(&T::styleToken, std::true_type{});
template<class T> std::false_type hasStyleToken(...);
template<class T> auto hasLayoutTiming(int) -> decltype(&T::layoutNanoseconds, std::true_type{});
template<class T> std::false_type hasLayoutTiming(...);
#if defined(DEBUG) && DEBUG
static_assert(decltype(hasStyleToken<md::FrameRenderItem>(0))::value, "Debug fragment label");
static_assert(decltype(hasLayoutTiming<md::ParagraphLayoutTransactionResult>(0))::value, "Debug layout timing");
#else
static_assert(!decltype(hasStyleToken<md::FrameRenderItem>(0))::value, "Release has no fragment label");
static_assert(!decltype(hasStyleToken<md::FrameRenderTextRun>(0))::value, "Release has no run label");
static_assert(!decltype(hasStyleToken<md::FrameRenderPayload>(0))::value, "Release has no command label");
static_assert(!decltype(hasLayoutTiming<md::ParagraphLayoutTransactionResult>(0))::value, "Release has no layout timing");
static_assert(sizeof(md::RenderBuildMetrics) == 1, "Release metrics have no storage");
static_assert(sizeof(md::RenderDocumentBuilder::BuildProfile) == 1, "Release builder profile has no storage");
#endif

int __android_log_print(int, const char*, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int written = std::vfprintf(stderr, format, arguments);
    va_end(arguments);
    return written;
}

int main(int argc, const char*[]) {
    assert(!md::diagnostics::loggingEnabled());
    md::diagnostics::streamPublication(0, "disabled-by-default");
    md::diagnostics::CodeBlockTrace disabledCode;
    const bool requestedLogs = argc > 1;
    md::diagnostics::setLoggingEnabled(requestedLogs);
#if defined(DEBUG) && DEBUG
    assert(md::diagnostics::loggingEnabled() == requestedLogs);
#else
    assert(!md::diagnostics::loggingEnabled());
#endif
    disabledCode.highlighted();
    disabledCode.lineCompleted();
    disabledCode.finish("disabled-before-enable", 1, 1);
    // Diagnostic storage disappears in Release; coverage and shaping decisions remain available.
    const auto coverage = md::PlatformFontBridge::resolveCoverage({}, [](const md::PlatformFontCoverageRequest&) {
        md::PlatformFontCoverageResult result;
        result.covered = true;
        result.resolvedFamilyName = "fixture";
        return result;
    });
    assert(coverage.covered && coverage.resolvedFamilyName == "fixture");
    md::HarfBuzzFontRequest fontRequest;
    fontRequest.familyName = "fixture";
    const auto blob = md::HarfBuzzFontBlob::fromBytes("fixture", 0, 1000, {1, 2, 3});
    const auto handle = md::HarfBuzzFontHandle::prepare(fontRequest, blob);
    const auto shaping = md::HarfBuzzShapingRequest::build("text", {}, handle);
    assert(handle.valid() && shaping.canShape());
#if defined(DEBUG) && DEBUG
    assert(!coverage.diagnostic.empty() && !handle.diagnostic.empty() && !shaping.diagnostic.empty());
    assert(!shaping.stableKey.empty());
#endif
    md::PlatformFontCoverageRequest coverageRequest;
    coverageRequest.codePoint = 0x4e2d;
    const auto unavailableCoverage = md::PlatformFontBridge::resolveCoverage(coverageRequest);
    const auto missedCoverage = md::PlatformFontBridge::resolveCoverage(coverageRequest, [](const md::PlatformFontCoverageRequest&) {
        return md::PlatformFontCoverageResult();
    });
    assert(!unavailableCoverage.covered && !missedCoverage.covered);
    assert(unavailableCoverage.request.codePoint == coverageRequest.codePoint && missedCoverage.request.codePoint == coverageRequest.codePoint);
#if defined(DEBUG) && DEBUG
    assert(!unavailableCoverage.diagnostic.empty() && !missedCoverage.diagnostic.empty());
#endif
    const auto invalidHandle = md::HarfBuzzFontHandle::prepare(fontRequest, {});
    assert(!invalidHandle.valid());
#if defined(DEBUG) && DEBUG
    assert(!invalidHandle.diagnostic.empty());
#endif

    const auto invalidRequest = md::HarfBuzzShapingRequest::build("", {}, invalidHandle);
    assert(!invalidRequest.canShape());
#if defined(DEBUG) && DEBUG
    assert(!invalidRequest.diagnostic.empty());
#endif
    md::DiagnosticTimer timer;
    md::RenderBuildMetrics metrics;
#if defined(DEBUG) && DEBUG
    metrics.commandCount = 17;
#endif
    int effects = 0;
#if defined(DEBUG) && DEBUG
    ++effects;
#endif
#if defined(DEBUG) && DEBUG
    __android_log_print(ANDROID_LOG_DEBUG, md::jni::logTag, "jni-debug-%d\n", ++effects);
    __android_log_print(ANDROID_LOG_INFO, md::jni::logTag, "jni-info-%d\n", ++effects);
#endif
    __android_log_print(ANDROID_LOG_ERROR, md::jni::logTag, "jni-error-%d\n", ++effects);
#if defined(DEBUG) && DEBUG
    assert(effects == 4);
    assert(metrics.values().at("commandCount") == 17);
#else
    assert(effects == 1);
    assert(timer.elapsedNanoseconds() == 0);
    assert(metrics.values().empty());
#endif
#if defined(DEBUG) && DEBUG
    md::FontCacheDiagnostics font;
    font.dataHit(); font.dataMiss(); font.dataLoaded(); font.bytesLoaded(4096);
    font.coverageHit(); font.coverageMiss(); font.coverageEvaluated(); font.memoryPurged();
    const auto counts = font.snapshot();
    assert(counts.hits == 1 && counts.misses == 1 && counts.loads == 1 && counts.loadedBytes == 4096);
    assert(counts.coverageHits == 1 && counts.coverageMisses == 1 && counts.coverageEvaluations == 1);
    assert(counts.memoryPressurePurges == 1);
    font.clear(false);
    assert(font.snapshot().hits == 0 && font.snapshot().memoryPressurePurges == 1);
    font.clear(true);
    assert(font.snapshot().memoryPressurePurges == 0);
#else
    const md::CoreTextFontDataCacheStats counts;
    assert(counts.hits == 0 && counts.loadedBytes == 0 && counts.memoryPressurePurges == 0);
#endif
    // Release must keep handle ownership/capacity behavior without cumulative instrumentation.
    md::AndroidOpaqueHandleRegistry<int, md::AndroidOpaqueHandleDomain::Builder> registry(1);
    const auto first = registry.insert(std::make_shared<int>(1));
    assert(first != 0 && registry.telemetry().live == 1);
    assert(registry.insert(std::make_shared<int>(2)) == 0);
    assert(!registry.remove(0));
    assert(registry.acquire(first) && *registry.acquire(first) == 1);
    assert(registry.remove(first) && !registry.remove(first));
    assert(registry.insert(std::make_shared<int>(3)) != 0);
    assert(registry.drain() == 1);
    const auto handles = registry.telemetry();
    assert(handles.live == 0);
#if defined(DEBUG) && DEBUG
    assert(handles.inserted == 2 && handles.capacityRejected == 1);
    assert(handles.removed == 1 && handles.invalidRemove == 2);
    assert(handles.drained == 1 && handles.drainCalls == 1);
#else
    assert(handles.inserted == 0 && handles.capacityRejected == 0);
    assert(handles.removed == 0 && handles.invalidRemove == 0);
    assert(handles.drained == 0 && handles.drainCalls == 0);
#endif
    md::StreamBuildProfile profile;
    md::diagnostics::streamBuild(7, profile, true, true);
    md::diagnostics::streamCommit(7, profile);
    md::diagnostics::streamPublication(7, "PUBLISHED");
    md::diagnostics::astReuseRejected("test-reason");
    md::diagnostics::renderPlanRejected("test-reason");
    md::diagnostics::CodeBlockTrace code;
    code.highlighted(); code.lineCompleted(); code.finish("cpp", 12, 1);
    md::diagnostics::setLoggingEnabled(false);
    assert(!md::diagnostics::loggingEnabled());
    md::diagnostics::streamPublication(8, "disabled-after-toggle");
    code.finish("disabled-after-toggle", 12, 1);
}
