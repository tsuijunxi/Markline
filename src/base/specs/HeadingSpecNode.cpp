//
//  HeadingSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/8/1.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HeadingSpecNode.h"
#include "RenderNode.h"
#include <string>

namespace md {

HeadingSpecNode::HeadingSpecNode(const std::shared_ptr<SpecNode>& base, int level) : base(base), level(level) {}


std::unique_ptr<RenderNode> HeadingSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<RenderNode> content = base ? base->buildRenderNode(level >= 1 && level <= 6 ? renderMetadata(overrides) : overrides) : std::unique_ptr<RenderNode>();
    if (!content || level < 1 || level > 6) return content;

#if defined(DEBUG) && DEBUG
    const std::string headingStyle = "heading.h" + std::to_string(level);
    const std::string contentStyle = content->styleToken();
    content->setStyleToken(contentStyle.empty() ? headingStyle : headingStyle + "." + contentStyle);
#endif
    content->setHeadingLevel(level);
    return content;
}

} // namespace md
