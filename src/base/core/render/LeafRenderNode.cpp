//
//  LeafRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "LeafRenderNode.h"

#include "RenderNodeLayoutSupport.h"
#include "InlineItem.h"
#include "InlineTextMeasurer.h"
#include "VerticalMetrics.h"

#include <algorithm>
#include <cmath>

namespace md {

LeafRenderNode::LeafRenderNode(IntrinsicSize intrinsic, RenderNodeKind kind, const RenderNodeMetadata& metadata) : RenderNode(kind, metadata) {
    intrinsicSize_ = intrinsic;
}

std::unique_ptr<RenderNode> LeafRenderNode::clone() const {
    auto result = std::make_unique<LeafRenderNode>(intrinsicSize_, kind_);
    cloneInto(*result);
    return result;
}

IntrinsicSize LeafRenderNode::measure(const MeasureContext& context) {
    MeasureContext textContext = resolveEnvironment(context);
    if (kind_ == RenderNodeKind::Text && !text_.empty()) {
        const InlineTextMeasurer measurer(textContext);
        const double lineHeight = RenderNodeLayoutSupport::lineHeight(textContext);
        double width = 0.0;
        double measuredAscent = 0.0;
        double measuredDescent = 0.0;
        size_t lineCount = 1;
        size_t lineStart = 0;
        for (size_t index = 0; index <= text_.size(); ++index) {
            if (index != text_.size() && text_[index] != '\n') continue;
            const std::string line = text_.substr(lineStart, index - lineStart);
            const InlineTextMeasurement measurement = measurer.measure(InlineItem::textRun(line));
            measurement.requireReady();
            width = std::max(width, measurement.width);
            measuredAscent = std::max(measuredAscent, measurement.ascent);
            measuredDescent = std::max(measuredDescent, measurement.descent);
            lineStart = index + 1;
            if (index != text_.size()) ++lineCount;
        }
        intrinsicSize_.minContentWidth = width;
        intrinsicSize_.maxContentWidth = width;
        intrinsicSize_.height = std::max(lineHeight, measuredAscent + measuredDescent) * lineCount;
        if (measuredAscent + measuredDescent > 0.0) {
            const double leading = std::max(0.0, lineHeight - measuredAscent - measuredDescent);
            intrinsicSize_.ascent = measuredAscent + leading * 0.5;
            intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
        }
    }
    const double effectiveHeight = intrinsicSize_.height > 0.0 ? intrinsicSize_.height : RenderNodeLayoutSupport::lineHeight(textContext);
    const TextVerticalMetrics metrics = VerticalMetricsResolver::fallback(std::max(1.0, std::min(effectiveHeight, RenderNodeLayoutSupport::lineHeight(textContext))));
    if (intrinsicSize_.ascent + intrinsicSize_.descent <= 0.0) {
        intrinsicSize_.ascent = metrics.ascent;
        intrinsicSize_.descent = std::max(0.0, effectiveHeight - metrics.ascent);
    }
    intrinsicSize_.height = effectiveHeight;
    return intrinsicSize_;
}

void LeafRenderNode::layout(const LayoutContext& context) {
    resolveEnvironment(context);
    rect_.width = context.constraints.maxWidth > 0.0 ? std::max(intrinsicSize_.minContentWidth, std::min(intrinsicSize_.maxContentWidth, context.constraints.maxWidth)) : intrinsicSize_.maxContentWidth;
    rect_.height = intrinsicSize_.height;
    baseline_ = intrinsicSize_.baseline() > 0.0 ? intrinsicSize_.baseline() : rect_.height * 0.8;
}

} // namespace md
