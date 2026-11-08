//
//  HorizontalRuleSpecNode.cpp
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//

#include "HorizontalRuleSpecNode.h"
#include "FactoryProvider.h"
#include "RuleRenderNode.h"

namespace md {


std::unique_ptr<RenderNode> HorizontalRuleSpecNode::buildRenderNode(const RenderNodeMetadata& overrides) const {
    return std::make_unique<RuleRenderNode>(1.0, 8.0, renderMetadata(overrides));
}

} // namespace md
