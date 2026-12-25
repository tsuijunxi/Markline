//
//  CustomContainerSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "SpecNode.h"
#include "View.h"
#include "CustomElement.h"
#include <functional>

namespace md {
class CustomElementBinding;
struct CustomMarkdownContent {
    std::string identifier;
    std::string source;
};
struct CustomContainerGeometry {
    FrameRect body;
    double height = 0.0;
};
struct CustomContainerLayoutContext {
    double maxWidth = 0.0;
    std::function<double(double)> measureMarkdown;
    CustomElementLayoutContext elementContext;
};
using CustomContainerLayout = std::function<CustomContainerGeometry(const CustomContainerLayoutContext&)>;
using CustomContainerGeometrySink = std::function<void(const FrameRect&)>;

struct CustomElementContainerBinding {
    CustomElementRequest request;
    std::shared_ptr<const CustomElementBinding> provider;
};

/// Business owns placement; the single Markdown region is a real child of this publication.
class CustomContainerSpecNode final : public SpecNode {
public:
    CustomContainerSpecNode(std::vector<std::shared_ptr<SpecNode>> children, std::shared_ptr<View> chrome,
        std::shared_ptr<const MarkdownRegionSource> source, CustomContainerLayout layout, CustomContainerGeometrySink geometry)
        : children_(std::move(children)), chrome_(std::move(chrome)), source_(std::move(source)), layout_(std::move(layout)), geometry_(std::move(geometry)) {}

    CustomContainerSpecNode(std::vector<std::shared_ptr<SpecNode>> children,
        std::shared_ptr<const MarkdownRegionSource> source, CustomElementRequest request,
        std::shared_ptr<const CustomElementBinding> provider)
        : children_(std::move(children)), source_(std::move(source)), element_(std::make_shared<const CustomElementContainerBinding>(CustomElementContainerBinding{std::move(request), std::move(provider)})) {}
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
private:
    std::vector<std::shared_ptr<SpecNode>> children_;
    std::shared_ptr<View> chrome_;
    std::shared_ptr<const MarkdownRegionSource> source_;
    CustomContainerLayout layout_;
    CustomContainerGeometrySink geometry_;
    std::shared_ptr<const CustomElementContainerBinding> element_;
};
}
