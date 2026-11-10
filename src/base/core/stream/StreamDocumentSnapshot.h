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

    bool operator==(const StreamBlockFingerprint& other) const;
};

struct StreamDocumentDifference final {
    size_t unchangedPrefixBlockCount = 0;
    size_t previousBlockCount = 0;
    size_t currentBlockCount = 0;

    bool unchanged() const { return previousBlockCount == currentBlockCount && unchangedPrefixBlockCount == currentBlockCount; }
    size_t firstChangedBlockIndex() const { return unchangedPrefixBlockCount; }
};

class StreamDocumentSnapshot final {
public:
    // The caller must verify that source bytes in the reused prefix have not changed.
    // AST structure is always hashed, including cloned prefix nodes.
    static StreamDocumentSnapshot capture(const std::string& source, const std::shared_ptr<SyntaxNode>& root, const StreamDocumentSnapshot* unchangedSource = nullptr, size_t unchangedSourceBlockCount = 0);

    StreamDocumentDifference differenceFrom(const StreamDocumentSnapshot& previous) const;
    const std::vector<StreamBlockFingerprint>& blocks() const { return blocks_; }
    int sourceEndForPrefix(size_t blockCount) const;
    bool empty() const { return blocks_.empty(); }
    size_t nodeCount() const { return nodeCount_; }

private:
    std::vector<StreamBlockFingerprint> blocks_;
    size_t nodeCount_ = 0;
};

} // namespace md
