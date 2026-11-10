//
//  ExtensionSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "SyntaxNode.h"

namespace md {
// Formal AST representation for syntax that is parsed but not laid out yet.
class ExtensionSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ExtensionSyntaxNode>(*this);
    }
public:
    ExtensionSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}) : SyntaxNode(name, attributes) {}

    NodeCode getNodeCode() override { return NodeCode::Extension; }
};

}
