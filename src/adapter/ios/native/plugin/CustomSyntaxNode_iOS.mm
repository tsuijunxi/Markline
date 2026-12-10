//
//  CustomSyntaxNode_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 6/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "CustomSyntaxNode_iOS.h"
#include "SpecNode.h"
#include "MLValueBridge.h"
#include "ResourceSizing.h"

#include <utility>

namespace md {

std::shared_ptr<SpecNode> CustomSyntaxNode_iOS::buildSpecNode() {
    if ((!mLayoutRender.layoutBlock && !mLayoutRender.measureBlock) || !mLayoutRender.renderBlock) return SyntaxNode::buildSpecNode();
    std::string content = "";
    for (auto& node : mChildren) {
        content += node->getRawContent();
    }
    auto attributes = mAttributes;
    attributes["content"] = content;
    
    NSDictionary *info = MLValueBridge::dictionary(attributes);
    ViewLayoutBlock legacy = [mLayoutRender.layoutBlock copy];
    CustomViewMeasure constrained = [mLayoutRender.measureBlock copy];
    CustomContentMeasure measure;
    if (constrained) measure = [info, constrained](const CustomContentMeasureContext& context) {
        double width = 0.0, height = 0.0, depth = 0.0;
        MarklineCustomViewMeasureContext *input = [[MarklineCustomViewMeasureContext alloc]
            initWithMinimumSize:CGSizeMake(context.constraints.minWidth, context.constraints.minHeight)
            maximumSize:CGSizeMake(context.constraints.maxWidth, context.constraints.maxHeight)
            fontName:MLValueBridge::string(context.fontName) fontSize:context.fontSize
            fontStyle:static_cast<MarklineFontStyle>(context.fontStyle)];
        constrained(info, input, &width, &height, &depth);
        return ResourceSize{width, height, depth};
    };
    ResourceSize initialSize;
    if (!constrained) {
        legacy(info, &initialSize.width, &initialSize.height, &initialSize.depth);
        initialSize = initialSize.normalized();
    }
    auto view = std::make_shared<View_iOS>(initialSize.width, initialSize.height, initialSize.depth, mLayoutRender.renderBlock, info);
    auto element = std::make_shared<CustomSpecNode>(mName, attributes, std::move(view), std::move(measure));
    return bindSpecNode(element);
}

bool CustomSyntaxNode_iOS::isCustomInline() const {
    return (mLayoutRender.layoutBlock || mLayoutRender.measureBlock) && mLayoutRender.renderBlock;
}

} // namespace md
