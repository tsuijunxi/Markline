//
//  ItalicSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ItalicSpecNode.h"
#include "Font.h"
#include "RenderNode.h"

namespace md {
	ItalicSpecNode::ItalicSpecNode(const std::shared_ptr<SpecNode>& base) {
		this->base = base;
	}

	std::unique_ptr<RenderNode> ItalicSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
		std::unique_ptr<RenderNode> object = base ? base->buildRenderNode(renderMetadata(overrides)) : nullptr;
		if (!object) return nullptr;
#if defined(DEBUG) && DEBUG
			const std::string style = object->styleToken();
			object->setStyleToken(style.empty() ? "text.italic" : style + ".italic");
#endif
			object->addFontStyle(Font::ITALIC);
		return object;
	}
}
