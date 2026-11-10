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
    std::shared_ptr<ParagraphLayoutTransactionExecutor> executor_;
    std::shared_ptr<const ParagraphLayoutTransactionExecutionOptions> options_;
    // A fork copies this identity along with the immutable options.
    uint64_t cacheNamespace_;
    size_t documentGeneration_ = 1;
    uint64_t fontGeneration_ = 1;
};

} // namespace md
