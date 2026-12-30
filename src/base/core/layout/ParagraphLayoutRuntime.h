//
//  ParagraphLayoutRuntime.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ParagraphLayoutTransaction.h"

#include <memory>

namespace md {

class ParagraphRenderNode;

class ParagraphLayoutRuntime {
public:
    ParagraphLayoutRuntime(std::shared_ptr<ParagraphLayoutTransactionExecutor> executor, ParagraphLayoutTransactionExecutionOptions options, size_t documentGeneration, uint64_t fontGeneration);

    std::shared_ptr<const ParagraphLayoutTransactionResult> execute(ParagraphLayoutTransactionRequest request) const;
    std::shared_ptr<ParagraphLayoutRuntime> forkForNextDocument() const;

    static size_t nextDocumentGeneration();

    size_t documentGeneration() const { return documentGeneration_; }
    uint64_t fontGeneration() const { return fontGeneration_; }
    bool fontGenerationIsCurrent() const;
    bool sharesLayoutInputsWith(const ParagraphLayoutRuntime& other) const;

private:
    friend class RenderDocumentBuilder;
    friend class ParagraphRenderNode;
    friend class CodeLineRenderNode;
    std::shared_ptr<const ParagraphLayoutTransactionResult> executeForProjection(ParagraphLayoutTransactionRequest request, SourceRange range,
        const ParagraphRenderNode* target = nullptr) const;

    // Scoped to one synchronous tree build. Retained environments must not
    // keep the batch alive or enrol transactions from a later revision.
    struct ProjectionBatch {
        size_t sourceEnd = 0;
        const ParagraphRenderNode* target = nullptr;
        std::shared_ptr<const ParagraphLayoutTransactionResult> previous;
        // Both trees are pinned by the synchronous builder for this batch only.
        const ParagraphRenderNode* previousNode = nullptr;
        std::vector<std::weak_ptr<ParagraphLayoutTransactionResult>> pending;
        void finish();
    };
    std::weak_ptr<ProjectionBatch> projectionBatch_;
    std::shared_ptr<ParagraphLayoutTransactionExecutor> executor_;
    std::shared_ptr<const ParagraphLayoutTransactionExecutionOptions> options_;
    // A fork copies this identity along with the immutable options.
    uint64_t cacheNamespace_;
    size_t documentGeneration_ = 1;
    uint64_t fontGeneration_ = 1;
};

} // namespace md
