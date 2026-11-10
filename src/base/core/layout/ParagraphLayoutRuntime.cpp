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
    if (!executor_) return {};
    request.generation = documentGeneration_;
    request.fontGeneration = fontGeneration_;
    return std::make_shared<const ParagraphLayoutTransactionResult>(executor_->executeInCacheNamespace(request, *options_, cacheNamespace_));
}

std::shared_ptr<ParagraphLayoutRuntime> ParagraphLayoutRuntime::forkForNextDocument() const {
    auto runtime = std::make_shared<ParagraphLayoutRuntime>(*this);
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
