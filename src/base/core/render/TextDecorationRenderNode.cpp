//
//  TextDecorationRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextDecorationRenderNode.h"

#include "RenderNodeLayoutSupport.h"

#include <algorithm>
#include <cmath>

namespace md {

TextDecorationRenderNode::TextDecorationRenderNode(std::unique_ptr<RenderNode> content, TextDecoration decoration, const RenderNodeMetadata& metadata) : RenderNode(RenderNodeKind::Inline, metadata), decoration_(decoration) {
    if (content) {
        applyDecorationStyle(*content, decoration);
        if (!sourceRange_.isValid()) setSourceRange(content->sourceRange());
#if defined(DEBUG) && DEBUG
        setStyleToken(content->styleToken());
#endif
        setSemantic(content->semantic());
    }
    appendChild(std::move(content));
}

std::unique_ptr<RenderNode> TextDecorationRenderNode::clone() const {
    auto result = std::make_unique<TextDecorationRenderNode>(nullptr, decoration_);
    result->decorationThickness_ = decorationThickness_;
    result->underlineBottomOffset_ = underlineBottomOffset_;
    result->decorationColor_ = decorationColor_;
    cloneInto(*result);
    return result;
}

void TextDecorationRenderNode::applyDecorationStyle(RenderNode& object, TextDecoration decoration) {
#if defined(DEBUG) && DEBUG
    const std::string suffix = decoration == TextDecoration::Underline ? ".underline" : ".strikethrough";
    std::string style = object.styleToken();
    if (style.find(suffix) == std::string::npos) object.setStyleToken(style.empty() ? "text" + suffix : style + suffix);
    for (const auto& child : object.editChildren()) {
        if (child) applyDecorationStyle(*child, decoration);
    }
#else
    (void)object; (void)decoration;
#endif
}

IntrinsicSize TextDecorationRenderNode::measure(const MeasureContext& context) {
    const MeasureContext childContext = resolveEnvironment(context);
    intrinsicSize_ = {};
    if (children_.empty() || !children_.front()) return intrinsicSize_;
    intrinsicSize_ = children_.front()->measure(childContext);
    return intrinsicSize_;
}

void TextDecorationRenderNode::collectTextRects(const RenderNode& object, double parentX, double parentY, std::vector<FrameRect>& rects) const {
    const FrameRect objectRect = object.rect();
    const double x = parentX + objectRect.x;
    const double y = parentY + objectRect.y;
    if (object.kind() == RenderNodeKind::Text && objectRect.width > 0.0 && objectRect.height > 0.0) rects.push_back({x, y, objectRect.width, objectRect.height});
    for (const auto& child : object.children()) {
        if (child) collectTextRects(*child, x, y, rects);
    }
}

std::vector<FrameRect> TextDecorationRenderNode::decorationRules(const RenderNode& content) const {
    std::vector<FrameRect> textRects;
    collectTextRects(content, 0.0, 0.0, textRects);
    std::vector<FrameRect> rules;
    for (const FrameRect& textRect : textRects) {
        const double y = decoration_ == TextDecoration::Underline ? textRect.y + std::max(0.0, textRect.height - underlineBottomOffset_) : textRect.y + std::max(0.0, (textRect.height - decorationThickness_) * 0.55);
        const FrameRect next = {textRect.x, y, textRect.width, decorationThickness_};
        auto line = std::find_if(rules.begin(), rules.end(), [y](const FrameRect& rule) { return std::abs(rule.y - y) <= 0.5; });
        if (line == rules.end()) {
            rules.push_back(next);
            continue;
        }
        const double right = std::max(line->x + line->width, next.x + next.width);
        line->x = std::min(line->x, next.x);
        line->width = right - line->x;
    }
    std::sort(rules.begin(), rules.end(), [](const FrameRect& left, const FrameRect& right) {
        if (left.y != right.y) return left.y < right.y;
        return left.x < right.x;
    });
    return rules;
}

void TextDecorationRenderNode::layout(const LayoutContext& context) {
    if (children_.empty() || !children_.front()) {
        rect_ = {0.0, 0.0, 0.0, 0.0};
        localRenderItems_.clear();
        return;
    }

    RenderNode& content = *children_.front();
    LayoutContext childContext = resolveEnvironment(context);
    const MarkdownLayoutStyle& markdownStyle = RenderNodeLayoutSupport::style(childContext);
    if (decoration_ == TextDecoration::Underline) {
        decorationThickness_ = std::max(0.5, markdownStyle.underlineWidth);
        underlineBottomOffset_ = decorationThickness_ * std::max(1.0, markdownStyle.underlineBottomPaddingFactor);
        decorationColor_ = markdownStyle.underlineColor;
    } else {
        decorationThickness_ = std::max(0.5, markdownStyle.strikeThroughWidth);
        decorationColor_ = markdownStyle.strikeThroughColor;
    }
    content.layout(childContext);
    const FrameRect contentRect = content.rect();
    rect_ = {0.0, 0.0, contentRect.width, contentRect.height};
    baseline_ = content.baseline();
    content.setRect({0.0, 0.0, contentRect.width, contentRect.height});

    localRenderItems_.clear();
#if defined(DEBUG) && DEBUG
    const std::string style = decoration_ == TextDecoration::Underline ? "text-decoration.underline" : "text-decoration.strike";
#endif
    std::vector<FrameRect> rules = decorationRules(content);
    if (rules.empty() && contentRect.width > 0.0 && contentRect.height > 0.0) {
        rules.push_back({0.0, decoration_ == TextDecoration::Underline ? std::max(0.0, contentRect.height - underlineBottomOffset_) : std::max(0.0, (contentRect.height - decorationThickness_) * 0.55), contentRect.width, decorationThickness_});
    }
    for (const FrameRect& rect : rules) {
        FrameRenderItem rule;
        rule.type = FrameTypeRule;
        rule.rect = rect;
#if defined(DEBUG) && DEBUG
        rule.styleToken = style;
#endif
        rule.semantic = decoration_ == TextDecoration::Underline ? RenderSemantic::Underline : RenderSemantic::Strikethrough;
        rule.foregroundColor = decorationColor_;
        localRenderItems_.push_back(std::move(rule));
    }
}

} // namespace md
