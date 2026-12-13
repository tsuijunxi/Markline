//
//  CustomSyntaxNode_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CustomSyntaxNode_Android.h"
#include "jni_helper.h"
#include "SpecNode.h"
#include "CustomContainerSpecNode.h"
#include "ResourceSizing.h"

#include <utility>

namespace md {

CustomSyntaxNode_Android::~CustomSyntaxNode_Android() {

}

std::shared_ptr<SpecNode> CustomSyntaxNode_Android::buildSpecNode() {
    if (!mGenerator) return SyntaxNode::buildSpecNode();
    if (isCustomContainer()) {
        auto attributes = mAttributes;
        attributes["width"] = "0"; attributes["height"] = "0"; attributes["depth"] = "0";
        jobject nativeView = mGenerator->createView(mName, attributes);
        if (!nativeView) throw std::runtime_error("container native view factory missing");
        auto chrome = std::make_shared<View_Android>(0, 0, 0, nativeView);
        auto source = std::make_shared<MarkdownRegionSource>(); source->identifier = stableNodeId() + "/" + content_.identifier; source->source = content_.source; source->ownerRange = mSourceRange;
        std::vector<std::shared_ptr<SpecNode>> children;
        for (const auto& child : mChildren) if (child) children.push_back(child->buildSpecNode());
        auto generator = mGenerator; const auto name = mName;
        return bindSpecNode(std::make_shared<CustomContainerSpecNode>(std::move(children), chrome, source,
            [generator, name, attributes](const CustomContainerLayoutContext& context) { return generator->layoutContainer(name, attributes, context); },
            [chrome](const FrameRect& rect) { chrome->setContentRect(rect.x, rect.y, rect.width, rect.height); }));
    }
    std::string content = "";
    for (auto& node : mChildren) {
        content += node->getRawContent();
    }
    auto attributes = mAttributes;
    attributes["content"] = content;
    hasPlatformView_ = false;
    const bool constrained = mGenerator->supportsConstrainedMeasurement(mName);
    const auto result = constrained ? std::make_tuple(0.0, 0.0, 0.0) : mGenerator->layoutView(mName, attributes);
    const auto measurementAttributes = attributes;
    const ResourceSize size = ResourceSize{std::get<0>(result), std::get<1>(result), std::get<2>(result)}.normalized();
    attributes["width"] = std::to_string(size.width);
    attributes["height"] = std::to_string(size.height);
    attributes["depth"] = std::to_string(size.depth);
    jobject jView = mGenerator->createView(mName, attributes);
    if (!jView) return SyntaxNode::buildSpecNode();
    hasPlatformView_ = true;
    auto view = std::make_shared<View_Android>(size.width, size.height, size.depth, jView);
    CustomContentMeasure measure;
    if (constrained) {
        auto generator = mGenerator;
        const auto name = mName;
        measure = [generator, name, measurementAttributes](const CustomContentMeasureContext& context) {
            return generator->measureView(name, measurementAttributes, context);
        };
    }
    auto element = std::make_shared<CustomSpecNode>(mName, attributes, std::move(view), std::move(measure));
    return bindSpecNode(element);
}

void CustomSyntaxNode_Android::prepareCustomContent(const std::string& body,
    const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) {
    if (!isCustomContainer()) return;
    content_ = mGenerator->containerContent(mName, mAttributes, body);
    if (content_.identifier.empty()) throw std::invalid_argument("Markdown region identifier required");
    replaceChildren(parseMarkdown(content_.source)->mChildren);
}

bool CustomSyntaxNode_Android::isCustomInline() const {
    return !isCustomContainer() && hasPlatformView_;
}



} // namespace md
