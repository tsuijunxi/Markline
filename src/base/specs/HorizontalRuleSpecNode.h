//
//  HorizontalRuleSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HorizontalRuleSpecNode_H
#define HorizontalRuleSpecNode_H

#include "SpecNode.h"
#include <memory>
#include <vector>

namespace md { class SpecNode; }

namespace md {
class HorizontalRuleSpecNode : public SpecNode {
public:
    HorizontalRuleSpecNode() {}
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}

#endif /* HorizontalRuleSpecNode_H */
