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
