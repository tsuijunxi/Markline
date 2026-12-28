//
//  RenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderNode.h"
#include "RenderNodeLayoutSupport.h"
#include "InlineItem.h"
#include "Font.h"

#include <algorithm>

namespace md {

FrameType RenderNode::frameTypeForKind(RenderNodeKind kind) {
    switch (kind) {
        case RenderNodeKind::Document:
        case RenderNodeKind::ListItem:
        case RenderNodeKind::TableSection: return FrameTypeVertical;
        case RenderNodeKind::Paragraph: return FrameTypeParagraph;
        case RenderNodeKind::Quote: return FrameTypeQuote;
        case RenderNodeKind::List: return FrameTypeList;
        case RenderNodeKind::Table: return FrameTypeTable;
        case RenderNodeKind::CodeBlock: return FrameTypeCode;
        case RenderNodeKind::TableRow: return FrameTypeHorizontal;
        case RenderNodeKind::TableCell: return FrameTypeTableCell;
        case RenderNodeKind::Inline: return FrameTypeInline;
        case RenderNodeKind::Text: return FrameTypeText;
        case RenderNodeKind::Rule: return FrameTypeRule;
        case RenderNodeKind::CustomView: return FrameTypeCustomView;
        case RenderNodeKind::Leaf:
        case RenderNodeKind::Generic: return FrameTypeUnknown;
    }
    return FrameTypeUnknown;
}

namespace {

#if defined(DEBUG) && DEBUG
std::string resolvedStyleToken(const std::string& local, const std::string& inherited) {
    // Diagnostic label composition only; semantic and font state are inherited separately.
    if (local.empty()) return inherited;
    if (inherited.rfind("heading.", 0) == 0 && local.rfind("heading.", 0) != 0) {
        return inherited + "." + local;
    }
    return local;
}
#endif

} // namespace

FrameRenderItem RenderNode::renderItem(const FrameRect& absoluteRect, int id, int paintOrder, const std::string& inheritedStyle, RenderSemantic inheritedSemantic) const {
    FrameRenderItem item;
    item.id = id;
    item.nodeId = nodeId_;
    item.stableNodeId = stableNodeId_;
    item.type = frameTypeForKind(kind_);
    item.rect = absoluteRect;
    item.baseline = absoluteRect.y + (baseline_ > 0.0 ? baseline_ : absoluteRect.height * 0.8);
    item.paintOrder = paintOrder;
    item.role = role();
    item.setInteractionData(interaction().ownerId(), url(), taskMark(), text_);
    auto& textPaint = item.editTextData();
    textPaint.text = text_;
    textPaint.textRuns = textRuns_;
#if defined(DEBUG) && DEBUG
    item.styleToken = resolvedStyleToken(styleToken_, inheritedStyle);
#endif
    item.semantic = semantic_ == RenderSemantic::None ? inheritedSemantic : semantic_;
    if (hasResolvedEnvironment_) {
        textPaint.fontName = resolvedEnvironment_.fontName;
        textPaint.fontSize = resolvedEnvironment_.fontSize;
        textPaint.fontStyle = resolvedEnvironment_.fontStyle;
    }
    if (item.semantic == RenderSemantic::InlineCode) {
        item.rect.x -= kInlineCodeHorizontalPadding;
        item.rect.width += kInlineCodeHorizontalPadding * 2.0;
    }
    item.foregroundRGBA = hasForegroundColor_ ? foregroundRGBA_ : 0;
    item.hasForegroundColor = hasForegroundColor_;
    item.backgroundRGBA = backgroundRGBA_;
    item.hasBackgroundColor = hasBackgroundColor_;
    item.foregroundColor = foregroundColor_ ? foregroundColor_ : hasForegroundColor_ ? nullptr : resolvedEnvironment_.foreground;
    item.backgroundColor = backgroundColor_;
    item.borderWidth = borderWidth_;
    item.borderColor = borderColor_;
    item.sourceRange = sourceRange_;
    item.platformView = platformView_;
    return item;
}

FrameRenderItem RenderNode::renderLocalItem(const FrameRect& objectRect, FrameRenderItem item, int id, int paintOrder, const std::string& inheritedStyle, bool inheritTextRuns, RenderSemantic inheritedSemantic) const {
    resolveLocalItem(objectRect, item, id, paintOrder, inheritedStyle, inheritTextRuns, inheritedSemantic);
    return item;
}

void RenderNode::resolveLocalItem(const FrameRect& objectRect, FrameRenderItem& item, int id, int paintOrder, const std::string& inheritedStyle, bool inheritTextRuns, RenderSemantic inheritedSemantic) const {
    item.nodeId = nodeId_;
    if (item.stableNodeId.empty()) item.stableNodeId = stableNodeId_;
    if (item.id < 0) item.id = id;
    if (item.parentId < 0) item.parentId = -1;
    if (item.type == FrameTypeUnknown) item.type = frameTypeForKind(kind_);
    if (item.rect.height <= 0.0 || (item.rect.width <= 0.0 && !item.retainedGlyphRun && item.type != FrameTypeLine)) item.rect = objectRect;
    else {
        item.rect.x += objectRect.x;
        item.rect.y += objectRect.y;
    }
    if (item.paintOrder == 0) item.paintOrder = paintOrder;
    if (!item.sourceRange.isValid()) item.sourceRange = sourceRange_;
    if (item.role == HitRegionRoleNone) item.role = role();
    if (!url().empty() || !taskMark().empty() || !interaction().ownerId().empty()) {
        const auto& data = item.interactionData();
        item.setInteractionData(data.interactionOwnerId.empty() ? interaction().ownerId() : data.interactionOwnerId,
                                data.url.empty() ? url() : data.url, data.taskMark.empty() ? taskMark() : data.taskMark,
                                data.accessibilityLabel, data.imageResourceId);
    }
    const bool inheritText = item.textData().text.empty() && !text_.empty();
    const bool inheritRuns = inheritTextRuns && item.textData().textRuns.empty() && !textRuns_.empty();
    const bool inheritFont = item.textData().fontName.empty() && hasResolvedEnvironment_;
    if (inheritText || inheritRuns || inheritFont) {
        auto& textPaint = item.editTextData();
        if (inheritText) textPaint.text = text_;
        if (inheritRuns) textPaint.textRuns = textRuns_;
        if (inheritFont) {
            textPaint.fontName = resolvedEnvironment_.fontName;
            textPaint.fontSize = resolvedEnvironment_.fontSize;
            textPaint.fontStyle = resolvedEnvironment_.fontStyle;
        }
    }
#if defined(DEBUG) && DEBUG
    if (item.styleToken.empty()) item.styleToken = resolvedStyleToken(styleToken_, inheritedStyle);
#endif
    if (item.semantic == RenderSemantic::None) item.semantic = semantic_ == RenderSemantic::None ? inheritedSemantic : semantic_;
    if (!item.hasForegroundColor) {
        item.foregroundRGBA = hasForegroundColor_ ? foregroundRGBA_ : 0;
        item.hasForegroundColor = hasForegroundColor_;
    }
    if (!item.hasBackgroundColor && hasBackgroundColor_) {
        item.backgroundRGBA = backgroundRGBA_;
        item.hasBackgroundColor = true;
    }
    if (!item.foregroundColor && !item.hasForegroundColor) item.foregroundColor = foregroundColor_;
    if (!item.backgroundColor) item.backgroundColor = backgroundColor_;
    if (item.borderWidth <= 0.0) item.borderWidth = borderWidth_;
    if (!item.borderColor) item.borderColor = borderColor_;
    if (!item.platformView) item.platformView = platformView_;
    if (item.baseline <= 0.0) item.baseline = baseline_ > 0.0 ? baseline_ : objectRect.height * 0.8;
    item.baseline += objectRect.y;
}

LayoutEnvironment RenderNode::resolveEnvironment(const LayoutEnvironment& inherited) {
    LayoutEnvironment resolved = inherited;
    resolved.fontStyle |= fontStyleMask_;
    if (headingLevel_ > 0 || semantic_ == RenderSemantic::TableHeader) resolved.fontStyle |= Font::BOLD;
    double typographyScale = fontSizeScale_;
    if (headingLevel_ >= 1 && headingLevel_ <= 6) {
        const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(inherited);
        typographyScale *= std::max(0.1, style.typography.headingFontScales[headingLevel_ - 1]);
    }
    resolved.fontSize *= typographyScale;
    if (resolved.lineHeight > 0.0) resolved.lineHeight *= typographyScale;
    if (foregroundColor_) {
        resolved.foreground = foregroundColor_;
    } else if (interaction().role() == HitRegionRoleLink && resolved.markdownStyle && resolved.markdownStyle->linkForegroundColor) {
        resolved.foreground = resolved.markdownStyle->linkForegroundColor;
    }
    if (backgroundColor_) resolved.background = backgroundColor_;

    resolvedEnvironment_ = resolved;
    hasResolvedEnvironment_ = true;
    return resolved;
}

void RenderNode::appendChild(std::unique_ptr<RenderNode> child) {
    if (!child) return;
    detachBlock();
    children_.push_back(std::move(child));
}

void RenderNode::detachBlock() {
    if (!frozen_) return;
    std::vector<std::unique_ptr<RenderNode>> children;
    children.reserve(frozen_->children.size());
    for (const auto& child : frozen_->children) children.push_back(child->clone());
    localRenderItems_ = frozen_->local;
    children_ = std::move(children);
    frozen_.reset();
    reusesCommittedLayout_ = false;
}

bool RenderNode::originalBlockPosition() const {
    return frozen_ && rect_.x == frozen_->rect.x && rect_.y == frozen_->rect.y &&
           rect_.width == frozen_->rect.width && rect_.height == frozen_->rect.height;
}

bool RenderNode::supportsStructuralReuse() const {
    if (platformView_ || kind_ == RenderNodeKind::CustomView) return false;
    if (frozen_) return true;
    return std::all_of(children_.begin(), children_.end(), [](const std::unique_ptr<RenderNode>& child) { return !child || child->supportsStructuralReuse(); });
}

void RenderNode::cloneInto(RenderNode& target, bool reuse) const {
    target.rect_ = rect_;
    target.baseline_ = baseline_;
    target.intrinsicSize_ = intrinsicSize_;
    target.sourceRange_ = sourceRange_;
    target.stableNodeId_ = stableNodeId_;
    target.text_ = text_;
    target.textRuns_ = textRuns_;
#if defined(DEBUG) && DEBUG
    target.styleToken_ = styleToken_;
#endif
    target.semantic_ = semantic_;
    target.foregroundRGBA_ = foregroundRGBA_;
    target.hasForegroundColor_ = hasForegroundColor_;
    target.backgroundRGBA_ = backgroundRGBA_;
    target.hasBackgroundColor_ = hasBackgroundColor_;
    target.foregroundColor_ = foregroundColor_;
    target.backgroundColor_ = backgroundColor_;
    target.borderWidth_ = borderWidth_;
    target.borderColor_ = borderColor_;
    target.fontStyleMask_ = fontStyleMask_;
    target.fontSizeScale_ = fontSizeScale_;
    target.headingLevel_ = headingLevel_;
    target.resolvedEnvironment_ = resolvedEnvironment_;
    target.hasResolvedEnvironment_ = hasResolvedEnvironment_;
    target.nodeId_ = -1;
    target.parentNodeId_ = -1;
    target.interaction_ = interaction_;
    target.platformView_ = platformView_;
    target.blockContainerPlacement_ = blockContainerPlacement_;
    target.reusesCommittedLayout_ = reusesCommittedLayout_;
    if (reuse && frozen_) {
        target.frozen_ = frozen_;
        return;
    }
    target.localRenderItems_ = localRenderItems();
    target.children_.reserve(children().size());
    for (const auto* child : children()) if (child) target.appendChild(child->clone());
}

} // namespace md
