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
    if (!mLayoutRender.layoutBlock || !mLayoutRender.renderBlock) return SyntaxNode::buildSpecNode();
    std::string content = "";
    for (auto& node : mChildren) {
        content += node->getRawContent();
    }
    auto attributes = mAttributes;
    attributes["content"] = content;
    
    NSDictionary *info = MLValueBridge::dictionary(attributes);
    double width = 0.0, height = 0.0, depth = 0.0;
    mLayoutRender.layoutBlock(info, &width, &height, &depth);
    const ResourceSize size = ResourceSize{width, height, depth}.normalized();
    auto view = std::make_shared<View_iOS>(size.width, size.height, size.depth, mLayoutRender.renderBlock, info);
    auto element = std::make_shared<CustomSpecNode>(mName, attributes, std::move(view));
    return bindSpecNode(element);
}

bool CustomSyntaxNode_iOS::isCustomInline() const {
    return mLayoutRender.layoutBlock && mLayoutRender.renderBlock;
}

} // namespace md
