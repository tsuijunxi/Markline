//
//  CustomViewRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "LeafRenderNode.h"
#include "ResourceSizing.h"
#include "CustomContentMeasure.h"

namespace md {

class CustomViewRenderNode final : public LeafRenderNode {
public:
    explicit CustomViewRenderNode(std::shared_ptr<View> view, const RenderNodeMetadata& metadata = {}, CustomContentMeasure measure = {})
        : LeafRenderNode(measure ? IntrinsicSize{} : intrinsicSizeFor(view), RenderNodeKind::CustomView, metadata), measure_(std::move(measure)) {
        setPlatformView(std::move(view));
    }

    std::unique_ptr<RenderNode> clone() const override {
        auto result = std::make_unique<CustomViewRenderNode>(platformView_, RenderNodeMetadata{}, measure_);
        cloneInto(*result);
        return result;
    }

    bool supportsStructuralReuse() const override { return false; }

    bool hasCustomMeasurement() const override { return bool(measure_); }

    IntrinsicSize measure(const MeasureContext& context) override {
        const auto resolved = resolveEnvironment(context);
        if (measure_) {
            const CustomContentMeasureContext request{resolved.constraints, resolved.fontName, resolved.fontSize, resolved.fontStyle};
            if (!measured_ || !(request == lastMeasure_)) {
                const ResourceSize size = measure_(request).normalized();
                intrinsicSize_ = {size.width, size.width, size.height + size.depth, size.height, size.depth};
                lastMeasure_ = request;
                measured_ = true;
            }
        }
        return LeafRenderNode::measure(context);
    }

    void layout(const LayoutContext& context) override {
        measure(context);
        LeafRenderNode::layout(context);
    }

private:
    CustomContentMeasure measure_;
    CustomContentMeasureContext lastMeasure_;
    bool measured_ = false;

    static IntrinsicSize intrinsicSizeFor(const std::shared_ptr<View>& view) {
        if (!view) return {};
        const ResourceSize size = ResourceSize{view->getWidth(), view->getHeight(), view->getDepth()}.normalized();
        return {size.width, size.width, size.height + size.depth, size.height, size.depth};
    }
};

} // namespace md
