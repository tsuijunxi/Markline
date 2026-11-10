//
//  ListSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ListSpecNode_H
#define ListSpecNode_H


#include "SpecNode.h"
#include <memory>
#include <vector>

namespace md { class SpecNode; }

namespace md {
class ListSpecNode : public SpecNode {
    
private:
    std::vector<std::shared_ptr<SpecNode>> elements;
    
public:
    ListSpecNode(const std::vector<std::shared_ptr<SpecNode>>& elements);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}

#endif /* ListSpecNode_H */
