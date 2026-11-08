#pragma once

#include "SpecNode.h"
#include <memory>


namespace md { class SpecNode; }



namespace md {

class BoldSpecNode : public SpecNode {
    
private:
    std::shared_ptr<SpecNode> base;
    
public:
    BoldSpecNode(const std::shared_ptr<SpecNode>& base);
    
	std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}
