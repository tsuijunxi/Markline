//
//  PortableCustomView.cpp
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PortableCustomView.h"
#include "CustomSpecNode.h"

namespace md {
std::shared_ptr<SpecNode> PortableCustomViewSyntax::buildSpecNode() {
    auto attributes = mAttributes;
    std::string content;
    for (const auto& child : mChildren) if (child) content += child->getRawContent();
    if (!content.empty()) attributes["content"] = std::move(content);
    auto view = std::make_shared<PortableCustomView>(definition_, attributes);
    CustomContentMeasure measure;
    if (definition_.measure) {
        measure = [callback = definition_.measure, view](const CustomContentMeasureContext& context) {
            return callback(view->attributes, context);
        };
    }
    return bindSpecNode(std::make_shared<CustomSpecNode>(mName, attributes, std::move(view), std::move(measure)));
}
}
