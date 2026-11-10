//
//  QuoteSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 24/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef QuoteSpecNode_H
#define QuoteSpecNode_H

#include "SpecNode.h"
#include <memory>
#include <vector>


namespace md {
class QuoteSpecNode : public SpecNode {
public:
    QuoteSpecNode(const std::vector<std::shared_ptr<SpecNode>>& elements);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    std::vector<std::shared_ptr<SpecNode>> elements;
};
}

#endif /* QuoteSpecNode_H */
