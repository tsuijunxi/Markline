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
#include "ResourceSizing.h"

#include <utility>

namespace md {

CustomSyntaxNode_Android::~CustomSyntaxNode_Android() {

}

std::shared_ptr<SpecNode> CustomSyntaxNode_Android::buildSpecNode() {
    if (!mGenerator) return SyntaxNode::buildSpecNode();
    std::string content = "";
    for (auto& node : mChildren) {
        content += node->getRawContent();
    }
    auto attributes = mAttributes;
    attributes["content"] = content;
    hasPlatformView_ = false;
    auto result = mGenerator->layoutView(mName, attributes);
    const ResourceSize size = ResourceSize{std::get<0>(result), std::get<1>(result), std::get<2>(result)}.normalized();
    attributes["width"] = std::to_string(size.width);
    attributes["height"] = std::to_string(size.height);
    attributes["depth"] = std::to_string(size.depth);
    jobject jView = mGenerator->createView(mName, attributes);
    if (!jView) return SyntaxNode::buildSpecNode();
    hasPlatformView_ = true;
    auto view = std::make_shared<View_Android>(size.width, size.height, size.depth, jView);
    auto element = std::make_shared<CustomSpecNode>(mName, attributes, std::move(view));
    return bindSpecNode(element);
}

bool CustomSyntaxNode_Android::isCustomInline() const {
    return hasPlatformView_;
}



} // namespace md
