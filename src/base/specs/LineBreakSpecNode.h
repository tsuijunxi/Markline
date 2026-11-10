//
//  LineBreakSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include <memory>


namespace md {

class LineBreakSpecNode : public SpecNode {
public:
    LineBreakSpecNode() = default;
    static std::shared_ptr<LineBreakSpecNode> get();
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
};
}
