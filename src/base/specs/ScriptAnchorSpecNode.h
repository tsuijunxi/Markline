#pragma once

#include "SpecNode.h"
#include <memory>


namespace md {
class ScriptAnchorSpecNode : public SpecNode {
    
public:
    ScriptAnchorSpecNode();
    
public:
    static std::shared_ptr<ScriptAnchorSpecNode> get();
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
};

}