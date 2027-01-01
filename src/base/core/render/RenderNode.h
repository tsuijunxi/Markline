//
//  RenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"
#include "InteractionSpec.h"
#include "LayoutEnvironment.h"
#include "View.h"

#include <algorithm>
#include <memory>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

struct ParagraphLayoutTransactionResult;
struct LayoutNodeRecord;

struct IntrinsicSize {
    double minContentWidth = 0.0;
    double maxContentWidth = 0.0;
    double height = 0.0;
    double ascent = 0.0;
    double descent = 0.0;

    double baseline() const { return ascent; }
    void setVerticalMetrics(double nextAscent, double nextDescent) {
        ascent = nextAscent;
        descent = nextDescent;
        height = std::max(height, ascent + descent);
    }
};

enum class RenderNodeKind {
    Generic,
    Document,
    Paragraph,
    Quote,
    List,
    ListItem,
    Table,
    CodeBlock,
    TableSection,
    TableRow,
    TableCell,
    Inline,
    Text,
    Leaf,
    Rule,
    CustomView
};

struct RenderNodeMetadata {
    SourceRange sourceRange;
    std::string stableNodeId;
    InteractionSpec interaction;
};


class RenderNode;
// Streamed code blocks may own complete, immutable pages before a mutable tail.
// A page owns just its lines, never their parent or an older tree.
class CodeLinePage {
public:
    static constexpr size_t capacity = 4096 / sizeof(FrameRenderItem);
    const RenderNode* at(size_t index) const { return lines_[index].get(); }
private:
    friend class CodeBlockRenderNode;
    std::unique_ptr<RenderNode> lines_[capacity];
    double heightThroughPage_ = 0;
    double widthThroughPage_ = 0;
};

class ConstChildren {
public:
    using Tail = std::vector<std::unique_ptr<RenderNode>>;
    using Pages = std::vector<std::shared_ptr<const CodeLinePage>>;
    class Iterator {
    public:
        Iterator(const Tail& tail, const Pages* pages, size_t index) : tail_(&tail), pages_(pages), index_(index) {}
        const RenderNode* operator*() const { return ConstChildren(*tail_, pages_)[index_]; }
        Iterator& operator++() { ++index_; return *this; }
        bool operator!=(const Iterator& other) const { return index_ != other.index_ || tail_ != other.tail_; }
    private:
        const Tail* tail_;
        const Pages* pages_;
        size_t index_;
    };

    explicit ConstChildren(const Tail& tail, const Pages* pages = nullptr) : tail_(tail), pages_(pages) {}
    size_t prefix() const { return pages_ ? pages_->size() * CodeLinePage::capacity : 0; }
    size_t size() const { return prefix() + tail_.size(); }
    bool empty() const { return size() == 0; }
    const std::shared_ptr<const CodeLinePage>& page(size_t index) const {
        return (*pages_)[index / CodeLinePage::capacity];
    }
    const RenderNode* operator[](size_t index) const {
        const size_t offset = prefix();
        if (index < offset) return page(index)->at(index % CodeLinePage::capacity);
        return tail_[index - offset].get();
    }
    const RenderNode* front() const { return (*this)[0]; }
    const RenderNode* back() const { return (*this)[size() - 1]; }
    Iterator begin() const { return Iterator(tail_, pages_, 0); }
    Iterator end() const { return Iterator(tail_, pages_, size()); }
private:
    const Tail& tail_;
    const Pages* pages_;
};

class RenderNode {
public:
    virtual ~RenderNode() = default;

    virtual bool requiresTransactionLayout() const { return false; }

    virtual bool hasCustomMeasurement() const { return false; }

    virtual const ParagraphLayoutTransactionResult* paragraphTransaction() const { return nullptr; }

    static FrameType frameTypeForKind(RenderNodeKind kind);

    RenderNodeKind kind() const { return kind_; }

    // Explicit mutable traversal: may detach and clone frozen children.
    const std::vector<std::unique_ptr<RenderNode>>& editChildren() {
        detachBlock();
        return children_;
    }

    ConstChildren children() const {
        return ConstChildren(frozen_ ? frozen_->children : children_, linePages());
    }

    const IntrinsicSize& intrinsicSize() const { return intrinsicSize_; }

    const FrameRect& rect() const { return rect_; }

    double baseline() const { return baseline_; }

    const SourceRange& sourceRange() const { return sourceRange_; }

    const std::string& stableNodeId() const { return stableNodeId_; }

    const std::string& text() const { return text_; }

    const std::vector<FrameRenderTextRun>& textRuns() const { return textRuns_; }

    RenderSemantic semantic() const { return semantic_; }

    uint32_t foregroundRGBA() const { return foregroundRGBA_; }

    bool hasForegroundColor() const { return hasForegroundColor_; }

    uint32_t backgroundRGBA() const { return backgroundRGBA_; }

    bool hasBackgroundColor() const { return hasBackgroundColor_; }

    const std::shared_ptr<Color>& foregroundColor() const { return foregroundColor_; }

    const std::shared_ptr<Color>& backgroundColor() const { return backgroundColor_; }

    const std::shared_ptr<Color>& resolvedForegroundColor() const { return resolvedEnvironment_.foreground; }

    double borderWidth() const { return borderWidth_; }

    const std::shared_ptr<Color>& borderColor() const { return borderColor_; }

    int headingLevel() const { return headingLevel_; }

    bool hasResolvedEnvironment() const { return hasResolvedEnvironment_; }

    const LayoutEnvironment& resolvedEnvironment() const { return resolvedEnvironment_; }

    int nodeId() const { return nodeId_; }

    int parentNodeId() const { return parentNodeId_; }

    const InteractionSpec& interaction() const {
        static const InteractionSpec empty;
        return interaction_ ? *interaction_ : empty;
    }

    HitRegionRole role() const { return interaction().role(); }

    const std::string& url() const { return interaction().url(); }

    const std::string& taskMark() const { return interaction().taskMark(); }

    const std::shared_ptr<View>& platformView() const { return platformView_; }

    const std::vector<FrameRenderItem>& localRenderItems() const { return frozen_ ? frozen_->local : localRenderItems_; }

    const std::shared_ptr<const BlockContainerPlacement>& blockContainerPlacement() const { return blockContainerPlacement_; }

    bool reusesCommittedLayout() const { return reusesCommittedLayout_; }

#if defined(DEBUG) && DEBUG
    const std::string& styleToken() const { return styleToken_; }
#endif

    void setRect(FrameRect rect) { rect_ = rect; }

    void setBaseline(double baseline) { baseline_ = baseline; }

    void setIntrinsicSize(IntrinsicSize size) { intrinsicSize_ = size; }

    void setText(std::string text) { text_ = std::move(text); }

    void setTextRuns(std::vector<FrameRenderTextRun> runs) { textRuns_ = std::move(runs); }

#if defined(DEBUG) && DEBUG
    void setStyleToken(std::string token) { styleToken_ = std::move(token); }
#endif

    void setSemantic(RenderSemantic semantic) { semantic_ = semantic; }

    void setForegroundColor(uint32_t rgba) {
        foregroundRGBA_ = rgba;
        hasForegroundColor_ = true;
    }

    void setForegroundColor(std::shared_ptr<Color> color) { foregroundColor_ = std::move(color); }

    void setBackgroundColor(uint32_t rgba) {
        backgroundRGBA_ = rgba;
        hasBackgroundColor_ = true;
    }

    void setBackgroundColor(std::shared_ptr<Color> color) { backgroundColor_ = std::move(color); }

    void setBorder(double width, std::shared_ptr<Color> color) {
        borderWidth_ = std::max(0.0, width);
        borderColor_ = std::move(color);
    }

    void addFontStyle(int style) { fontStyleMask_ |= style; }

    void setFontSizeScale(double scale) { fontSizeScale_ = scale > 0.0 ? scale : 1.0; }

    void setHeadingLevel(int level) { headingLevel_ = level >= 1 && level <= 6 ? level : 0; }

    void setSourceRange(SourceRange range) { sourceRange_ = range; }

    void setStableNodeId(std::string stableNodeId) { stableNodeId_ = std::move(stableNodeId); }

    void setNodeIdentity(int nodeId, int parentNodeId) { nodeId_ = nodeId; parentNodeId_ = parentNodeId; }

    void setInteraction(InteractionSpec interaction) {
        if (interaction.empty()) interaction_.reset();
        else interaction_ = std::make_shared<const InteractionSpec>(std::move(interaction));
    }

    void setInteraction(HitRegionRole role, std::string url, SourceRange sourceRange = {}, std::string ownerId = {}, std::string taskMark = {}) {
        setInteraction(InteractionSpec(role, std::move(url), sourceRange, std::move(ownerId), std::move(taskMark)));
    }

    void setPlatformView(std::shared_ptr<View> view) { platformView_ = std::move(view); }

    void setLocalRenderItems(std::vector<FrameRenderItem> items) { detachBlock(); localRenderItems_ = std::move(items); }

    void setBlockContainerPlacement(BlockContainerPlacement placement) {
        blockContainerPlacement_ = std::make_shared<const BlockContainerPlacement>(std::move(placement));
    }

    void setReusesCommittedLayout(bool value) { reusesCommittedLayout_ = value; }

    void appendChild(std::unique_ptr<RenderNode> child);

    virtual std::unique_ptr<RenderNode> clone() const = 0;
    // Only the stream builder may reuse an unchanged, previously placed block.
    // Ordinary clone() still returns an independent, mutable subtree.
    virtual std::unique_ptr<RenderNode> cloneForReuse() const { return clone(); }
    void freezeBlock();
    virtual void detachBlock();
    bool hasFrozenBlock() const { return bool(frozen_); }
    bool originalBlockPosition() const;
    std::shared_ptr<const std::vector<LayoutNodeRecord>> frozenRecords() const {
        return frozen_ ? frozen_->records : nullptr;
    }

    virtual bool supportsStructuralReuse() const;

    FrameRenderItem renderItem(const FrameRect& absoluteRect, int id, int paintOrder, const std::string& inheritedStyle = {}, RenderSemantic inheritedSemantic = RenderSemantic::None) const;

    FrameRenderItem renderLocalItem(const FrameRect& objectRect, FrameRenderItem item, int id, int paintOrder, const std::string& inheritedStyle = {}, bool inheritTextRuns = true, RenderSemantic inheritedSemantic = RenderSemantic::None) const;
    // Resolve an already-owned projection without moving the complete item in and out.
    void resolveLocalItem(const FrameRect& objectRect, FrameRenderItem& item, int id, int paintOrder,
                          const std::string& inheritedStyle, bool inheritTextRuns, RenderSemantic inheritedSemantic) const;

    virtual IntrinsicSize measure(const MeasureContext&) = 0;

    virtual void layout(const LayoutContext&) = 0;

protected:
    explicit RenderNode(RenderNodeKind kind = RenderNodeKind::Generic, const RenderNodeMetadata& metadata = {})
        : stableNodeId_(metadata.stableNodeId), kind_(kind), sourceRange_(metadata.sourceRange) {
        setInteraction(metadata.interaction);
    }

    LayoutEnvironment resolveEnvironment(const LayoutEnvironment& inherited);

    void cloneInto(RenderNode& target, bool reuse = false) const;
    std::weak_ptr<const std::vector<FrameRenderItem>> frozenPaint() const {
        if (!frozen_) return {};
        return std::shared_ptr<const std::vector<FrameRenderItem>>(frozen_, &frozen_->local);
    }
    virtual const ConstChildren::Pages* linePages() const { return nullptr; }

private:
    // Own the children, never an alias to the previous document root. Records
    // are separately owned so a display snapshot can release the entire tree.
    struct FrozenBlock {
        FrameRect rect;
        std::vector<std::unique_ptr<RenderNode>> children;
        std::vector<FrameRenderItem> local;
        std::shared_ptr<const std::vector<LayoutNodeRecord>> records;
    };
    std::shared_ptr<const FrozenBlock> frozen_;

protected:

    // Keep 8-byte-aligned members together; scalar flags occupy the tail.
    FrameRect rect_ = {0, 0, 0, 0};
    double baseline_ = 0.0;
    IntrinsicSize intrinsicSize_;
    std::string stableNodeId_;
    std::string text_;
    std::vector<FrameRenderTextRun> textRuns_;
    std::shared_ptr<Color> foregroundColor_;
    std::shared_ptr<Color> backgroundColor_;
    double borderWidth_ = 0.0;
    std::shared_ptr<Color> borderColor_;
    double fontSizeScale_ = 1.0;
    LayoutEnvironment resolvedEnvironment_;
    // Absent for default metadata; clones share immutable interaction values.
    std::shared_ptr<const InteractionSpec> interaction_;
    std::shared_ptr<View> platformView_;
    // Local paint data belongs to this RenderNode. RenderTree only projects it.
    std::vector<FrameRenderItem> localRenderItems_;
    std::shared_ptr<const BlockContainerPlacement> blockContainerPlacement_;
    std::vector<std::unique_ptr<RenderNode>> children_;

    RenderNodeKind kind_ = RenderNodeKind::Generic;
    SourceRange sourceRange_;
    RenderSemantic semantic_ = RenderSemantic::None;
    uint32_t foregroundRGBA_ = 0;
    uint32_t backgroundRGBA_ = 0;
    int fontStyleMask_ = 0;
    int headingLevel_ = 0;
    int nodeId_ = -1;
    int parentNodeId_ = -1;

    bool hasForegroundColor_ = false;
    bool hasBackgroundColor_ = false;
    bool hasResolvedEnvironment_ = false;
    bool reusesCommittedLayout_ = false;

#if defined(DEBUG) && DEBUG
    std::string styleToken_;
#endif
};

} // namespace md
