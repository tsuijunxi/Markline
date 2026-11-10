//
//  InlineCodeSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"

#include <memory>

namespace md {

class InlineCodeSpecNode final : public SpecNode {
public:
    explicit InlineCodeSpecNode(std::shared_ptr<SpecNode> content);

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;

private:
    std::shared_ptr<SpecNode> content_;
};

} // namespace md
