//
//  SpecNodeGroup.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include <vector>
#include <memory>

namespace md { class SpecNode; }
namespace md {

class SpecNodeGroup : public SpecNode, public std::enable_shared_from_this<SpecNodeGroup> {
protected:
    std::vector<std::shared_ptr<SpecNode>> elements;

public:
    SpecNodeGroup();
    SpecNodeGroup(const std::shared_ptr<SpecNode>& el);
    SpecNodeGroup(const std::vector<std::shared_ptr<SpecNode>>& children);

    void add(const std::vector<std::shared_ptr<SpecNode>>& children);
    void add(const std::shared_ptr<SpecNode>& element);

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;

    std::shared_ptr<SpecNode> simplify();

    const std::vector<std::shared_ptr<SpecNode>>& getElements() const;
};
}
