//
//  CustomSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 29/7/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CustomSpecNode.h"
#include "CustomViewRenderNode.h"
#include <utility>


namespace md {

CustomSpecNode::CustomSpecNode(const std::string& name, const std::map<std::string, std::string>& attributes, std::shared_ptr<View> view, CustomContentMeasure measure) : mCustomView(std::move(view)), mMeasure(std::move(measure)), mAttributes(attributes), mName(name) {
}


std::unique_ptr<RenderNode> CustomSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<CustomViewRenderNode> object = std::make_unique<CustomViewRenderNode>(mCustomView, renderMetadata(overrides), mMeasure);
    const auto alt = mAttributes.find("alt");
    const auto content = mAttributes.find("content");
    if (alt != mAttributes.end() && !alt->second.empty()) object->setText(alt->second);
    else if (content != mAttributes.end() && !content->second.empty()) object->setText(content->second);
    return object;
}

} // namespace md
