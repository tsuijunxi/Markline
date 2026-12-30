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

size_t hashNode(uint64_t& hash, const std::shared_ptr<SyntaxNode>& node, bool& custom) {
    if (!node) { custom = true; return 0; }
    custom = custom || node->isCustomInline() || node->isCustomContainer();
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
        nodeCount += hashNode(hash, child, custom);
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
    return containsCustom == other.containsCustom && stableNodeId == other.stableNodeId && nodeName == other.nodeName && sourceRange.start == other.sourceRange.start && sourceRange.end == other.sourceRange.end && digest == other.digest;
}

StreamDocumentSnapshot StreamDocumentSnapshot::capture(const std::string& source, const std::shared_ptr<SyntaxNode>& root, const StreamDocumentSnapshot* unchangedSource, size_t unchangedSourceBlockCount) {
    StreamDocumentSnapshot snapshot;
    if (!root) return snapshot;
    snapshot.nodeCount_ = 1;
    auto blocks = std::make_shared<Blocks>();
    blocks->reserve(root->mChildren.size());
    if (unchangedSource) snapshot.checkedAgainst_ = unchangedSource->blocks_;
    for (size_t index = 0; index < root->mChildren.size(); ++index) {
        const auto& child = root->mChildren[index];
        if (!child) continue;
        StreamBlockFingerprint block;
        block.stableNodeId = child->stableNodeId();
        block.nodeName = child->getName();
        block.sourceRange = child->getSourceRange();
        if (snapshot.mappedPrefix_ == index && block.sourceRange.isValid()) ++snapshot.mappedPrefix_;
        const auto* previous = unchangedSource && index < unchangedSourceBlockCount && index < unchangedSource->blocks().size() ? &unchangedSource->blocks()[index] : nullptr;
        const bool sameSourceRange = previous && previous->sourceRange.start == block.sourceRange.start && previous->sourceRange.end == block.sourceRange.end;
        block.sourceDigest = sameSourceRange ? previous->sourceDigest : sourceDigest(source, block.sourceRange);
        block.digest = kFnvOffset;
        snapshot.nodeCount_ += hashNode(block.digest, child, block.containsCustom);
        hashNumber(block.digest, block.sourceDigest);
        if (previous && snapshot.checkedPrefix_ == index && blocks->size() == index && *previous == block)
            ++snapshot.checkedPrefix_;
        blocks->push_back(std::move(block));
    }
    snapshot.blocks_ = std::move(blocks);
    return snapshot;
}

const std::vector<StreamBlockFingerprint>& StreamDocumentSnapshot::blocks() const {
    static const Blocks empty;
    return blocks_ ? *blocks_ : empty;
}

size_t StreamDocumentSnapshot::commonPrefix(const StreamDocumentSnapshot& previous, size_t limit) const {
    const auto& before = previous.blocks();
    const auto& current = blocks();
    limit = std::min(limit, std::min(before.size(), current.size()));
    if (!limit || previous.blocks_ == blocks_) return limit;
    size_t count = checkedPrefix_ && checkedAgainst_.lock() == previous.blocks_ ? std::min(checkedPrefix_, limit) : 0;
    while (count < limit && before[count] == current[count]) ++count;
    return count;
}

bool StreamDocumentSnapshot::matchesPrefix(const StreamDocumentSnapshot& previous, size_t count) const {
    return commonPrefix(previous, count) == count;
}

StreamDocumentDifference StreamDocumentSnapshot::differenceFrom(const StreamDocumentSnapshot& previous) const {
    StreamDocumentDifference difference;
    difference.previousBlockCount = previous.blocks().size();
    difference.currentBlockCount = blocks().size();
    difference.unchangedPrefixBlockCount = commonPrefix(previous, difference.currentBlockCount);
    return difference;
}

int StreamDocumentSnapshot::sourceEndForPrefix(size_t blockCount) const {
    const auto& entries = blocks();
    if (blockCount == 0 || entries.empty()) return 0;
    const size_t last = std::min(blockCount, entries.size()) - 1;
    return entries[last].sourceRange.isValid() ? entries[last].sourceRange.end : 0;
}

} // namespace md
