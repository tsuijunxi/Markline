//
//  ParagraphSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/5/31.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ParagraphSpecNode.h"
#include "ParagraphRenderNode.h"

namespace md {

ParagraphSpecNode::ParagraphSpecNode(const std::shared_ptr<SpecNode>& base, bool haveParagraphSpace, std::vector<InlineItem> inlineItems)
    : base(base), haveParagraphSpace(haveParagraphSpace), inlineItems(std::move(inlineItems)) {}


std::unique_ptr<RenderNode> ParagraphSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    auto paragraph = std::make_unique<ParagraphRenderNode>(inlineItems, haveParagraphSpace, renderMetadata(overrides));
    if (base) {
        std::unique_ptr<RenderNode> content = base->buildRenderNode();
        if (content) paragraph->appendChild(std::move(content));
    }
    return paragraph;
}

} // namespace md
