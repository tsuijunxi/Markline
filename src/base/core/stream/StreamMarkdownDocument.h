//
//  StreamMarkdownDocument.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "StreamDocumentSnapshot.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace md {

class SyntaxNode;
class RenderDocumentBuilder;

enum class StreamParseMode {
    Full,
    Incremental,
    Reused,
    FullFallback
};

struct StreamParseProfile final {
    StreamParseMode mode = StreamParseMode::Full;
    size_t inputBytes = 0;
    size_t parsedBytes = 0;
    size_t blockCount = 0;
    size_t reusedAstBlockCount = 0; // Blocks cloned from the baseline without reparsing.
#if defined(DEBUG) && DEBUG
    uint64_t parseNanoseconds = 0;
    uint64_t parserNanoseconds = 0;
    uint64_t astCloneNanoseconds = 0;
    uint64_t snapshotNanoseconds = 0;
#endif
    std::string fallbackReason;
};

struct StreamParsedDocument final {
    uint64_t parserGeneration = 0;
    std::string content;
    std::shared_ptr<SyntaxNode> root;
    StreamDocumentSnapshot snapshot;
    StreamParseProfile profile;

    bool ready() const { return root != nullptr; }

private:
    friend class StreamMarkdownDocument;
    std::shared_ptr<const std::string> source_;
    std::weak_ptr<const SyntaxNode> preparedFrom_;
    size_t stableCount_ = 0;
    size_t resumedTableRows_ = 0;
};

// Mutable parse baseline; prepare, commit, reset and snapshot reads require caller serialization.
class StreamMarkdownDocument final {
public:
    StreamParsedDocument prepare(const std::string& content, RenderDocumentBuilder& builder);
    // Unsupported extension clones disable baseline reuse; the prepared document remains usable.
    bool commit(const StreamParsedDocument& document);
    void reset();
    const StreamDocumentSnapshot& baselineSnapshot() const { return baselineSnapshot_; }

private:
    friend class StreamDocumentBuildContext;
    StreamParsedDocument parseFull(const std::string& content, RenderDocumentBuilder& builder, StreamParseMode mode, std::string fallbackReason) const;
    StreamParsedDocument parseIncrementally(const std::string& content, RenderDocumentBuilder& builder) const;
    bool canParseIncrementally(const std::string& content, const RenderDocumentBuilder& builder, std::string& reason) const;

    std::shared_ptr<const std::string> baselineContent_;
    std::shared_ptr<const SyntaxNode> baselineRoot_; // Private snapshot, never exposed to builders or callers.
    StreamDocumentSnapshot baselineSnapshot_;
    uint64_t baselineParserGeneration_ = 0;
};

} // namespace md
