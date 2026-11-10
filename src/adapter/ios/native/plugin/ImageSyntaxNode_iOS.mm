//
//  ImageSyntaxNode_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ImageSyntaxNode_iOS.h"
#include "MLImageView_iOS.h"
#include "View_iOS.h"
#include "MLValueBridge.h"

namespace md {
std::shared_ptr<SpecNode> ImageSyntaxNode_iOS::buildSpecNode() {
    if (imageSource().empty()) return buildTextFallback();
    std::map<std::string, std::string> attributes = mAttributes;
    attributes["alt"] = alternativeText();
    const auto imageData = resolvedImageData(attributes["alt"]);
    std::shared_ptr<ImageSpecNode_iOS> element = std::make_shared<ImageSpecNode_iOS>(mName, attributes, imageData, mBuildParam);
    element->sourceRange = getSourceRange();
    element->stableNodeId = stableNodeId();
    const std::string source = imageSource();
    element->interaction = InteractionSpec(HitRegionRoleImage, source, getSourceRange(), stableNodeId());
    return element;
}

ImageSpecNode_iOS::~ImageSpecNode_iOS() {
}

ImageSpecNode_iOS::ImageSpecNode_iOS(const std::string& name, const std::map<std::string, std::string>& attributes, const std::shared_ptr<MLImageData>& imageData, const std::shared_ptr<MLBuildParam>& param) : CustomSpecNode(name, attributes) {
    const std::shared_ptr<MLBuildParam> copyParam = param;
    const auto copyImageData = imageData;
    NSDictionary *info = MLValueBridge::dictionary(mAttributes);
    ViewRenderBlock renderBlock = ^UIView *(NSDictionary *, double, double, double) {
        MLImageView_iOS *imageView = [[MLImageView_iOS alloc] initWithImageData:copyImageData buildParam:copyParam deferLoading:YES];
        return imageView;
    };
    mCustomView = std::make_shared<md::View_iOS>(imageData->width, imageData->height, 0.0, renderBlock, info);
}

} // namespace md
