#pragma once

#include "SpecNode.h"
#include <cstdint>
#include <memory>


namespace md { class SpecNode; }

namespace md {

class StrikethroughSpecNode : public SpecNode {
    
private:
    std::shared_ptr<SpecNode> at;
    
public:
    StrikethroughSpecNode(const std::shared_ptr<SpecNode>& at);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}
