//
//  ScriptRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ScriptRenderNode.h"

#include "RenderNodeLayoutSupport.h"

#include <algorithm>

namespace md {

ScriptRenderNode::ScriptRenderNode(std::unique_ptr<RenderNode> base, std::unique_ptr<RenderNode> subscript, std::unique_ptr<RenderNode> superscript, const RenderNodeMetadata& metadata) : RenderNode(RenderNodeKind::Inline, metadata) {
    if (base) appendChild(std::move(base));
    if (subscript) {
        subscriptIndex_ = children_.size();
        appendChild(std::move(subscript));
    }
    if (superscript) {
        superscriptIndex_ = children_.size();
        appendChild(std::move(superscript));
    }
}

std::unique_ptr<RenderNode> ScriptRenderNode::clone() const {
    auto result = std::make_unique<ScriptRenderNode>(nullptr, nullptr, nullptr);
    result->subscriptIndex_ = subscriptIndex_;
    result->superscriptIndex_ = superscriptIndex_;
    cloneInto(*result);
    return result;
}

IntrinsicSize ScriptRenderNode::measure(const MeasureContext& context) {
    const MeasureContext baseContext = resolveEnvironment(context);
    const double lineHeight = RenderNodeLayoutSupport::lineHeight(baseContext);
    IntrinsicSize baseSize;
    if (!children_.empty()) baseSize = children_.front()->measure(baseContext);

    MeasureContext scriptContext = baseContext;
    scriptContext.fontSize *= 0.75;
    scriptContext.scale *= 0.75;
    if (scriptContext.lineHeight > 0.0) scriptContext.lineHeight *= 0.75;

    IntrinsicSize subSize;
    IntrinsicSize supSize;
    if (subscriptIndex_ < children_.size()) subSize = children_[subscriptIndex_]->measure(scriptContext);
    if (superscriptIndex_ < children_.size()) supSize = children_[superscriptIndex_]->measure(scriptContext);

    const double scriptWidth = std::max(subSize.maxContentWidth, supSize.maxContentWidth);
    intrinsicSize_.minContentWidth = baseSize.minContentWidth + scriptWidth;
    intrinsicSize_.maxContentWidth = baseSize.maxContentWidth + scriptWidth;
    intrinsicSize_.ascent = std::max(baseSize.ascent, supSize.height > 0.0 ? baseSize.ascent * 0.35 + supSize.height : baseSize.ascent);
    intrinsicSize_.descent = std::max(baseSize.descent, subSize.height > 0.0 ? baseSize.descent * 0.35 + subSize.height : baseSize.descent);
    intrinsicSize_.height = std::max(lineHeight, intrinsicSize_.ascent + intrinsicSize_.descent);
    return intrinsicSize_;
}

void ScriptRenderNode::layout(const LayoutContext& context) {
    const LayoutContext baseContext = resolveEnvironment(context);
    baseline_ = intrinsicSize_.ascent;
    double scriptX = 0.0;
    if (!children_.empty()) {
        LayoutContext childContext = baseContext;
        childContext.constraints = {0.0, children_.front()->intrinsicSize().maxContentWidth, 0.0, 0.0};
        children_.front()->layout(childContext);
        FrameRect baseRect = children_.front()->rect();
        baseRect.x = 0.0;
        baseRect.y = baseline_ - children_.front()->baseline();
        children_.front()->setRect(baseRect);
        scriptX = baseRect.width;
    }

    LayoutContext scriptContext = baseContext;
    scriptContext.fontSize *= 0.75;
    scriptContext.scale *= 0.75;
    if (scriptContext.lineHeight > 0.0) scriptContext.lineHeight *= 0.75;
    auto layoutScript = [&](size_t index, bool superscript) {
        if (index >= children_.size()) return;
        RenderNode& script = *children_[index];
        scriptContext.constraints = {0.0, script.intrinsicSize().maxContentWidth, 0.0, 0.0};
        script.layout(scriptContext);
        FrameRect rect = script.rect();
        rect.x = scriptX;
        rect.y = superscript ? baseline_ - script.baseline() - context.fontSize * 0.35 : baseline_ + context.fontSize * 0.15;
        script.setRect(rect);
    };
    layoutScript(subscriptIndex_, false);
    layoutScript(superscriptIndex_, true);
    rect_ = {0.0, 0.0, intrinsicSize_.maxContentWidth, intrinsicSize_.height};
}

} // namespace md
