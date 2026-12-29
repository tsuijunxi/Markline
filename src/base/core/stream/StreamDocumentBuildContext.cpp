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
#include "DiagnosticTrace.h"

#include "RenderDocumentBuilder.h"
#include "RenderDocument.h"
#include "ParagraphLayoutRuntime.h"
#include "ResourceSizeRegistry.h"
#include "StreamRenderSession.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace md {
namespace {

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

bool containsCustomSyntax(const std::shared_ptr<SyntaxNode>& node) {
    if (!node || node->isCustomInline() || node->isCustomContainer()) return true;
    return std::any_of(node->mChildren.begin(), node->mChildren.end(), containsCustomSyntax);
}

} // namespace

// The UI must consume a ready index rather than perform a full first-use build.
// Skip work already invalidated by newer input; the session still arbitrates
// publication after preparation, including revisions arriving during this call.
void StreamDocumentBuildContext::preparePlaybackIndex(StreamPreparedDocument& prepared, const StreamRenderSession& session, size_t stableBlocks) {
    if (!prepared.document || !session.canPublishRevision(prepared.revision)) return;
#if defined(DEBUG) && DEBUG
    const auto start = std::chrono::steady_clock::now();
#endif
    if (renderObjectReuseEnabled_ && publishedDocument_ && publishedParserGeneration_ == builder_->parserGeneration() &&
        publishedResourceGeneration_ == prepared.resourceGeneration && builder_->canReusePresentation(*publishedDocument_) &&
        runtime_->fontGenerationIsCurrent()) prepared.document->preparePlaybackFrom(*publishedDocument_, stableBlocks, playbackScratch_);
    // Warm the index even if the prefix could not be reused. No frame is consumed here.
    prepared.document->playbackPlanFor(prepared.document->presentationSnapshot(), &playbackScratch_);
#if defined(DEBUG) && DEBUG
    prepared.profile.playbackPreparationNanoseconds += elapsedNanoseconds(start);
#endif
}

StreamDocumentBuildContext::StreamDocumentBuildContext(std::shared_ptr<RenderDocumentBuilder> builder, std::shared_ptr<ParagraphLayoutRuntime> runtime, RuntimeFactory runtimeFactory, ParseErrorHandler parseErrorHandler, bool renderObjectReuseEnabled, bool preparesPlayback)
    : builder_(std::move(builder)), runtime_(std::move(runtime)), runtimeFactory_(std::move(runtimeFactory)), parseErrorHandler_(std::move(parseErrorHandler)), renderObjectReuseEnabled_(renderObjectReuseEnabled), preparesPlayback_(preparesPlayback) {}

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
#if defined(DEBUG) && DEBUG
        diagnostics::streamBuild(revision, prepared.profile, parsedReady, currentAfterParse);
#endif
        return prepared;
    }
    prepared.presentation.sourceEnd = content.size();
    if (!session.latestRequest(revision).finalUpdate()) {
        prepared.presentation = StreamPresentation::analyze(content, prepared.parsedDocument.root, builder_->parserExtensions().allowedCustomHtmlTags);
        if (prepared.presentation.pending()) {
            // Sharing the entire pending tree skips measurement. Even when the
            // visible source is unchanged, a host element may have changed.
            if (publishedDocument_ && publishedPresentationEnd_ == static_cast<int>(prepared.presentation.sourceEnd) &&
                publishedParserGeneration_ == builder_->parserGeneration() &&
                publishedResourceGeneration_ == ResourceSizeRegistry::shared().generation() &&
                builder_->canReusePresentation(*publishedDocument_) && runtime_->fontGenerationIsCurrent() &&
                !containsCustomSyntax(prepared.parsedDocument.root)) {
                prepared.document = publishedDocument_->withPendingSnapshot(builder_->parsedSourceSnapshot(), prepared.presentation.sourceEnd);
                if (prepared.document) {
                    if (preparesPlayback_) preparePlaybackIndex(prepared, session);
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
    const DiagnosticTimer checkTimer;
    const auto difference = snapshot.differenceFrom(baseline);
    if (renderObjectReuseEnabled_) prepared.difference = difference;
#if defined(DEBUG) && DEBUG
    prepared.profile.reuseCheckNanoseconds = checkTimer.elapsedNanoseconds();
#endif
    // Parsing a block again does not invalidate its committed layout. Validate
    // semantic/source equivalence independently of the parser's AST clone count.
    const auto previousPublication = publishedDocument_ ? publishedDocument_->presentationSnapshot() : nullptr;
    size_t reusableSourceBlocks = previousPublication && publishedParserGeneration_ == prepared.parsedDocument.parserGeneration
        ? difference.unchangedPrefixBlockCount : 0;
    // A hidden definition can already resolve links in the full parse baseline,
    // while the displayed prefix still has the old meaning. Do not reuse that
    // presentation across the definition's reveal boundary.
    if ((prepared.presentation.pending() && content.find("]:", prepared.presentation.sourceEnd) != std::string::npos) ||
        (publishedPresentationEnd_ >= 0 && previousPublication &&
            previousPublication->sourceContent.find("]:", static_cast<size_t>(publishedPresentationEnd_)) != std::string::npos))
        reusableSourceBlocks = 0;
    for (size_t index = 0; index < reusableSourceBlocks; ++index) {
        const auto& block = snapshot.blocks()[index];
        if (!block.sourceRange.isValid()) {
            reusableSourceBlocks = index;
            break;
        }
    }
    if (reusableSourceBlocks) {
        const size_t end = static_cast<size_t>(snapshot.sourceEndForPrefix(reusableSourceBlocks));
        if (end > previousPublication->sourceContent.size() || end > content.size() ||
            content.compare(0, end, previousPublication->sourceContent, 0, end) != 0) reusableSourceBlocks = 0;
    }
    if (prepared.presentation.pending()) reusableSourceBlocks = std::min(reusableSourceBlocks, blocksBefore(snapshot, static_cast<int>(prepared.presentation.sourceEnd)));
    // An unchanged source can still reveal a previously hidden tail when finish() arrives.
    if (publishedPresentationEnd_ >= 0) reusableSourceBlocks = std::min(reusableSourceBlocks, blocksBefore(baseline, publishedPresentationEnd_));
    // Custom blocks may change size even with identical source. Remeasure them
    // and limit the pre-layout paragraph cache to the first such block.
    RenderBuildInputs inputs;
    inputs.previousRoot = renderObjectReuseEnabled_ ? publishedRenderRoot_ : nullptr;
    if (inputs.previousRoot && previousPublication && publishedParserGeneration_ == prepared.parsedDocument.parserGeneration)
        inputs.previousTree = previousPublication->tree;
    if (inputs.previousTree) {
        inputs.previousSplit = previousPublication->blockContainers;
        if (!inputs.previousSplit) inputs.previousPlan = previousPublication->plan;
    }
    inputs.reusableBlockCount = renderObjectReuseEnabled_ ? reusableSourceBlocks : 0;
    size_t paragraphPrefix = reusableSourceBlocks;
    for (size_t index = 0; index < reusableSourceBlocks; ++index) {
        if (!containsCustomSyntax(prepared.parsedDocument.root->mChildren[index])) continue;
        paragraphPrefix = std::min(paragraphPrefix, index);
        if (!inputs.previousRoot) break;
        if (inputs.rebuildBlocks.empty()) inputs.rebuildBlocks.resize(reusableSourceBlocks);
        inputs.rebuildBlocks[index] = true;
    }
    inputs.reusableSourcePrefixEnd = snapshot.sourceEndForPrefix(paragraphPrefix);
    inputs.paragraphRuntime = runtime_->forkForNextDocument();
    const DiagnosticTimer layoutTimer;
    prepared.document = builder_->buildParsed(std::move(inputs));
#if defined(DEBUG) && DEBUG
    prepared.profile.layoutNanoseconds = layoutTimer.elapsedNanoseconds();
#endif
    prepared.profile.reusedRenderObjectBlockCount = builder_->reusedBlockRenderObjectCount();
#if defined(DEBUG) && DEBUG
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
#endif
    // After layout, preparePlaybackFrom validates the actual block geometry,
    // attachment labels and text runs. Offer the whole source-stable prefix:
    // unchanged custom elements need not invalidate the rows following them.
    if (preparesPlayback_) preparePlaybackIndex(prepared, session, renderObjectReuseEnabled_ ? reusableSourceBlocks : 0);
    prepared.profile.totalNanoseconds = elapsedNanoseconds(totalStart);
    prepared.profile.prepareNanoseconds = prepared.profile.totalNanoseconds;
#if defined(DEBUG) && DEBUG
    diagnostics::streamBuild(revision, prepared.profile, prepared.document != nullptr, session.isCurrentRevision(revision));
#endif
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
    diagnostics::streamCommit(prepared.revision, prepared.profile);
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
