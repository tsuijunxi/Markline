//
//  ParagraphLayoutRuntime.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphLayoutRuntime.h"

#include <algorithm>
#include <atomic>

namespace md {
namespace {

std::atomic<size_t> documentGenerationSequence{1};
std::atomic<uint64_t> runtimeCacheNamespaceSequence{1};

}

ParagraphLayoutRuntime::ParagraphLayoutRuntime(std::shared_ptr<ParagraphLayoutTransactionExecutor> executor, ParagraphLayoutTransactionExecutionOptions options, size_t documentGeneration, uint64_t fontGeneration)
    : executor_(std::move(executor)),
      options_(std::make_shared<const ParagraphLayoutTransactionExecutionOptions>(std::move(options))),
      cacheNamespace_(runtimeCacheNamespaceSequence.fetch_add(1, std::memory_order_relaxed)),
      documentGeneration_(std::max<size_t>(1, documentGeneration)),
      fontGeneration_(std::max<uint64_t>(1, fontGeneration)) {}

std::shared_ptr<const ParagraphLayoutTransactionResult> ParagraphLayoutRuntime::execute(ParagraphLayoutTransactionRequest request) const {
    return executeForProjection(std::move(request), {});
}

std::shared_ptr<const ParagraphLayoutTransactionResult> ParagraphLayoutRuntime::executeForProjection(
    ParagraphLayoutTransactionRequest request, SourceRange range, const ParagraphRenderNode* target) const {
    if (!executor_) return {};
    request.generation = documentGeneration_;
    request.fontGeneration = fontGeneration_;
    const auto batch = projectionBatch_.lock();
    const auto* previous = target && batch && target == batch->target ? batch->previous.get() : nullptr;
    auto result = executor_->executeInCacheNamespace(request, *options_, cacheNamespace_, previous);
    if (!request.allowCacheReuse && !request.cacheResult && range.isValid()) {
        if (batch && static_cast<size_t>(range.end) < batch->sourceEnd)
            batch->pending.emplace_back(result);
    }
    return result;
}

void ParagraphLayoutRuntime::ProjectionBatch::finish() {
    // Only newly measured, uncached nodes can be in this list. In particular,
    // never walk (or modify) the committed prefix shared with playback readers.
    for (const auto& entry : pending) {
        auto result = entry.lock();
        if (!result || !result->published) continue;
        for (auto& line : result->paragraphFrame.lines)
            line.children.reset();
        result->inlineFramesReleased = true;
    }
}

std::shared_ptr<ParagraphLayoutRuntime> ParagraphLayoutRuntime::forkForNextDocument() const {
    auto runtime = std::make_shared<ParagraphLayoutRuntime>(*this);
    runtime->projectionBatch_.reset();
    runtime->documentGeneration_ = nextDocumentGeneration();
    return runtime;
}

size_t ParagraphLayoutRuntime::nextDocumentGeneration() {
    return documentGenerationSequence.fetch_add(1, std::memory_order_relaxed);
}

bool ParagraphLayoutRuntime::fontGenerationIsCurrent() const {
    return !options_->currentFontGeneration || options_->currentFontGeneration() == fontGeneration_;
}

bool ParagraphLayoutRuntime::sharesLayoutInputsWith(const ParagraphLayoutRuntime& other) const {
    return executor_ == other.executor_ && options_ == other.options_ && fontGeneration_ == other.fontGeneration_;
}

} // namespace md
