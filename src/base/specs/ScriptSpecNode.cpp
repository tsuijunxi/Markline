//
//  ScriptSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//



#include "ScriptSpecNode.h"
#include "ScriptRenderNode.h"

namespace md {
	ScriptSpecNode::ScriptSpecNode(const std::shared_ptr<SpecNode>& base, const std::shared_ptr<SpecNode>& sub, const std::shared_ptr<SpecNode>& sup) {
		this->base = base;
		subscript = sub;
		superscript = sup;
	}

	std::unique_ptr<RenderNode> ScriptSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
        auto baseParam = base ? base->buildRenderNode() : nullptr;
        auto subParam = subscript ? subscript->buildRenderNode() : nullptr;
        auto supParam = superscript ? superscript->buildRenderNode() : nullptr;
        auto script = std::make_unique<ScriptRenderNode>(std::move(baseParam), std::move(subParam), std::move(supParam), renderMetadata(overrides));
		return script;
	}
}
