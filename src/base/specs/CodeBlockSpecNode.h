//
//  CodeBlockSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SpecNode.h"

#include <memory>
#include <string>

namespace md {

class CodeBlockSpecNode final : public SpecNode {
public:
    CodeBlockSpecNode(std::string source, std::string language, int sourceOffset = -1, std::vector<SourceRange> textSourceRanges = {});

    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;

private:
    std::string source_;
    std::string language_;
    int sourceOffset_ = -1;
    std::vector<SourceRange> textSourceRanges_;
};

} // namespace md
