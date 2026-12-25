//
//  CustomContainerSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CustomContainerSpecNode.h"
#include "BlockRenderNode.h"
#include "CustomElementView.h"
#include "CustomElementRegistry.h"
#include <cmath>
#include <stdexcept>
#include <atomic>
#include <thread>

namespace md {
namespace {
class CustomContainerRenderNode final : public BlockRenderNode {
public:
    CustomContainerRenderNode(std::shared_ptr<View> chrome, CustomContainerLayout layout,
        CustomContainerGeometrySink sink, const RenderNodeMetadata& metadata,
        std::shared_ptr<const CustomElementContainerBinding> element = {})
        : BlockRenderNode(RenderNodeKind::Generic, metadata), layout_(std::move(layout)), sink_(std::move(sink)), element_(std::move(element)) { platformView_ = std::move(chrome); }

    std::unique_ptr<RenderNode> clone() const override {
        auto copy = std::make_unique<CustomContainerRenderNode>(platformView_, layout_, sink_, RenderNodeMetadata{}, element_);
        copy->geometry_ = geometry_; copy->measuredWidth_ = measuredWidth_;
        cloneInto(*copy);
        if (element_) {
            copy->platformView_.reset();
            copy->measuredWidth_ = -1;
        }
        return copy;
    }

    bool supportsStructuralReuse() const override { return false; }

    IntrinsicSize measure(const MeasureContext& context) override {
        auto childContext = resolveEnvironment(context);
        const double width = std::max(1.0, context.constraints.maxWidth);
        struct MeasurementAccess {
            std::atomic<bool> active{true};
            const std::thread::id owner = std::this_thread::get_id();
            RenderNode* node = nullptr;
            LayoutContext context;
            double height = -1.0, width = -1.0;
        };
        auto access = std::make_shared<MeasurementAccess>();
        access->node = children_.front().get(); access->context = childContext;
        struct ExpireAccess {
            std::shared_ptr<MeasurementAccess> access;
            ~ExpireAccess() { access->active = false; access->node = nullptr; access->context = {}; }
        } expire{access};
        CustomContainerLayoutContext input;
        input.maxWidth = width;
        input.elementContext.constraints = childContext.constraints;
        input.elementContext.fontName = childContext.fontName;
        input.elementContext.fontSize = childContext.fontSize;
        input.elementContext.fontStyle = childContext.fontStyle;
        input.elementContext.rasterScale = childContext.rasterScale;
        input.elementContext.foreground = childContext.foreground;
        input.elementContext.background = childContext.background;
        input.measureMarkdown = [access, width](double bodyWidth) {
            if (!access->active || access->owner != std::this_thread::get_id()) throw std::logic_error("container measurement context expired or used on another thread");
            if (!std::isfinite(bodyWidth) || bodyWidth <= 0 || bodyWidth > width) throw std::invalid_argument("invalid Markdown region width");
            access->context.constraints = {0.0, bodyWidth, 0.0, 0.0};
            access->node->measure(access->context);
            access->node->layout(access->context);
            access->width = bodyWidth;
            return access->height = access->node->rect().height;
        };
        if (element_) {
            auto prepare = input.elementContext;
            prepare.constraints.maxWidth = width;
            prepare.measureMarkdown = input.measureMarkdown;
            CustomElementPreparation result;
            try { result = element_->provider->prepare(element_->request, prepare); }
            catch (const std::exception&) { result = {CustomElementStatus::Failed, {}}; }
            if (result.ready()) {
                geometry_ = {result.element->markdownRect, result.element->size.height + result.element->size.depth};
                const auto& body = geometry_.body;
                if (std::abs(result.element->size.width - width) > 0.01 || access->height < 0 ||
                    !std::isfinite(body.x) || !std::isfinite(body.y) || !std::isfinite(body.width) || !std::isfinite(body.height) ||
                    body.x < 0 || body.y < 0 || std::abs(body.width-access->width) > 0.01 ||
                    std::abs(body.height-access->height) > 0.01 || body.x+body.width > width+0.01 || geometry_.height < body.y+body.height)
                    result = {CustomElementStatus::Failed, {}};
            }
            if (result.ready()) platformView_ = std::make_shared<CustomElementView>(result.element);
            else {
                // Preserve the already declared child document on preparation
                // failure. Another provider must never reinterpret its body.
                platformView_.reset();
                geometry_ = {{0, 0, width, input.measureMarkdown(width)}, access->height};
            }
        } else geometry_ = layout_(input);
        access->active = false;
        const auto& body = geometry_.body;
        if (access->height < 0 || !std::isfinite(geometry_.height) || !std::isfinite(body.x) || !std::isfinite(body.y) || !std::isfinite(body.width) || !std::isfinite(body.height) ||
            body.x < 0 || body.y < 0 || std::abs(body.width - access->width) > 0.01 || std::abs(body.height - access->height) > 0.01 ||
            body.x + body.width > width + 0.01 || geometry_.height < body.y + body.height || geometry_.height > 10000000)
            throw std::invalid_argument("container layout must place the measured Markdown region inside its bounds");
        measuredWidth_ = width;
        if (sink_) sink_(body);
        intrinsicSize_ = {width, width, geometry_.height, geometry_.height, 0.0};
        return intrinsicSize_;
    }

    void layout(const LayoutContext& context) override {
        if (std::abs(context.constraints.maxWidth - measuredWidth_) > 0.01) measure(context);
        children_.front()->setRect(geometry_.body);
        rect_.width = measuredWidth_; rect_.height = geometry_.height; baseline_ = rect_.height;
        localRenderItems_.clear();
        if (platformView_) {
            FrameRenderItem chrome; chrome.type = FrameTypeCustomView;
            chrome.rect = {0, 0, rect_.width, rect_.height}; chrome.platformView = platformView_; chrome.isContainerChrome = true;
            localRenderItems_.push_back(std::move(chrome));
        } else {
            FrameRenderItem structural;
            structural.type = FrameTypeVertical;
            structural.rect = {0, 0, rect_.width, rect_.height};
            localRenderItems_.push_back(std::move(structural));
        }
    }
private:
    CustomContainerLayout layout_;
    CustomContainerGeometrySink sink_;
    CustomContainerGeometry geometry_;
    std::shared_ptr<const CustomElementContainerBinding> element_;
    double measuredWidth_ = -1.0;
};
}
std::unique_ptr<RenderNode> CustomContainerSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    auto container = std::make_unique<CustomContainerRenderNode>(chrome_, layout_, geometry_, renderMetadata(overrides), element_);
    auto region = std::make_unique<BlockRenderNode>(RenderNodeKind::Document);
    FrameRenderItem marker; marker.type = FrameTypeVertical; marker.markdownRegion = source_;
    region->setLocalRenderItems({std::move(marker)});
    for (const auto& child : children_) if (child) region->appendChild(child->buildRenderNode());
    container->appendChild(std::move(region));
    return container;
}
}
