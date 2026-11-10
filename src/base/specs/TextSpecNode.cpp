//
//  TextSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextSpecNode.h"
#include "LeafRenderNode.h"
#include <utility>

namespace md {

TextSpecNode::TextSpecNode(std::string str, int style) : str(std::move(str)), style(style) {
}

std::unique_ptr<RenderNode> TextSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<LeafRenderNode> text = std::make_unique<LeafRenderNode>(IntrinsicSize{}, RenderNodeKind::Text, renderMetadata(overrides));
    text->setText(str);
    if (style != -1) text->addFontStyle(style);
    return text;
}

}
