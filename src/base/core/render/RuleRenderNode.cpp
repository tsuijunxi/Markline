//
//  RuleRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RuleRenderNode.h"

#include <algorithm>

namespace md {

RuleRenderNode::RuleRenderNode(double thickness, double verticalMargin, const RenderNodeMetadata& metadata) : RenderNode(RenderNodeKind::Rule, metadata), thickness_(std::max(1.0, thickness)), verticalMargin_(std::max(0.0, verticalMargin)) {}

std::unique_ptr<RenderNode> RuleRenderNode::clone() const {
    auto result = std::make_unique<RuleRenderNode>(thickness_, verticalMargin_);
    cloneInto(*result);
    return result;
}

IntrinsicSize RuleRenderNode::measure(const MeasureContext& context) {
    resolveEnvironment(context);
    intrinsicSize_ = {0.0, 0.0, thickness_ + verticalMargin_ * 2.0};
    intrinsicSize_.setVerticalMetrics(thickness_ + verticalMargin_, verticalMargin_);
    return intrinsicSize_;
}

void RuleRenderNode::layout(const LayoutContext& context) {
    resolveEnvironment(context);
    const double width = context.constraints.maxWidth > 0.0 ? context.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    rect_ = {0.0, 0.0, width, thickness_ + verticalMargin_ * 2.0};
    baseline_ = thickness_ + verticalMargin_;

    FrameRenderItem rule;
    rule.type = FrameTypeRule;
    rule.rect = {0.0, verticalMargin_, width, thickness_};
#if defined(DEBUG) && DEBUG
    rule.styleToken = "rule";
#endif
    rule.semantic = RenderSemantic::HorizontalRule;
    localRenderItems_ = {std::move(rule)};
}

} // namespace md
