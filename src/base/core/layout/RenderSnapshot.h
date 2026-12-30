//
//  RenderSnapshot.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "EventPath.h"
#include "EventTarget.h"
#include "InteractionSpec.h"
#include "RenderTypes.h"
#include "TextPublicationOutcome.h"

#include <algorithm>
#include <utility>
#include <iterator>
#include <limits>
#include <memory>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace md {

class RenderNode;
struct BlockProjectionIndex;

// Debug-only nanoseconds and work counts for one build, not lifetime totals.
// Release omits the fields and values() returns an empty map.
struct RenderBuildMetrics {
#if defined(DEBUG) && DEBUG
    uint64_t paragraphProjectionNanoseconds = 0;
    uint64_t headingResolutionNanoseconds = 0;
    uint64_t nodeCollectionNanoseconds = 0;
    uint64_t nodeLookupNanoseconds = 0;
    uint64_t interactionRegionNanoseconds = 0;
    uint64_t commandBuildNanoseconds = 0;
    uint64_t planValidationNanoseconds = 0;
    uint64_t planFreezeNanoseconds = 0;
    uint64_t blockContainerSplitNanoseconds = 0;
    uint64_t publicationSwapNanoseconds = 0;
    uint64_t sourceCopyNanoseconds = 0;
    uint64_t paragraphCount = 0;
    uint64_t reusedBlockProjectionCount = 0;
    uint64_t reusedParagraphCount = 0;
    uint64_t reusedFragmentCount = 0;
    uint64_t reusedGlyphCount = 0;
    uint64_t fragmentCount = 0;
    uint64_t glyphCount = 0;
    uint64_t nodeCount = 0;
    uint64_t interactionRegionCount = 0;
    uint64_t commandCount = 0;
    uint64_t blockContainerCount = 0;
    uint64_t copiedCommandCount = 0;
    uint64_t avoidedTextRunCount = 0;
#endif
    std::unordered_map<std::string, uint64_t> values() const;
};

struct DocumentHeading {
    std::string identifier;
    std::string title;
    int level = 0;
    SourceRange sourceRange;
    FrameRect rect;
};

struct LayoutNodeRecord {
    int nodeId = -1;
    int parentNodeId = -1;
    std::string stableNodeId;
    SourceRange sourceRange;
    InteractionSpec interaction;
    // Retain the two accessibility attributes that otherwise require the layout tree.
    int headingLevel = 0;
    bool paragraph = false;
};

struct InteractionRegion {
    int targetNodeId = -1;
    FrameRect rect;
    SourceRange sourceRange;
    int paintOrder = 0;
    size_t fragmentIndex = 0;
};

struct HitTestResult {
    bool hit = false;
    FrameRenderItem raw;
    bool hasTarget = false;
    EventTarget target;
    EventPath path;
};

// Structural facts shared by selection and playback. Indexed with fragments().
struct FragmentTextScope {
    int tableCellId = -1;
    bool selectableContainer = false;
};

// Only fragment runs contribute to playback. Compute their extents once
// when freezing a new or detached run, never by borrowing another snapshot.
template<class T> struct SnapshotRunMetrics {
    void build(const std::vector<T>&) {}
};

template<> struct SnapshotRunMetrics<LayoutNodeRecord> {
    int firstId = -1;
    bool consecutive = false;
    bool hasInteractions = false;

    void build(const std::vector<LayoutNodeRecord>& items) {
        firstId = items.empty() ? -1 : items.front().nodeId;
        consecutive = firstId >= 0;
        hasInteractions = false;
        for (size_t i = 0; i < items.size(); ++i) {
            consecutive &= items[i].nodeId >= 0 &&
                static_cast<size_t>(items[i].nodeId) == static_cast<size_t>(firstId) + i;
            hasInteractions |= items[i].interaction.active();
        }
    }
};

template<> struct SnapshotRunMetrics<FrameRenderItem> {
    double right = 0;
    double lastTop = std::numeric_limits<double>::lowest();
    double decorationBottom = std::numeric_limits<double>::lowest();
    double bottom = std::numeric_limits<double>::lowest();
    bool attachments = false;
    bool hasTargets = false;

    void build(const std::vector<FrameRenderItem>& items) {
        *this = {};
        for (const auto& item : items) {
            right = std::max(right, item.rect.x + item.rect.width);
            lastTop = std::max(lastTop, item.rect.y);
            bottom = std::max(bottom, item.rect.y + item.rect.height);
            hasTargets |= item.interactionTargetId >= 0;
            attachments |= item.type == FrameTypeCustomView && !item.isContainerChrome;
            if (item.semantic == RenderSemantic::ListMarker || item.semantic == RenderSemantic::QuoteRule ||
                item.semantic == RenderSemantic::CodeLineNumber)
                decorationBottom = std::max(decorationBottom, item.rect.y + item.rect.height);
        }
    }
};

// A snapshot owns immutable contiguous runs. The index preserves constant-time
// random access without borrowing the prior snapshot or pinning unrelated runs.
// Only the builder writes. Public readers always get const references.
template<class T>
class SnapshotBlocks {
    using Buffer = std::vector<T>;
    // Runs own every referenced value. The directory can reuse complete
    // index pages even when the builder shares a few runs at a time.
    class Index {
        static constexpr size_t capacity = 128;
        using Page = std::vector<const T*>;
        std::vector<std::shared_ptr<const Page>> pages_;
        Page tail_;
        std::shared_ptr<const Page> pending_;
        size_t used_ = 0;

    public:
        size_t size() const { return pages_.size() * capacity + (pending_ ? used_ : tail_.size()); }
        const T* operator[](size_t i) const {
            const auto page = i / capacity;
            return (page < pages_.size() ? *pages_[page] : pending_ ? *pending_ : tail_)[i % capacity];
        }
        void reserve(size_t count) {
            pages_.reserve(count / capacity);
            if (count < capacity) tail_.reserve(count);
        }
        // At a discontinuity or publication, discard all unowned slots.
        void finishTail() {
            if (!pending_) return;
            tail_.assign(pending_->begin(), pending_->begin() + used_);
            pending_.reset();
            used_ = 0;
        }
        void push_back(const T* value) {
            finishTail();
            if (tail_.empty() && !pages_.empty()) tail_.reserve(capacity);
            tail_.push_back(value);
            if (tail_.size() == capacity) {
                pages_.push_back(std::make_shared<const Page>(std::move(tail_)));
                tail_.clear();
            }
        }
        void appendShared(const Index& source, size_t first, size_t end) {
            while (first < end) {
                const size_t page = first / capacity;
                const size_t slot = first % capacity;
                const size_t count = std::min(end - first, capacity - slot);
                if (page < source.pages_.size() && tail_.empty() && slot == used_ &&
                    (!pending_ || pending_ == source.pages_[page])) {
                    if (!pending_) pending_ = source.pages_[page];
                    used_ += count;
                    if (used_ == capacity) {
                        pages_.push_back(std::move(pending_));
                        used_ = 0;
                    }
                } else {
                    for (size_t i = 0; i < count; ++i) push_back(source[first + i]);
                }
                first += count;
            }
        }
        void redirect(size_t start, const Buffer& values) {
            size_t done = 0;
            while (done < values.size()) {
                const size_t page = (start + done) / capacity;
                const size_t slot = (start + done) % capacity;
                const size_t count = std::min(values.size() - done, capacity - slot);
                if (page < pages_.size()) {
                    auto copy = std::make_shared<Page>(*pages_[page]);
                    for (size_t j = 0; j < count; ++j) (*copy)[slot + j] = &values[done + j];
                    pages_[page] = std::move(copy);
                } else {
                    finishTail();
                    for (size_t j = 0; j < count; ++j) tail_[slot + j] = &values[done + j];
                }
                done += count;
            }
        }
        bool shares(const Index& other, size_t first, size_t count) const {
            const auto page = first / capacity;
            return count && count <= capacity - first % capacity && page < pages_.size() &&
                page < other.pages_.size() && pages_[page] == other.pages_[page];
        }
    };
    struct Run {
        size_t begin;
        std::shared_ptr<const Buffer> frozen;
        Buffer draft;
        SnapshotRunMetrics<T> metrics;
    };
    std::vector<Run> runs_;
    Index index_;

    size_t runAt(size_t index) const {
        const auto it = std::upper_bound(runs_.begin(), runs_.end(), index,
            [](size_t i, const Run& run) { return i < run.begin; });
        return static_cast<size_t>(it - runs_.begin() - 1);
    }

public:
    class const_iterator {
        const Index* index_ = nullptr;
        size_t position_ = 0;
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using reference = const T&;
        using pointer = const T*;
        const_iterator() = default;
        const_iterator(const Index* index, size_t position) : index_(index), position_(position) {}
        const_iterator& operator++() { ++position_; return *this; }
        const_iterator operator++(int) { auto old = *this; ++position_; return old; }
        reference operator*() const { return *(*index_)[position_]; }
        pointer operator->() const { return (*index_)[position_]; }
        bool operator==(const const_iterator& rhs) const { return index_ == rhs.index_ && position_ == rhs.position_; }
        bool operator!=(const const_iterator& rhs) const { return !(*this == rhs); }
    };

    SnapshotBlocks() = default;
    SnapshotBlocks(SnapshotBlocks&&) = default;
    SnapshotBlocks& operator=(SnapshotBlocks&&) = default;
    size_t size() const { return index_.size(); }
    bool empty() const { return size() == 0; }
    const T& operator[](size_t i) const { return *index_[i]; }
    const T& front() const { return *index_[0]; }
    const T& back() const { return *index_[size() - 1]; }
    const_iterator begin() const { return const_iterator(&index_, 0); }
    const_iterator end() const { return const_iterator(&index_, size()); }

    void reserve(size_t count) { index_.reserve(count); }
    const_iterator iteratorAt(size_t offset) const { return const_iterator(&index_, std::min(offset, size())); }

    bool sharesIndexPage(const SnapshotBlocks& previous, size_t first, size_t count) const {
        return index_.shares(previous.index_, first, count);
    }

    // Full-run identity proves every element identical without comparing the
    // pointer index slot by slot. Only the current and previous owners exist.
    template<class Accept>
    size_t sharedPrefix(const SnapshotBlocks& previous, Accept accept) const {
        size_t count = 0;
        const auto limit = std::min(runs_.size(), previous.runs_.size());
        for (size_t i = 0; i < limit; ++i) {
            const auto& run = runs_[i];
            if (!run.frozen || run.frozen != previous.runs_[i].frozen || !accept(run.metrics)) break;
            count += run.frozen->size();
        }
        return count;
    }

    // A different ancestor can change a target even for shared geometry.
    // When there are no interactive nodes only stale target IDs need clearing.
    template<class Visitor>
    void visitPotentialTargets(Visitor visit) {
        for (const auto& run : runs_) {
            if (run.frozen && !run.metrics.hasTargets) continue;
            const auto end = run.begin + (run.frozen ? run.frozen->size() : run.draft.size());
            for (size_t i = run.begin; i < end; ++i) visit(i);
        }
    }

    template<class Visitor>
    void visitRuns(Visitor visitor) const {
        for (const auto& run : runs_)
            visitor(run.metrics, run.begin, run.begin + (run.frozen ? run.frozen->size() : run.draft.size()));
    }

    void appendFrozen(std::shared_ptr<const Buffer> values, const SnapshotBlocks* previous = nullptr) {
        if (!values || values->empty()) return;
        // A fresh root can precede many unchanged, separately frozen
        // children. Same offset and storage prove both index and metrics.
        if (previous && runs_.size() < previous->runs_.size()) {
            const auto& old = previous->runs_[runs_.size()];
            if (old.begin == size() && old.frozen == values) {
                runs_.push_back({size(), std::move(values), {}, old.metrics});
                index_.appendShared(previous->index_, old.begin, old.begin + old.frozen->size());
                return;
            }
        }
        runs_.push_back({size(), std::move(values), {}, {}});
        runs_.back().metrics.build(*runs_.back().frozen);
        for (const auto& value : *runs_.back().frozen) index_.push_back(&value);
    }

    void append(Buffer&& values) {
        if (values.empty()) return;
        if (values.capacity() > values.size() + values.size() / 4) values.shrink_to_fit();
        runs_.push_back({size(), {}, std::move(values), {}});
        for (const auto& value : runs_.back().draft) index_.push_back(&value);
    }

    // Sharing requires an exact boundary. A partial span must never retain
    // the changed suffix of an old document.
    bool share(const SnapshotBlocks& previous, size_t first, size_t end) {
        if (first >= end || end > previous.size()) return false;
        const size_t beginRun = previous.runAt(first);
        const size_t lastRun = previous.runAt(end - 1);
        const auto& last = previous.runs_[lastRun];
        if (previous.runs_[beginRun].begin != first || !last.frozen || last.begin + last.frozen->size() != end)
            return false;
        for (size_t i = beginRun; i <= lastRun; ++i) if (!previous.runs_[i].frozen) return false;
        for (size_t i = beginRun; i <= lastRun; ++i) {
            const Run& run = previous.runs_[i];
            runs_.push_back({size() + run.begin - first, run.frozen, {}, run.metrics});
        }
        index_.appendShared(previous.index_, first, end);
        return true;
    }

    // Cross-block inheritance can require a different target or region in
    // this revision. Always detach before editing an already published run.
    T& edit(size_t i) {
        Run& run = runs_[runAt(i)];
        if (run.frozen) {
            run.draft = *run.frozen;
            index_.redirect(run.begin, run.draft);
            run.frozen.reset();
        }
        return run.draft[i - run.begin];
    }

    void freeze() {
        index_.finishTail();
        for (auto& run : runs_) {
            if (!run.frozen) {
                run.metrics.build(run.draft);
                run.frozen = std::make_shared<const Buffer>(std::move(run.draft));
            }
        }
    }
};

class RenderSnapshot final {
public:
    struct BuildProfile final {
#if defined(DEBUG) && DEBUG
        uint64_t fragmentProjectionNanoseconds = 0;
        uint64_t interactionIndexNanoseconds = 0;
#endif
        RenderBuildMetrics metrics;
    };

    static std::shared_ptr<const RenderSnapshot> build(const RenderNode& root, BuildProfile* profile = nullptr, const RenderSnapshot* previous = nullptr, size_t nodeCount = 0);

    const SnapshotBlocks<FrameRenderItem>& fragments() const { return fragments_; }
    const std::vector<FragmentTextScope>& fragmentTextScopes() const { return fragmentTextScopes_; }
    bool reusedHost(size_t index, const RenderSnapshot& previous) const;
    const std::vector<BlockContainerPlacement>& blockContainerPlacements() const { return blockContainerPlacements_; }
    const std::vector<InteractionRegion>& interactionRegions() const { return interactionRegions_; }
    const SnapshotBlocks<LayoutNodeRecord>& nodes() const { return nodes_; }
    const std::vector<DocumentHeading>& headings() const { return headings_; }
    double layoutWidth() const { return layoutWidth_; }
    double layoutHeight() const { return layoutHeight_; }
    uint64_t documentGeneration() const { return documentGeneration_; }
    TextPublicationOutcome publicationOutcome() const { return publicationOutcome_; }
    const FramePublicationReceipt& publicationReceipt() const { return publicationReceipt_; }
    HitTestResult hitTest(double x, double y) const;
    // Resolve an owned event target/path without copying an unrelated paint fragment.
    bool targetAt(double x, double y, EventTarget& target, EventPath& path) const;
    bool targetForIdentifier(int targetIdentifier, EventTarget& target, EventPath& path) const;
    SourceRange sourceRangeAt(double x, double y) const;
    std::vector<FrameRenderItem> fragmentsInSourceRange(SourceRange sourceRange) const;

private:
    RenderSnapshot() = default;

    static bool containsPoint(const FrameRect& rect, double x, double y);
    static bool rangesOverlap(SourceRange left, SourceRange right);
    const LayoutNodeRecord* findNode(int id) const;
    int nearestInteractionAncestor(int nodeId) const;
    int matchingInteractionTarget(const FrameRenderItem& fragment) const;
    EventTarget eventTarget(int nodeId, const FrameRenderItem* fragment = nullptr) const;
    EventPath eventPath(int nodeId) const;
    void buildInteractionIndex();
    const FrameRenderItem* fragmentAt(double x, double y) const;

    std::shared_ptr<const BlockProjectionIndex> blockProjectionIndex_;
    SnapshotBlocks<FrameRenderItem> fragments_;
    std::vector<FragmentTextScope> fragmentTextScopes_;
    void buildTextScopes();
    std::vector<BlockContainerPlacement> blockContainerPlacements_;
    std::vector<InteractionRegion> interactionRegions_;
    SnapshotBlocks<LayoutNodeRecord> nodes_;
    std::vector<DocumentHeading> headings_;
    std::unordered_map<int, size_t> nodeIndex_;
    std::unordered_map<std::string, int> interactionOwnerIndex_;
    std::unordered_map<int, std::string> targetLabels_;
    double layoutWidth_ = 0.0;
    double layoutHeight_ = 0.0;
    uint64_t documentGeneration_ = 0;
    TextPublicationOutcome publicationOutcome_ = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt_;
};

} // namespace md
