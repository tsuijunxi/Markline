//
//  ImageSyntaxNode_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SpecNodeGroup.h"
#include "ImageSyntaxNode_Android.h"
#include "jni_helper.h"
#include "View_Android.h"

namespace md {

ImageSyntaxNode_Android::~ImageSyntaxNode_Android() {

}

std::shared_ptr<SpecNode> ImageSyntaxNode_Android::buildSpecNode() {
    const auto imageData = resolvedImageData(alternativeText());
    if (imageData->src.empty() || !mGenerator) return buildTextFallback();
    auto attributes = mAttributes;
    attributes["width"] = std::to_string(imageData->width);
    attributes["height"] = std::to_string(imageData->height);
    attributes["depth"] = "0";
    attributes["alt"] = alternativeText();

    jobject jView = mGenerator->createView(mName, attributes);
    std::shared_ptr<SpecNode> element = std::make_shared<ImageSpecNode_Android>(mName, attributes, imageData->width, imageData->height, 0.0, jView);

    element->sourceRange = getSourceRange();
    element->stableNodeId = stableNodeId();
    element->interaction = InteractionSpec(HitRegionRoleImage, imageData->src, getSourceRange(), stableNodeId());
    return element;
}

ImageSpecNode_Android::ImageSpecNode_Android(const std::string& name, const std::map<std::string, std::string>& attributes, double width, double height, double depth, jobject jView) : CustomSpecNode(name, attributes) {
    mCustomView = std::make_shared<View_Android>(width, height, depth, jView);
}

ImageSpecNode_Android::~ImageSpecNode_Android() {
    if (mCustomView) {
        mCustomView = nullptr;
    }
}

} // namespace md
