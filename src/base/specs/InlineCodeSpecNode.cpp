//
//  InlineCodeSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "InlineCodeSpecNode.h"

#include "InlineRenderNode.h"

#include <utility>

namespace md {

InlineCodeSpecNode::InlineCodeSpecNode(std::shared_ptr<SpecNode> content) : content_(std::move(content)) {}


std::unique_ptr<RenderNode> InlineCodeSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<RenderNode> object = content_ ? content_->buildRenderNode() : nullptr;
    if (!object) return {};
    std::unique_ptr<InlineRenderNode> code = std::make_unique<InlineRenderNode>(renderMetadata(overrides));
#if defined(DEBUG) && DEBUG
    code->setStyleToken("code.inline");
#endif
    code->setSemantic(RenderSemantic::InlineCode);
    code->appendChild(std::move(object));
    return code;
}

} // namespace md
