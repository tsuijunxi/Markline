//
//  DocumentSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"
#include "BlockRenderNode.h"

#include <utility>
#include <vector>

namespace md {

class DocumentSpecNode final : public SpecNode {
public:
    explicit DocumentSpecNode(std::vector<std::shared_ptr<SpecNode>> children) : children_(std::move(children)) {}

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override {
        auto document = std::make_unique<BlockRenderNode>(RenderNodeKind::Document, renderMetadata(overrides));
        for (const auto& child : children_) {
            if (!child) continue;
            std::unique_ptr<RenderNode> block = child->buildRenderNode();
            if (block) document->appendChild(std::move(block));
        }
        return document;
    }

private:
    std::vector<std::shared_ptr<SpecNode>> children_;
};

} // namespace md
