//
//  RenderPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef RenderPlan_h
#define RenderPlan_h

#include "RenderTypes.h"
#include "GlyphRunPaint.h"
#include "ResourceSizing.h"
#include "TextPublicationOutcome.h"

#include <algorithm>
#include <functional>
#include <mutex>
#include <string>
#include <memory>
#include <cstdint>
#include <vector>

namespace md {

class Color;
class RenderNode;
class RenderTree;
class RenderSnapshot;
class View;

enum class FrameRenderCommandType : uint8_t {
    DrawText,
    DrawRule,
    DrawCustomView,
    DrawTable,
    DrawTableCell,
    DrawContainer,
    Skip
};

struct FrameRenderPayload : FrameTextPaintStorage {
    // Keep naturally aligned storage together; byte flags occupy the tail without packing.
    FrameRect rect = {0, 0, 0, 0};
    FrameRect visibleRect = {0, 0, 0, 0};
    double baseline = 0;
    // Resolved table geometry consumed by RenderPlanPainter.
    double borderWidth = 0.0;
    // Offset from immutable retained glyph coordinates into this plan's space.
    double glyphOffsetX = 0.0;
    double glyphOffsetY = 0.0;

    std::shared_ptr<Color> foregroundColor;
    std::shared_ptr<Color> backgroundColor;
    // Only image/custom-view commands own sizing data; plan copies share it.
    std::shared_ptr<const ResourceSizingRequest> resourceSizing;
    std::shared_ptr<Color> tableBorderColor;
    std::shared_ptr<const GlyphRunPaintContract> retainedGlyphRun;
    std::shared_ptr<View> platformView;

    // Resolved cross-platform paint colors. Platform backends only materialize them.
    uint32_t foregroundRGBA = 0;
    uint32_t backgroundRGBA = 0;
    uint32_t tableBackgroundRGBA = 0;
    uint32_t tableBorderRGBA = 0;

    RenderSemantic semantic = RenderSemantic::None;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
    bool inlineCodePaddingResolved = false;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    bool hasForegroundColor = false;
    bool hasBackgroundColor = false;
    bool clippedByViewport = false;
    bool hasTablePaintPayload = false;
    bool independentSourceRegion = false;

    bool hasTextPayload() const;
    bool hasResourcePayload() const;
    bool hasRetainedGlyphPayload() const;

#if defined(DEBUG) && DEBUG
    std::string styleToken;
#endif
};

struct FrameRenderCommand {
    FrameRenderCommandType type = FrameRenderCommandType::Skip;
    FrameType frameType = FrameTypeUnknown;
    int fragmentId = -1;
    FrameRenderPayload payload;
    std::string blockContainerId;

    bool canRenderDirectly() const;
    bool validForPublication() const;
    FrameRect paintBounds() const;
};

struct RenderPlanGlyphSummary {
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    size_t commandCount = 0;
    size_t glyphCount = 0;
};

enum class RenderPlanViewportDecision {
    Ready,
    RelayoutRequired,
    InvalidConstraint
};

struct RenderPlanViewportResult {
    RenderPlanViewportDecision decision = RenderPlanViewportDecision::InvalidConstraint;
    double layoutWidth = 0.0;
    double viewportWidth = 0.0;
    std::string machineReason;

    bool ready() const;
};

enum class RenderPlanValidationStatus {
    Ready,
    MissingRenderTree,
    Empty,
    FallbackRequired,
    PublicationNotCommitted,
    PublicationReceiptMismatch,
    MissingDocumentGeneration,
    InvalidGeometry
};

struct RenderPlanValidationResult {
    RenderPlanValidationStatus status = RenderPlanValidationStatus::MissingRenderTree;
    std::string machineReason;

    bool ready() const { return status == RenderPlanValidationStatus::Ready; }
};

// Plan builders share only frozen host buffers or complete immutable pages.
// Ordinary copies remain independent (including edits via a previously borrowed
// reference). A buffer never owns a snapshot, tree or previous publication.
class RenderCommandBuffer {
    using Storage = std::vector<FrameRenderCommand>;
    std::shared_ptr<Storage> storage_;
    // Builders own the writable tail. Once published, only complete pages
    // are shared. No page owns the preceding plan or snapshot.
    // Match the native recording granularity. A changed tail never owns
    // the publication it came from.
    static constexpr size_t pageSize = 32;
    static constexpr size_t pagingThreshold = 128;
    struct Pages {
        std::vector<std::shared_ptr<const Storage>> full;
        Storage tail;
        // A filtered layer pins only the frozen command storage, never its
        // document. Source pages cannot move after publication.
        std::shared_ptr<const void> source;
        std::vector<const FrameRenderCommand*> selected;
        mutable std::once_flag once;
        mutable Storage contiguous;
    };
    std::shared_ptr<Pages> pages_;
    void startPages(size_t expected) {
        pages_ = std::make_shared<Pages>();
        pages_->full.reserve(expected / pageSize);
    }
    void appendPublished(FrameRenderCommand command) {
        if (!pages_) return push_back(std::move(command));
        auto& tail = pages_->tail;
        if (tail.empty()) tail.reserve(pageSize);
        tail.push_back(std::move(command));
        if (tail.size() == pageSize) {
            pages_->full.push_back(std::make_shared<const Storage>(std::move(tail)));
            tail.clear();
        }
    }
    bool sharePage(const RenderCommandBuffer& previous, size_t offset) {
        if (!pages_ || !previous.pages_ || !pages_->tail.empty() || offset != size() ||
            offset / pageSize >= previous.pages_->full.size()) return false;
        pages_->full.push_back(previous.pages_->full[offset / pageSize]);
        return true;
    }
    const Storage& read() const {
        if (pages_) {
            // Legacy callers requesting a contiguous vector pay once.
            std::call_once(pages_->once, [this] {
                Storage values;
                values.reserve(size());
                for (const auto& page : pages_->full) values.insert(values.end(), page->begin(), page->end());
                values.insert(values.end(), pages_->tail.begin(), pages_->tail.end());
                for (const auto* command : pages_->selected) values.push_back(*command);
                pages_->contiguous.swap(values);
            });
            return pages_->contiguous;
        }
        static const Storage empty;
        return storage_ ? *storage_ : empty;
    }
    Storage& write() {
        if (pages_) {
            storage_ = std::make_shared<Storage>(read());
            pages_.reset();
        }
        if (!storage_) storage_ = std::make_shared<Storage>();
        else if (!storage_.unique()) storage_ = std::make_shared<Storage>(*storage_);
        return *storage_;
    }
    // Only the planner for an immutable publication may borrow records.
    template<class Predicate>
    void selectFrozen(const RenderCommandBuffer& source, size_t count, Predicate include) {
        if (!count) return;
        if (count == source.size()) return shareFrozen(source);
        pages_ = std::make_shared<Pages>();
        if (source.pages_) pages_->source = source.pages_;
        else pages_->source = source.storage_;
        pages_->selected.reserve(count);
        for (size_t i = 0; i < source.size(); ++i) {
            const auto& command = source.publishedAt(i);
            if (include(command)) pages_->selected.push_back(&command);
        }
    }
    friend class BlockContainerPlanner;
    friend class RenderPlanBuilder;
    friend struct RenderPlan;
    void shareFrozen(const RenderCommandBuffer& other) { storage_ = other.storage_; pages_ = other.pages_; }
public:
    RenderCommandBuffer() = default;
    RenderCommandBuffer(RenderCommandBuffer&&) noexcept = default;
    RenderCommandBuffer& operator=(RenderCommandBuffer&&) noexcept = default;
    RenderCommandBuffer(const RenderCommandBuffer& other) {
        if (!other.empty()) storage_ = std::make_shared<Storage>(other.read());
    }
    RenderCommandBuffer& operator=(const RenderCommandBuffer& other) {
        if (this != &other) *this = RenderCommandBuffer(other);
        return *this;
    }
    operator const Storage&() const { return read(); }
    size_t size() const {
        return pages_ ? pages_->full.size() * pageSize + pages_->tail.size() + pages_->selected.size() : read().size();
    }
    size_t capacity() const { return pages_ ? pages_->full.size() * pageSize + pages_->tail.capacity() + pages_->selected.capacity() : read().capacity(); }
    bool empty() const { return size() == 0; }
    // A filtered view may cross source page boundaries. Compare the actual
    // selection, not just its endpoints or the identity of its parent plan.
    size_t sharedPageLength(const RenderCommandBuffer& other, size_t offset) const {
        if (!pages_ || !other.pages_ || offset % pageSize) return 0;
        if (pages_->source && other.pages_->source) {
            const auto& a = pages_->selected;
            const auto& b = other.pages_->selected;
            const auto end = std::min(a.size(), b.size());
            if (offset >= end || end - offset < pageSize) return 0;
            return std::equal(a.begin() + offset, a.begin() + offset + pageSize, b.begin() + offset)
                ? pageSize : 0;
        }
        const size_t slot = offset / pageSize;
        return slot < pages_->full.size() && slot < other.pages_->full.size() &&
            pages_->full[slot] == other.pages_->full[slot] ? pageSize : 0;
    }
    bool sharesStorage(const RenderCommandBuffer& other) const {
        return pages_ ? pages_ == other.pages_ : !other.pages_ && storage_ == other.storage_;
    }
    const FrameRenderCommand& publishedAt(size_t i) const {
        if (!pages_) return read()[i];
        if (pages_->source) return *pages_->selected[i];
        const size_t page = i / pageSize;
        return page < pages_->full.size() ? (*pages_->full[page])[i % pageSize] : pages_->tail[i % pageSize];
    }
    const FrameRenderCommand* data() const { return read().data(); }
    const FrameRenderCommand& operator[](size_t i) const { return read()[i]; }
    FrameRenderCommand& operator[](size_t i) { return write()[i]; }
    const FrameRenderCommand& front() const { return read().front(); }
    const FrameRenderCommand& back() const { return read().back(); }
    FrameRenderCommand& front() { return write().front(); }
    FrameRenderCommand& back() { return write().back(); }
    auto begin() const { return read().begin(); }
    auto end() const { return read().end(); }
    auto begin() { return write().begin(); }
    auto end() { return write().end(); }
    void push_back(FrameRenderCommand command) { write().push_back(std::move(command)); }
    void reserve(size_t count) { if (count) write().reserve(count); }
    void pop_back() { write().pop_back(); }
    void clear() { storage_.reset(); pages_.reset(); }
};

struct RenderPlan {
    RenderCommandBuffer commands;
    std::vector<BlockContainerPlacement> blockContainerPlacements;
    double layoutWidth = 0;
    // Layout and platform paint must use the same text size.
    double fontSize = 14.0;
    std::string fontName = "Serif";
    uint64_t documentGeneration = 0;
    bool usesRenderTree = false;
    bool requiresFallback = false;
    RenderPlanValidationResult validate() const;
    // Immutable publications cache validation and bounds; mutable copies fall back to scanning.
    RenderPlanValidationResult validationForPaint() const;
    size_t visitVisibleCommands(const FrameRect& clip, const std::function<void(const FrameRenderCommand&)>& visitor) const;
    bool empty() const;
    size_t commandCount() const;
    RenderPlanGlyphSummary retainedGlyphSummary() const;
    RenderPlanViewportResult viewportResult(double viewportWidth, double tolerance = 0.5) const;
    FrameRect damageFrom(const RenderPlan& previous) const;
    // Both plans must use the same platform resources and foreground.
    bool canReusePaint(const RenderPlan& previous) const;
    static constexpr size_t recordingLimit() { return RenderCommandBuffer::pageSize; }
    // Compare two borrowed ranges without storing a second copy of either plan.
    // The caller checks platform resources and the native recording boundaries.
    bool matchesRecording(size_t first, size_t count, const RenderPlan& prior, size_t priorFirst) const;
    // Recording keys never own a source snapshot. Supply a prior key only
    // for resource-independent runs with matching platform fonts and colors.
    std::shared_ptr<const RenderPlan> recordingSlice(size_t first, size_t count,
        const std::shared_ptr<const RenderPlan>& prior) const;
    size_t directCommandCount = 0;
    size_t skippedByViewport = 0;
    bool clippedToViewport = false;
    // Document-level publication gate propagated from paragraph transactions.
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt;
    // Retained source identity for publishing paint and interaction data together.
    std::shared_ptr<const RenderSnapshot> sourceRenderSnapshot;
private:
    friend class RenderDocument;
    friend class BlockContainerPlanner;
    void reuseFrozenPaint(const RenderPlan& previous);
    struct PaintIndex;
    // Only an explicit frozen-block transfer may share this derived cache.
    // Ordinary copies (including assignment back to the original address)
    // are independent and may be edited through borrowed command references.
    struct PaintCache {
        std::shared_ptr<const PaintIndex> index;
        PaintCache() = default;
        PaintCache(const PaintCache&) {}
        PaintCache& operator=(const PaintCache&) { index.reset(); return *this; }
    };
    mutable PaintCache paintCache_;
    void prepareForPainting(const RenderPlanValidationResult& validation) const;

};

class RenderCommandFactory final {
public:
    static FrameRenderCommandType typeFor(const FrameRenderItem& item);
    static FrameRenderPayload payloadFor(const FrameRenderItem& item);
    static FrameRenderCommand commandForHost(const FrameRenderItem& item);
    static FrameRenderCommand commandFor(const FrameRenderItem& item);

private:
    static std::string resourceId(const FrameRenderItem& item);
    static ResourceSizingRequest resourceSizing(const FrameRenderItem& item);
};

class RenderPlanBuilder final {
public:
    static RenderPlan build(const RenderTree& tree, const RenderPlan* previous = nullptr);
    static RenderPlan metadata(const RenderTree& tree);
};

}

#endif
