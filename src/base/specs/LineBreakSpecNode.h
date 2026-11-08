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
