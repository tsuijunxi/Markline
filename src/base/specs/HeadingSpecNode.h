//
//  HeadingSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 2026/8/1.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HeadingSpecNode_h
#define HeadingSpecNode_h

#include "SpecNode.h"
#include <memory>
#include <vector>

namespace md { class SpecNode; }

namespace md {
class HeadingSpecNode : public SpecNode {
public:
    HeadingSpecNode(const std::shared_ptr<SpecNode>& base, int level);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    std::shared_ptr<SpecNode> base;
    int level = 0;
};
}

#endif /* HeadingSpecNode_h */
