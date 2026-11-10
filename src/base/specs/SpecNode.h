//
//  SpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <memory>
#include <cassert>
#include "InteractionSpec.h"
#include "RenderNode.h"

namespace md {

    class SpecNode {
    public:
        virtual ~SpecNode() = default;

        // SpecNodes build semantic RenderNodes; measurement happens afterwards.
        // Overrides belong to same-node decorators, not to ordinary parent/child inheritance.
        virtual std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const;

        InteractionSpec interaction;
        SourceRange sourceRange;
        std::string stableNodeId;

    protected:
        RenderNodeMetadata renderMetadata(const RenderNodeMetadata& overrides) const;

    };
}
