//
//  InlineRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "InlineRenderNode.h"

#include "RenderNodeLayoutSupport.h"
#include "VerticalMetrics.h"

#include <algorithm>
#include <cmath>

namespace md {

std::unique_ptr<RenderNode> InlineRenderNode::clone() const {
    auto result = std::make_unique<InlineRenderNode>();
    cloneInto(*result);
    return result;
}

IntrinsicSize InlineRenderNode::measure(const MeasureContext& context) {
    intrinsicSize_ = {};
    const MeasureContext childContext = resolveEnvironment(context);
    for (const auto& child : children_) {
        const IntrinsicSize size = child->measure(childContext);
        intrinsicSize_.minContentWidth += size.minContentWidth;
        intrinsicSize_.maxContentWidth += size.maxContentWidth;
        intrinsicSize_.height = std::max(intrinsicSize_.height, size.height);
        intrinsicSize_.ascent = std::max(intrinsicSize_.ascent, size.ascent);
        intrinsicSize_.descent = std::max(intrinsicSize_.descent, size.descent);
    }
    if (intrinsicSize_.ascent + intrinsicSize_.descent <= 0.0) {
        const TextVerticalMetrics metrics = VerticalMetricsResolver::fallback(std::max(1.0, intrinsicSize_.height));
        intrinsicSize_.ascent = metrics.ascent;
        intrinsicSize_.descent = metrics.descent;
    }
    if (semantic_ == RenderSemantic::InlineCode) {
        const double inset = kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding;
        intrinsicSize_.minContentWidth += inset * 2.0;
        intrinsicSize_.maxContentWidth += inset * 2.0;
    }
    return intrinsicSize_;
}

void InlineRenderNode::layout(const LayoutContext& context) {
    LayoutContext childContext = resolveEnvironment(context);
    const double width = childContext.constraints.maxWidth > 0.0 ? childContext.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    const double lineHeight = std::max(1.0, intrinsicSize_.height);
    baseline_ = intrinsicSize_.ascent > 0.0 ? intrinsicSize_.ascent : lineHeight * 0.8;
    const bool inlineCode = semantic_ == RenderSemantic::InlineCode;
    const double codeInset = inlineCode ? kInlineCodeOuterSpacing + kInlineCodeHorizontalPadding : 0.0;
    double x = codeInset;
    double y = 0.0;
    double rowHeight = 0.0;
    for (const auto& child : children_) {
        const bool lineBreak = child->semantic() == RenderSemantic::LineBreak;
        if (lineBreak) {
            if (x > 0.0 || rowHeight > 0.0) y += rowHeight > 0.0 ? rowHeight : lineHeight;
            x = 0.0;
            rowHeight = 0.0;
            LayoutContext breakContext = childContext;
            breakContext.constraints = {};
            child->layout(breakContext);
            FrameRect breakRect = child->rect();
            breakRect.x = 0.0;
            breakRect.y = y;
            breakRect.width = 0.0;
            breakRect.height = 0.0;
            child->setRect(breakRect);
            continue;
        }
        const double childWidth = child->intrinsicSize().maxContentWidth;
        const double childHeight = std::max(lineHeight, child->intrinsicSize().height);
        if (!inlineCode && RenderNodeLayoutSupport::isWhitespaceOnlyText(*child) && (x == 0.0 || (width > 0.0 && x + childWidth > width))) {
            FrameRect whitespaceRect = child->rect();
            whitespaceRect.x = x;
            whitespaceRect.y = y;
            whitespaceRect.width = 0.0;
            whitespaceRect.height = 0.0;
            child->setRect(whitespaceRect);
            continue;
        }
        if (!inlineCode && x > 0.0 && width > 0.0 && x + childWidth > width) {
            y += rowHeight > 0.0 ? rowHeight : lineHeight;
            x = 0.0;
            rowHeight = 0.0;
        }
        LayoutContext itemContext = childContext;
        itemContext.constraints = {childWidth, childWidth, 0.0, 0.0};
        child->layout(itemContext);
        FrameRect childRect = child->rect();
        childRect.x = x;
        childRect.y = y + std::max(0.0, baseline_ - child->intrinsicSize().ascent);
        childRect.width = childWidth;
        childRect.height = childHeight;
        child->setRect(childRect);
        x += childWidth;
        rowHeight = std::max(rowHeight, childRect.y - y + childRect.height);
    }
    if (!inlineCode && width > 0.0 && (childContext.alignment == Align::Center || childContext.alignment == Align::Right || childContext.rtl)) {
        size_t lineStart = 0;
        while (lineStart < children_.size()) {
            while (lineStart < children_.size() && children_[lineStart]->rect().height <= 0.0) ++lineStart;
            if (lineStart >= children_.size()) break;
            const double lineBaseline = children_[lineStart]->rect().y + children_[lineStart]->baseline();
            size_t lineEnd = lineStart;
            double lineRight = 0.0;
            while (lineEnd < children_.size()) {
                const FrameRect& childRect = children_[lineEnd]->rect();
                if (childRect.height > 0.0 && std::abs(childRect.y + children_[lineEnd]->baseline() - lineBaseline) > 0.5) break;
                lineRight = std::max(lineRight, childRect.x + childRect.width);
                ++lineEnd;
            }
            const double offset = childContext.alignment == Align::Center ? std::max(0.0, (width - lineRight) * 0.5) : std::max(0.0, width - lineRight);
            for (size_t index = lineStart; index < lineEnd; ++index) {
                FrameRect childRect = children_[index]->rect();
                childRect.x += offset;
                children_[index]->setRect(childRect);
            }
            lineStart = lineEnd;
        }
    }
    rect_.width = inlineCode ? std::max(width, x + codeInset) : std::max(width, x);
    rect_.height = y + (rowHeight > 0.0 ? rowHeight : lineHeight);
}

} // namespace md
