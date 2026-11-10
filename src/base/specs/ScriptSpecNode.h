//
//  ScriptSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include <memory>


namespace md { class SpecNode;}
namespace md {

class ScriptSpecNode : public SpecNode {
    
    // base element
private:
    std::shared_ptr<SpecNode> base;
    std::shared_ptr<SpecNode> subscript;
    std::shared_ptr<SpecNode> superscript;

public:
    ScriptSpecNode(const std::shared_ptr<SpecNode>& base, const std::shared_ptr<SpecNode>& sub, const std::shared_ptr<SpecNode>& sup);

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}
