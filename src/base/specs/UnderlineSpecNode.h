//
//  UnderlineSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include <memory>


namespace md {

class UnderlineSpecNode : public SpecNode {
private:
    const std::shared_ptr<SpecNode> base;
    
public:
    UnderlineSpecNode(const std::shared_ptr<SpecNode>& f);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}
