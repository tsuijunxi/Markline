//
//  ImageSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 29/7/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include <algorithm>
#include <cmath>
#include <regex>
#include "ImageSyntaxNode.h"
#include "StringHash.h"
#include "EmptySpecNode.h"
#include "TextSpecNode.h"
#include "LeafRenderNode.h"
#include "ResourceSizeRegistry.h"

namespace md {

ImageSyntaxNode::ImageSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes, const std::shared_ptr<MLBuildParam>& param) : SyntaxNode(name, attributes), mBuildParam(param) {
    
}


namespace {

class ImageSpecNode final : public SpecNode {
public:
    ImageSpecNode(std::shared_ptr<MLImageData> imageData, SourceRange range, std::string interactionOwnerId)
        : imageData_(std::move(imageData)) {
        sourceRange = range;
        stableNodeId = std::move(interactionOwnerId);
        interaction = InteractionSpec(HitRegionRoleImage, imageData_->src, range, stableNodeId);
    }


    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override {
        auto frame = std::make_unique<LeafRenderNode>(IntrinsicSize{imageData_->width, imageData_->width, imageData_->height}, RenderNodeKind::CustomView, renderMetadata(overrides));
        frame->setText(imageData_->alt.empty() ? imageData_->src : imageData_->alt);
        return frame;
    }

private:
    std::shared_ptr<MLImageData> imageData_;
};

std::string attributeValue(const std::map<std::string, std::string>& attributes, const char* key) {
    const auto found = attributes.find(key);
    return found == attributes.end() ? std::string() : found->second;
}

double positiveDimension(const std::map<std::string, std::string>& attributes, const char* key) {
    const auto found = attributes.find(key);
    if (found == attributes.end()) return 0.0;
    try {
        const double value = std::stod(found->second);
        return std::isfinite(value) ? std::max(0.0, value) : 0.0;
    } catch (...) {
        return 0.0;
    }
}

}

std::string ImageSyntaxNode::imageSource() const {
    const auto source = mAttributes.find("src");
    return source == mAttributes.end() ? std::string() : source->second;
}

std::string ImageSyntaxNode::alternativeText() {
    const auto alt = mAttributes.find("alt");
    if (alt != mAttributes.end() && !alt->second.empty()) return alt->second;
    return getRawContent();
}

std::shared_ptr<MLImageData> ImageSyntaxNode::resolvedImageData(const std::string& fallbackAlt) const {
    constexpr double defaultAspectRatio = 9.0 / 16.0;
    const double maxWidth = std::max(1.0, mBuildParam ? mBuildParam->maxWidth : 320.0);
    const double declaredWidth = positiveDimension(mAttributes, "width");
    const double declaredHeight = positiveDimension(mAttributes, "height");
    const std::string source = attributeValue(mAttributes, "src");
    const ResourceSize intrinsic = ResourceSizeRegistry::shared().intrinsicSize(source);
    const bool hasIntrinsicSize = intrinsic.width > 0.0 && intrinsic.height > 0.0;
    const double intrinsicAspectRatio = hasIntrinsicSize ? intrinsic.height / intrinsic.width : defaultAspectRatio;
    const double sourceWidth = declaredWidth > 0.0 ? declaredWidth : hasIntrinsicSize ? intrinsic.width : maxWidth;
    const double aspectRatio = declaredWidth > 0.0 && declaredHeight > 0.0 ? declaredHeight / declaredWidth : intrinsicAspectRatio;
    const double width = std::min(sourceWidth, maxWidth);
    const double resolvedHeight = declaredHeight > 0.0 && declaredWidth <= 0.0 ? declaredHeight * (width / sourceWidth) : width * aspectRatio;
    return std::make_shared<MLImageData>(MLImageData{source, attributeValue(mAttributes, "alt").empty() ? fallbackAlt : attributeValue(mAttributes, "alt"),
        attributeValue(mAttributes, "title"), width, std::max(1.0, std::min(std::isfinite(resolvedHeight) ? resolvedHeight : 1.0, 32768.0))});
}

std::shared_ptr<SpecNode> ImageSyntaxNode::buildTextFallback() {
    const std::string alt = alternativeText();
    if (alt.empty()) return bindSpecNode(EmptySpecNode::get());
    return bindSpecNode(std::make_shared<TextSpecNode>(alt));
}

std::shared_ptr<SpecNode> ImageSyntaxNode::buildSpecNode() {
    const auto imageData = resolvedImageData(alternativeText());
    if (imageData->src.empty()) return buildTextFallback();
    return bindSpecNode(std::make_shared<ImageSpecNode>(imageData, getSourceRange(), stableNodeId()));
}

} // namespace md
