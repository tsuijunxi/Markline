//
//  StreamDocumentBuildContext.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamDocumentBuildContext.h"
#include "SyntaxNode.h"
#include "BuildAccessGuard.h"
#include "DiagnosticTimer.h"

#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "ParagraphLayoutRuntime.h"
#include "ResourceSizeRegistry.h"
#include "StreamRenderSession.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

namespace md {
namespace {

class StreamPerformanceTrace final {
public:
    static void write(uint64_t revision, const StreamBuildProfile& profile, bool ready, bool current) {
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
        const StreamParseProfile& parse = profile.parse;
        const char* fallback = parse.fallbackReason.empty() ? "none" : parse.fallbackReason.c_str();
        std::fprintf(stderr, "[MarklineParse] rev=%llu parser=%.3fms astClone=%.3fms snapshot=%.3fms parse=%.3fms\n", static_cast<unsigned long long>(revision), milliseconds(parse.parserNanoseconds), milliseconds(parse.astCloneNanoseconds), milliseconds(parse.snapshotNanoseconds), milliseconds(parse.parseNanoseconds));
        std::fprintf(stderr, "[MarklineStream] rev=%llu bytes=%zu parse=%s parsed=%zu blocks=%zu astReuse=%zu fallback=%s parseTime=%.2fms buildLayout=%.2fms prepare=%.2fms roCache=%s roCheck=%.3fms roClone=%.3fms roBuild=%.3fms measureLayout=%.3fms publish=%.3fms roReuse=%zu ready=%d current=%d\n", static_cast<unsigned long long>(revision), parse.inputBytes, modeName(parse.mode), parse.parsedBytes, parse.blockCount, parse.reusedAstBlockCount, fallback, milliseconds(parse.parseNanoseconds), milliseconds(profile.layoutNanoseconds), milliseconds(profile.totalNanoseconds), profile.renderObjectReuseEnabled ? "on" : "off", milliseconds(profile.reuseCheckNanoseconds), milliseconds(profile.cloneNanoseconds), milliseconds(profile.renderObjectBuildNanoseconds), milliseconds(profile.measureLayoutNanoseconds), milliseconds(profile.publicationNanoseconds), profile.reusedRenderObjectBlockCount, ready ? 1 : 0, current ? 1 : 0);
        std::fprintf(stderr, "[MarklineLayout] rev=%llu setup=%.3fms measure=%.3fms place=%.3fms identity=%.3fms fragments=%.3fms index=%.3fms total=%.3fms\n", static_cast<unsigned long long>(revision), milliseconds(profile.layoutSetupNanoseconds), milliseconds(profile.measureNanoseconds), milliseconds(profile.placementNanoseconds), milliseconds(profile.nodeIdentityNanoseconds), milliseconds(profile.fragmentProjectionNanoseconds), milliseconds(profile.interactionIndexNanoseconds), milliseconds(profile.measureLayoutNanoseconds));
        std::fflush(stderr);
#else
        (void)revision;
        (void)profile;
        (void)ready;
        (void)current;
#endif
    }

private:
    static const char* modeName(StreamParseMode mode) {
        switch (mode) {
            case StreamParseMode::Full: return "FULL";
            case StreamParseMode::Incremental: return "INCREMENTAL";
            case StreamParseMode::Reused: return "REUSED";
            case StreamParseMode::FullFallback: return "FULL_FALLBACK";
        }
        return "UNKNOWN";
    }

    static double milliseconds(uint64_t nanoseconds) { return static_cast<double>(nanoseconds) / 1000000.0; }
};

uint64_t elapsedNanoseconds(std::chrono::steady_clock::time_point start) {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
}

size_t blocksBefore(const StreamDocumentSnapshot& snapshot, int sourceEnd) {
    size_t count = 0;
    for (const auto& block : snapshot.blocks()) {
        if (!block.sourceRange.isValid() || block.sourceRange.end > sourceEnd) break;
        ++count;
    }
    return count;
}

} // namespace

StreamDocumentBuildContext::StreamDocumentBuildContext(std::shared_ptr<RenderDocumentBuilder> builder, std::shared_ptr<ParagraphLayoutRuntime> runtime, RuntimeFactory runtimeFactory, ParseErrorHandler parseErrorHandler, bool renderObjectReuseEnabled)
    : builder_(std::move(builder)), runtime_(std::move(runtime)), runtimeFactory_(std::move(runtimeFactory)), parseErrorHandler_(std::move(parseErrorHandler)), renderObjectReuseEnabled_(renderObjectReuseEnabled) {}

StreamPreparedDocument StreamDocumentBuildContext::prepare(const std::string& content, uint64_t revision, const StreamRenderSession& session) {
    const BuildAccessGuard access(activeOperation_, "StreamDocumentBuildContext");
    // This coarse duration feeds stream backpressure, not just diagnostic output.
    const auto totalStart = std::chrono::steady_clock::now();
    StreamPreparedDocument prepared;
    prepared.revision = revision;
    prepared.resourceGeneration = ResourceSizeRegistry::shared().generation();
    prepared.profile.renderObjectReuseEnabled = renderObjectReuseEnabled_;
    if (!builder_ || !runtime_) return prepared;
    if (!runtime_->fontGenerationIsCurrent()) {
        resetBaseline();
        runtime_ = runtimeFactory_ ? runtimeFactory_() : std::shared_ptr<ParagraphLayoutRuntime>();
        if (!runtime_) return prepared;
    }
    if (parseErrorHandler_) {
        const ParseErrorHandler handler = parseErrorHandler_;
        builder_->callback = [handler, content](const std::string& message) { handler(content, message); };
    }
    prepared.parsedDocument = document_.prepare(content, *builder_);
    prepared.profile.parse = prepared.parsedDocument.profile;
    const bool parsedReady = prepared.parsedDocument.ready() && builder_->parsedDocumentReady();
    prepared.reusableBaseline = parsedReady;
    const bool currentAfterParse = session.canPublishRevision(revision);
    if (!parsedReady || !currentAfterParse) {
        prepared.profile.totalNanoseconds = elapsedNanoseconds(totalStart);
        prepared.profile.prepareNanoseconds = prepared.profile.totalNanoseconds;
        MARKLINE_DIAGNOSTIC(StreamPerformanceTrace::write(revision, prepared.profile, parsedReady, currentAfterParse));
        return prepared;
    }
    prepared.presentation.sourceEnd = content.size();
    if (!session.latestRequest(revision).finalUpdate()) {
        prepared.presentation = StreamPresentation::analyze(content, prepared.parsedDocument.root);
        if (prepared.presentation.pending()) {
            if (publishedDocument_ && publishedParserGeneration_ == builder_->parserGeneration() && publishedResourceGeneration_ == ResourceSizeRegistry::shared().generation() && builder_->canReusePresentation(*publishedDocument_) && runtime_->fontGenerationIsCurrent()) {
                prepared.document = publishedDocument_->withPendingSource(content, prepared.presentation.sourceEnd);
                if (prepared.document) {
                    prepared.profile.totalNanoseconds = elapsedNanoseconds(totalStart);
                    prepared.profile.prepareNanoseconds = prepared.profile.totalNanoseconds;
                    return prepared;
                }
            }
            if (!builder_->preparePresentation(prepared.presentation.sourceEnd)) return prepared;
        }
    }
    const StreamDocumentSnapshot& snapshot = prepared.parsedDocument.snapshot;
    const StreamDocumentSnapshot& baseline = document_.baselineSnapshot();
    prepared.difference.previousBlockCount = baseline.blocks().size();
    prepared.difference.currentBlockCount = snapshot.blocks().size();
    if (renderObjectReuseEnabled_) {
        const DiagnosticTimer checkTimer;
        prepared.difference = snapshot.differenceFrom(baseline);
        prepared.profile.reuseCheckNanoseconds = checkTimer.elapsedNanoseconds();
    }
    size_t reusableSourceBlocks = prepared.profile.parse.reusedAstBlockCount;
    if (prepared.presentation.pending()) reusableSourceBlocks = std::min(reusableSourceBlocks, blocksBefore(snapshot, static_cast<int>(prepared.presentation.sourceEnd)));
    // An unchanged source can still reveal a previously hidden tail when finish() arrives.
    if (publishedPresentationEnd_ >= 0) reusableSourceBlocks = std::min(reusableSourceBlocks, blocksBefore(baseline, publishedPresentationEnd_));
    const size_t reusableBlockCount = std::min(prepared.difference.unchangedPrefixBlockCount, reusableSourceBlocks);
    // Keep paragraph-transaction cache eligibility identical in both comparison modes.
    builder_->setReusableSourcePrefixEnd(snapshot.sourceEndForPrefix(reusableSourceBlocks));
    builder_->setReusableRenderRoot(renderObjectReuseEnabled_ ? publishedRenderRoot_ : nullptr, reusableBlockCount);
    builder_->setParagraphLayoutRuntime(runtime_->forkForNextDocument());
    const DiagnosticTimer layoutTimer;
    prepared.document = builder_->buildParsed();
    prepared.profile.layoutNanoseconds = layoutTimer.elapsedNanoseconds();
    prepared.profile.reusedRenderObjectBlockCount = builder_->reusedBlockRenderObjectCount();
    const RenderDocumentBuilder::BuildProfile& build = builder_->buildProfile();
    prepared.profile.reuseCheckNanoseconds += build.reuseCheckNanoseconds;
    prepared.profile.cloneNanoseconds = build.cloneNanoseconds;
    prepared.profile.renderObjectBuildNanoseconds = build.renderObjectBuildNanoseconds;
    prepared.profile.measureLayoutNanoseconds = build.measureLayoutNanoseconds;
    prepared.profile.layoutSetupNanoseconds = build.layoutSetupNanoseconds;
    prepared.profile.measureNanoseconds = build.measureNanoseconds;
    prepared.profile.placementNanoseconds = build.placementNanoseconds;
    prepared.profile.nodeIdentityNanoseconds = build.nodeIdentityNanoseconds;
    prepared.profile.fragmentProjectionNanoseconds = build.fragmentProjectionNanoseconds;
    prepared.profile.interactionIndexNanoseconds = build.interactionIndexNanoseconds;
    prepared.profile.publicationNanoseconds = build.publicationNanoseconds;
    prepared.profile.metrics = build.metrics;
    prepared.profile.totalNanoseconds = elapsedNanoseconds(totalStart);
    prepared.profile.prepareNanoseconds = prepared.profile.totalNanoseconds;
    MARKLINE_DIAGNOSTIC(StreamPerformanceTrace::write(revision, prepared.profile, prepared.document != nullptr, session.isCurrentRevision(revision)));
    return prepared;
}

bool StreamDocumentBuildContext::commit(StreamPreparedDocument& prepared) {
    const BuildAccessGuard access(activeOperation_, "StreamDocumentBuildContext");
    if (!prepared.document || !prepared.reusableBaseline) return false;
    prepared.reusableBaseline = false;
    // Baseline work contributes to the scheduling duration reported to StreamRenderSession.
    const auto start = std::chrono::steady_clock::now();
    bool committed = false;
    bool failed = false;
    try {
        const std::shared_ptr<const RenderTree> tree = prepared.document->getRenderTree();
        committed = document_.commit(prepared.parsedDocument);
        if (committed) {
            publishedRenderRoot_ = renderObjectReuseEnabled_ && tree ? tree->layoutRoot() : nullptr;
            publishedDocument_ = prepared.document;
            publishedResourceGeneration_ = prepared.resourceGeneration;
            publishedParserGeneration_ = prepared.parsedDocument.parserGeneration;
            publishedPresentationEnd_ = prepared.presentation.pending() ? static_cast<int>(prepared.presentation.sourceEnd) : -1;
        } else {
            resetBaseline();
        }
    } catch (...) {
        // StreamMarkdownDocument commits atomically; retain the previous matching pair.
        failed = true;
    }
    prepared.profile.baselineCommitNanoseconds = elapsedNanoseconds(start);
    prepared.profile.totalNanoseconds = prepared.profile.prepareNanoseconds + prepared.profile.baselineCommitNanoseconds;
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
    std::fprintf(stderr, "[MarklineStreamBaseline] rev=%llu commit=%.3fms total=%.3fms\n", static_cast<unsigned long long>(prepared.revision), prepared.profile.baselineCommitNanoseconds / 1000000.0, prepared.profile.totalNanoseconds / 1000000.0);
#endif
    if (failed) {
        try {
            if (parseErrorHandler_) parseErrorHandler_(prepared.parsedDocument.content, "baseline: commit-failed");
            else if (builder_ && builder_->callback) builder_->callback("baseline: commit-failed");
        } catch (...) {
            // A host error callback cannot roll back the accepted document either.
        }
    }
    return committed;
}

void StreamDocumentBuildContext::resetBaseline() {
    document_.reset();
    publishedRenderRoot_.reset();
    publishedDocument_.reset();
    publishedResourceGeneration_ = 0;
    publishedParserGeneration_ = 0;
    publishedPresentationEnd_ = -1;
}

} // namespace md
