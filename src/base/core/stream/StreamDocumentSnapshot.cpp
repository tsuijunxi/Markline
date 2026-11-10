//
//  StreamDocumentSnapshot.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamDocumentSnapshot.h"

#include "SyntaxNode.h"

#include <algorithm>

namespace md {
namespace {

constexpr uint64_t kFnvOffset = 1469598103934665603ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

void hashBytes(uint64_t& hash, const std::string& bytes) {
    for (const unsigned char byte : bytes) {
        hash ^= byte;
        hash *= kFnvPrime;
    }
}

void hashBytes(uint64_t& hash, const char* bytes, size_t length) {
    for (size_t index = 0; index < length; ++index) {
        hash ^= static_cast<unsigned char>(bytes[index]);
        hash *= kFnvPrime;
    }
}

void hashNumber(uint64_t& hash, uint64_t value) {
    for (size_t index = 0; index < sizeof(value); ++index) {
        hash ^= static_cast<unsigned char>((value >> (index * 8)) & 0xffu);
        hash *= kFnvPrime;
    }
}

void hashString(uint64_t& hash, const std::string& value) {
    hashNumber(hash, value.size());
    hashBytes(hash, value);
}

size_t hashNode(uint64_t& hash, const std::shared_ptr<SyntaxNode>& node) {
    if (!node) return 0;
    size_t nodeCount = 1;
    hashString(hash, node->getName());
    hashString(hash, node->stableNodeId());
    hashNumber(hash, static_cast<uint64_t>(node->getNodeCode()));
    hashNumber(hash, static_cast<uint64_t>(node->getNodeType()));
    hashNumber(hash, node->textSourceIsAtomic() ? 1 : 0);
    const SourceRange range = node->getSourceRange();
    hashNumber(hash, static_cast<uint64_t>(std::max(0, range.start)));
    hashNumber(hash, static_cast<uint64_t>(std::max(0, range.end)));
    hashNumber(hash, node->mAttributes.size());
    for (const auto& attribute : node->mAttributes) {
        hashString(hash, attribute.first);
        hashString(hash, attribute.second);
    }
    hashNumber(hash, node->mChildren.size());
    for (const auto& child : node->mChildren) {
        hashNumber(hash, child ? 1 : 0);
        nodeCount += hashNode(hash, child);
    }
    return nodeCount;
}

uint64_t sourceDigest(const std::string& source, SourceRange range) {
    uint64_t hash = kFnvOffset;
    if (range.isValid()) {
        const size_t start = std::min(source.size(), static_cast<size_t>(std::max(0, range.start)));
        const size_t end = std::min(source.size(), static_cast<size_t>(std::max(range.start, range.end)));
        if (end > start) hashBytes(hash, source.data() + start, end - start);
    }
    return hash;
}

} // namespace

bool StreamBlockFingerprint::operator==(const StreamBlockFingerprint& other) const {
    return stableNodeId == other.stableNodeId && nodeName == other.nodeName && sourceRange.start == other.sourceRange.start && sourceRange.end == other.sourceRange.end && digest == other.digest;
}

StreamDocumentSnapshot StreamDocumentSnapshot::capture(const std::string& source, const std::shared_ptr<SyntaxNode>& root, const StreamDocumentSnapshot* unchangedSource, size_t unchangedSourceBlockCount) {
    StreamDocumentSnapshot snapshot;
    if (!root) return snapshot;
    snapshot.nodeCount_ = 1;
    snapshot.blocks_.reserve(root->mChildren.size());
    for (size_t index = 0; index < root->mChildren.size(); ++index) {
        const auto& child = root->mChildren[index];
        if (!child) continue;
        StreamBlockFingerprint block;
        block.stableNodeId = child->stableNodeId();
        block.nodeName = child->getName();
        block.sourceRange = child->getSourceRange();
        const auto* previous = unchangedSource && index < unchangedSourceBlockCount && index < unchangedSource->blocks_.size() ? &unchangedSource->blocks_[index] : nullptr;
        const bool sameSourceRange = previous && previous->sourceRange.start == block.sourceRange.start && previous->sourceRange.end == block.sourceRange.end;
        block.sourceDigest = sameSourceRange ? previous->sourceDigest : sourceDigest(source, block.sourceRange);
        block.digest = kFnvOffset;
        snapshot.nodeCount_ += hashNode(block.digest, child);
        hashNumber(block.digest, block.sourceDigest);
        snapshot.blocks_.push_back(std::move(block));
    }
    return snapshot;
}

StreamDocumentDifference StreamDocumentSnapshot::differenceFrom(const StreamDocumentSnapshot& previous) const {
    StreamDocumentDifference difference;
    difference.previousBlockCount = previous.blocks_.size();
    difference.currentBlockCount = blocks_.size();
    const size_t comparable = std::min(previous.blocks_.size(), blocks_.size());
    while (difference.unchangedPrefixBlockCount < comparable && previous.blocks_[difference.unchangedPrefixBlockCount] == blocks_[difference.unchangedPrefixBlockCount]) {
        ++difference.unchangedPrefixBlockCount;
    }
    return difference;
}

int StreamDocumentSnapshot::sourceEndForPrefix(size_t blockCount) const {
    if (blockCount == 0 || blocks_.empty()) return 0;
    const size_t last = std::min(blockCount, blocks_.size()) - 1;
    return blocks_[last].sourceRange.isValid() ? blocks_[last].sourceRange.end : 0;
}

} // namespace md
