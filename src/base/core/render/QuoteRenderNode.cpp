//
//  QuoteRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "QuoteRenderNode.h"

#include "RenderNodeLayoutSupport.h"

#include <algorithm>

namespace md {

std::unique_ptr<RenderNode> QuoteRenderNode::clone() const {
    auto result = std::make_unique<QuoteRenderNode>();
    result->rightToLeft_ = rightToLeft_;
    cloneInto(*result);
    return result;
}

IntrinsicSize QuoteRenderNode::measure(const MeasureContext& context) {
    intrinsicSize_ = {};
    rightToLeft_ = RenderNodeLayoutSupport::resolvesRightToLeft(*this, context);
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.quoteForegroundColor) setForegroundColor(style.quoteForegroundColor);
    MeasureContext childContext = resolveEnvironment(context);
    const LayoutInsets& insets = style.quoteContentInsets;
    const double ruleWidth = std::max(0.0, style.quoteRuleWidth);
    const double chrome = ruleWidth + insets.left + insets.right;
    const double contentWidth = childContext.constraints.maxWidth > 0.0 ? std::max(0.0, childContext.constraints.maxWidth - chrome) : 0.0;
    childContext.constraints.maxWidth = contentWidth;

    bool firstChild = true;
    const RenderNode* previous = nullptr;
    for (const auto& child : children_) {
        const IntrinsicSize size = child->measure(childContext);
        intrinsicSize_.minContentWidth = std::max(intrinsicSize_.minContentWidth, size.minContentWidth + chrome);
        intrinsicSize_.maxContentWidth = std::max(intrinsicSize_.maxContentWidth, size.maxContentWidth + chrome);
        intrinsicSize_.height += RenderNodeLayoutSupport::blockSpacingBefore(*child, previous, childContext) + size.height;
        if (firstChild) {
            intrinsicSize_.ascent = insets.top + size.ascent;
            firstChild = false;
        }
        previous = child.get();
    }
    intrinsicSize_.height += insets.top + insets.bottom;
    intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
    return intrinsicSize_;
}

void QuoteRenderNode::layout(const LayoutContext& context) {
    const MarkdownLayoutStyle& style = RenderNodeLayoutSupport::style(context);
    if (style.quoteForegroundColor) setForegroundColor(style.quoteForegroundColor);
    LayoutContext childContext = resolveEnvironment(context);
    const LayoutInsets& insets = style.quoteContentInsets;
    const double ruleWidth = std::max(0.0, style.quoteRuleWidth);
    const double chrome = ruleWidth + insets.left + insets.right;
    const double width = childContext.constraints.maxWidth > 0.0 ? childContext.constraints.maxWidth : std::max(intrinsicSize_.maxContentWidth, chrome);
    const double contentWidth = std::max(0.0, width - chrome);
    const double contentX = rightToLeft_ ? insets.right : ruleWidth + insets.left;
    childContext.constraints = {0.0, contentWidth, 0.0, 0.0};
    double y = insets.top;
    baseline_ = 0.0;
    const RenderNode* previous = nullptr;

    for (const auto& child : children_) {
        y += RenderNodeLayoutSupport::blockSpacingBefore(*child, previous, childContext);
        child->layout(childContext);
        FrameRect childRect = child->rect();
        childRect.x = contentX;
        childRect.y = y;
        childRect.width = contentWidth;
        child->setRect(childRect);
        if (baseline_ <= 0.0) baseline_ = childRect.y + child->baseline();
        y += childRect.height;
        previous = child.get();
    }

    rect_.width = width;
    rect_.height = y + insets.bottom;

    FrameRenderItem rule;
    rule.type = FrameTypeRule;
    rule.rect = {rightToLeft_ ? std::max(0.0, width - ruleWidth) : 0.0, 0.0, ruleWidth, rect_.height};
#if defined(DEBUG) && DEBUG
    rule.styleToken = "quote.rule";
#endif
    rule.semantic = RenderSemantic::QuoteRule;
    rule.foregroundColor = style.quoteRuleColor;
    if (!rule.foregroundColor) {
        rule.foregroundRGBA = 0xffdfe2e5;
        rule.hasForegroundColor = true;
    }
    localRenderItems_ = {std::move(rule)};
}

} // namespace md
