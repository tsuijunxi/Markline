//
//  ParagraphRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphRenderNode.h"

#include "RenderNodeLayoutSupport.h"
#include "ParagraphLayoutRuntime.h"
#include "ParagraphLayoutTransaction.h"
#include "ParagraphFragmentBuilder.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {
namespace {

const RenderNode* findInlineNode(const RenderNode& node, const std::string& id) {
    if (node.stableNodeId() == id && (node.kind() == RenderNodeKind::CustomView || node.kind() == RenderNodeKind::Text)) return &node;
    for (const auto* child : node.children()) {
        if (child) {
            if (const auto* found = findInlineNode(*child, id)) return found;
        }
    }
    return nullptr;
}

} // namespace

RenderNode* ParagraphRenderNode::inlineAttachment(const std::string& stableNodeId) {
    // This overload is only used by the mutable measurement pass.
    return const_cast<RenderNode*>(static_cast<const ParagraphRenderNode&>(*this).inlineAttachment(stableNodeId));
}

const RenderNode* ParagraphRenderNode::inlineAttachment(const std::string& stableNodeId) const {
    return stableNodeId.empty() ? nullptr : findInlineNode(*this, stableNodeId);
}

double ParagraphRenderNode::trailingSpacing(const LayoutEnvironment& environment) const {
    if (headingLevel() >= 1 && headingLevel() <= 6) {
        const double factor = std::max(0.0, RenderNodeLayoutSupport::style(environment).typography.headingSpacingAfterFactor);
        return RenderNodeLayoutSupport::lineHeight(environment) * factor;
    }
    return paragraphSpacing_ ? RenderNodeLayoutSupport::paragraphSpacing(environment) : 0.0;
}

std::unique_ptr<RenderNode> ParagraphRenderNode::clone() const {
    auto result = std::make_unique<ParagraphRenderNode>(paragraphSpacing_);
    result->inlineItems_ = inlineItems_;
    result->transactionResult_ = transactionResult_;
    result->fragmentProjection_ = fragmentProjection_;
    result->projectionStyle_ = projectionStyle_;
    result->projectionX_ = projectionX_;
    result->projectionY_ = projectionY_;
    cloneInto(*result);
    return result;
}

void ParagraphRenderNode::setInlineItems(std::vector<InlineItem> items) {
    inlineItems_ = std::make_shared<const std::vector<InlineItem>>(std::move(items));
    transactionResult_.reset();
    fragmentProjection_.reset();
    projectionStyle_.reset();
}

// Compare the actual shaping and source inputs. A cell may have the same
// range but different text, link metadata, style, or decoded source mapping.
bool ParagraphRenderNode::retainTableMeasurement(const ParagraphRenderNode& prior) {
    const auto& items = inlineItems();
    if (!prior.transactionResult_ || !prior.transactionResult_->ready() || !prior.fragmentProjection_ ||
        !prior.fragmentProjection_->ready() || items.empty() || items.size() != prior.inlineItems().size() ||
        !sourceRange_.isValid() || sourceRange_.start != prior.sourceRange_.start || sourceRange_.end != prior.sourceRange_.end ||
        stableNodeId_.empty() || stableNodeId_ != prior.stableNodeId_ || paragraphSpacing_ != prior.paragraphSpacing_ ||
        fontStyleMask_ != prior.fontStyleMask_ || fontSizeScale_ != prior.fontSizeScale_ ||
        !textRuns_.empty() || !prior.textRuns_.empty() || !supportsStructuralReuse() || !prior.supportsStructuralReuse()) return false;

    for (size_t i = 0; i < items.size(); ++i) {
        const auto& a = items[i];
        const auto& b = prior.inlineItems()[i];
        if (a.type != b.type || a.isAttachment() || a.shapedText || b.shapedText ||
            a.role != HitRegionRoleNone || b.role != HitRegionRoleNone || a.text != b.text || !(a.style == b.style) ||
            a.stableNodeId != b.stableNodeId || a.interactionOwnerId != b.interactionOwnerId ||
            a.sourceRange.start != b.sourceRange.start || a.sourceRange.end != b.sourceRange.end ||
            a.width != b.width || a.height != b.height || a.depth != b.depth ||
            a.url != b.url || a.taskMark != b.taskMark || a.metadata != b.metadata ||
            a.breakOpportunity.offset != b.breakOpportunity.offset || a.breakOpportunity.strength != b.breakOpportunity.strength ||
            a.breakOpportunity.source != b.breakOpportunity.source || a.breakOpportunity.penalty != b.breakOpportunity.penalty ||
            a.textSourceRanges.size() != b.textSourceRanges.size()) return false;
        for (size_t j = 0; j < a.textSourceRanges.size(); ++j) {
            if (a.textSourceRanges[j].start != b.textSourceRanges[j].start ||
                a.textSourceRanges[j].end != b.textSourceRanges[j].end) return false;
        }
    }
    transactionResult_ = prior.transactionResult_;
    intrinsicSize_ = prior.intrinsicSize_;
    resolvedEnvironment_ = prior.resolvedEnvironment_;
    hasResolvedEnvironment_ = prior.hasResolvedEnvironment_;
    fragmentProjection_ = prior.fragmentProjection_;
    projectionStyle_ = prior.projectionStyle_;
    projectionX_ = prior.projectionX_;
    projectionY_ = prior.projectionY_;
    setReusesCommittedLayout(true);
    return true;
}

bool ParagraphRenderNode::prepareFragmentProjection(double x, double y, bool allowReuse) {
    if (!transactionResult_) { fragmentProjection_.reset(); projectionStyle_.reset(); return false; }
    const bool coalesceText = textRuns().empty();
    if (allowReuse && coalesceText && fragmentProjection_ && fragmentProjection_->ready() && projectionX_ == x && projectionY_ == y && projectionStyle_ == resolvedEnvironment_.markdownStyle) return true;
    const ParagraphFragmentProjection* prefix = nullptr;
    if (transactionResult_->resumedLines && resolvedEnvironment_.paragraphLayoutRuntime) {
        const auto batch = resolvedEnvironment_.paragraphLayoutRuntime->projectionBatch_.lock();
        const auto* prior = batch && batch->target == this ? batch->previousNode : nullptr;
        // The builder checked layout and paint values before creating the
        // batch. Default styles can be equivalent but separately allocated.
        if (prior && prior->projectionX_ == x && prior->projectionY_ == y && prior->textRuns().empty() == coalesceText)
            prefix = prior->fragmentProjection_.get();
    }
    fragmentProjection_ = std::make_shared<const ParagraphFragmentProjection>(
        ParagraphFragmentBuilder::buildWithPrefix(*transactionResult_, resolvedEnvironment_, x, y, coalesceText, prefix));
    projectionX_ = x;
    projectionY_ = y;
    projectionStyle_ = resolvedEnvironment_.markdownStyle;
    return false;
}

bool ParagraphRenderNode::requiresTransactionLayout() const {
    return !inlineItems().empty();
}

IntrinsicSize ParagraphRenderNode::measure(const MeasureContext& context) {
    setReusesCommittedLayout(false);
    const MeasureContext resolved = resolveEnvironment(context);
    transactionResult_.reset();
    fragmentProjection_.reset();
    projectionStyle_.reset();
    if (requiresTransactionLayout()) {
        intrinsicSize_ = IntrinsicSize();
        if (!resolved.paragraphLayoutRuntime) return intrinsicSize_;
        ParagraphLayoutTransactionRequest request;
        request.transactionId.reserve(stableNodeId_.size() + 48);
        request.transactionId.append("render-object/");
        if (!stableNodeId_.empty()) request.transactionId.append(stableNodeId_);
        else request.transactionId.append(std::to_string(sourceRange_.start)).append(":").append(std::to_string(sourceRange_.end));
        request.items = inlineItems();
        request.maxWidth = std::max(1.0, resolved.constraints.maxWidth);
        for (InlineItem& item : request.items) {
            if (!item.isAttachment()) continue;
            auto* attachment = inlineAttachment(item.stableNodeId);
            if (!attachment) return intrinsicSize_;
            if (item.type == InlineItemType::InlineCustomView || attachment->hasCustomMeasurement()) {
                auto customContext = resolved;
                const auto& style = item.style;
                customContext.fontStyle |= (style.bold ? Font::BOLD : 0) | (style.italic ? Font::ITALIC : 0);
                customContext.fontSize *= style.fontScale();
                attachment->measure(customContext);
            }
            if (attachment->kind() == RenderNodeKind::Text) {
                item.type = attachment->text().empty() ? InlineItemType::Glue : InlineItemType::TextRun;
                item.width = item.height = item.depth = 0;
                item.text = attachment->text();
                item.textSourceRanges.assign(item.text.size(), item.sourceRange);
                continue;
            }
            const IntrinsicSize& size = attachment->intrinsicSize();
            item.width = size.maxContentWidth;
            item.depth = size.descent;
            item.height = std::max(0.0, size.height - item.depth);
            if (item.type == InlineItemType::InlineImage) {
                if (item.width > request.maxWidth) {
                    const double scale = request.maxWidth / item.width;
                    item.width = request.maxWidth;
                    item.height *= scale;
                    item.depth *= scale;
                }
                if (const auto& view = attachment->platformView()) view->setSize(item.width, item.height, item.depth);
            }
        }
        request.fontFamily = resolved.fontName;
        request.fontStyle = resolved.fontStyle;
        request.fontSize = std::max(1, static_cast<int>(std::lround(resolved.fontSize)));
        request.generation = resolved.paragraphLayoutRuntime->documentGeneration();
        request.fontGeneration = resolved.paragraphLayoutRuntime->fontGeneration();
        request.lineHeight = RenderNodeLayoutSupport::lineHeight(resolved);
        if (resolved.reusableSourcePrefixEnd >= 0) {
            request.allowCacheReuse = sourceRange_.isValid() && sourceRange_.end <= resolved.reusableSourcePrefixEnd;
            // Mutable streaming tails cannot be reused yet; do not retain every historical layout.
            request.cacheResult = request.allowCacheReuse;
        }
        request.align = resolved.alignment;
        transactionResult_ = resolved.paragraphLayoutRuntime->executeForProjection(std::move(request), sourceRange_, this);
        if (transactionResult_ && transactionResult_->ready()) {
            const ParagraphFrame& frame = transactionResult_->paragraphFrame;
            intrinsicSize_.minContentWidth = frame.width;
            intrinsicSize_.maxContentWidth = frame.width;
            intrinsicSize_.height = frame.height;
            intrinsicSize_.ascent = frame.lines.empty() ? frame.height * 0.8 : frame.lines.front().baseline;
            intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
            const double spacing = trailingSpacing(resolved);
            if (spacing > 0.0) {
                intrinsicSize_.height += spacing;
                intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
            }
            return intrinsicSize_;
        }
        return intrinsicSize_;
    }
    intrinsicSize_ = ContainerRenderNode::measure(context);
    const double spacing = trailingSpacing(resolved);
    if (spacing > 0.0) {
        intrinsicSize_.height += spacing;
        intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
    }
    return intrinsicSize_;
}

void ParagraphRenderNode::layout(const LayoutContext& context) {
    if (requiresTransactionLayout()) {
        if (context.constraints.maxWidth != resolvedEnvironment_.constraints.maxWidth && RenderNodeLayoutSupport::hasCustomMeasurement(*this)) measure(context);
        rect_.width = context.constraints.maxWidth > 0.0 ? context.constraints.maxWidth : intrinsicSize_.maxContentWidth;
        rect_.height = intrinsicSize_.height;
        baseline_ = intrinsicSize_.ascent;
        return;
    }
    ContainerRenderNode::layout(context);
    const LayoutEnvironment& resolved = hasResolvedEnvironment() ? resolvedEnvironment() : context;
    rect_.height += trailingSpacing(resolved);
}

} // namespace md
