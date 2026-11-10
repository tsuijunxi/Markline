//
//  UnderlineSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UnderlineSpecNode.h"
#include "TextDecorationRenderNode.h"

namespace md {

	UnderlineSpecNode::UnderlineSpecNode(const std::shared_ptr<SpecNode>& f) : base(f) {}

	std::unique_ptr<RenderNode> UnderlineSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
		if (!base) return std::unique_ptr<RenderNode>();
		auto object = std::make_unique<TextDecorationRenderNode>(base->buildRenderNode(), TextDecoration::Underline, renderMetadata(overrides));
		return object;
    }
}
