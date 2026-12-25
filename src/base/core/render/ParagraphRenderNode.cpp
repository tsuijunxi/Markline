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

bool ParagraphRenderNode::prepareFragmentProjection(double x, double y, bool allowReuse) {
    if (!transactionResult_) { fragmentProjection_.reset(); projectionStyle_.reset(); return false; }
    const bool coalesceText = textRuns().empty();
    if (allowReuse && coalesceText && fragmentProjection_ && fragmentProjection_->ready() && projectionX_ == x && projectionY_ == y && projectionStyle_ == resolvedEnvironment_.markdownStyle) return true;
    fragmentProjection_ = std::make_shared<const ParagraphFragmentProjection>(ParagraphFragmentBuilder::build(*transactionResult_, resolvedEnvironment_, x, y, coalesceText));
    projectionX_ = x;
    projectionY_ = y;
    projectionStyle_ = resolvedEnvironment_.markdownStyle;
    return false;
}

bool ParagraphRenderNode::requiresTransactionLayout() const {
    return !inlineItems().empty();
}

IntrinsicSize ParagraphRenderNode::measure(const MeasureContext& context) {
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
        transactionResult_ = resolved.paragraphLayoutRuntime->execute(std::move(request));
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
