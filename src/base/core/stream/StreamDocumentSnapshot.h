//
//  StreamDocumentSnapshot.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InlineItem.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md {

class SyntaxNode;

struct StreamBlockFingerprint final {
    std::string stableNodeId;
    std::string nodeName;
    SourceRange sourceRange;
    uint64_t digest = 0;
    uint64_t sourceDigest = 0;
    bool containsCustom = false;

    bool operator==(const StreamBlockFingerprint& other) const;
};

struct StreamDocumentDifference final {
    size_t unchangedPrefixBlockCount = 0;
    size_t previousBlockCount = 0;
    size_t currentBlockCount = 0;

    bool unchanged() const { return previousBlockCount == currentBlockCount && unchangedPrefixBlockCount == currentBlockCount; }
    size_t firstChangedBlockIndex() const { return unchangedPrefixBlockCount; }
};

// Owned by one preparation. Source stability is only an upper bound: a
// different font, paint, resource or custom element can shorten later stages.
struct DocumentDelta final {
    uint64_t baseRevision = 0;
    uint64_t baseGeneration = 0;
    uint64_t revision = 0;
    size_t sourceStableBlocks = 0;
    int sourcePrefixEnd = 0;
    int paragraphPrefixEnd = 0;
    size_t renderBlockLimit = 0;
    bool layoutInvalidated = true;
    bool paintInvalidated = true;
    bool resourcesChanged = true;
    bool pendingOnly = false;
    size_t playbackBlockLimit() const {
        return layoutInvalidated || paintInvalidated || resourcesChanged ? 0 : renderBlockLimit;
    }
};

class StreamDocumentSnapshot final {
public:
    // The caller must verify that source bytes in the reused prefix have not changed.
    // AST structure is always hashed, including cloned prefix nodes.
    static StreamDocumentSnapshot capture(const std::string& source, const std::shared_ptr<SyntaxNode>& root, const StreamDocumentSnapshot* unchangedSource = nullptr, size_t unchangedSourceBlockCount = 0);

    StreamDocumentDifference differenceFrom(const StreamDocumentSnapshot& previous) const;
    const std::vector<StreamBlockFingerprint>& blocks() const;
    bool matchesPrefix(const StreamDocumentSnapshot& previous, size_t count) const;
    int sourceEndForPrefix(size_t blockCount) const;
    bool empty() const { return !blocks_ || blocks_->empty(); }
    size_t mappedPrefix() const { return mappedPrefix_; }
    size_t nodeCount() const { return nodeCount_; }

private:
    using Blocks = std::vector<StreamBlockFingerprint>;
    // A commit shares immutable fingerprints. A weak identity allows only the
    // exact baseline checked during capture to skip subsequent comparisons.
    std::shared_ptr<const Blocks> blocks_;
    std::weak_ptr<const Blocks> checkedAgainst_;
    size_t checkedPrefix_ = 0;
    size_t commonPrefix(const StreamDocumentSnapshot& previous, size_t limit) const;
    size_t mappedPrefix_ = 0;
    size_t nodeCount_ = 0;
};

} // namespace md
