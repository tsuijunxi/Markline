//
//  FenceCodeSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef FenceCodeSyntaxNode_H
#define FenceCodeSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class FenceCodeSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<FenceCodeSyntaxNode>(*this);
    }
public:
    FenceCodeSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    virtual std::string getRawContent() override;
};

}
#endif /* FenceCodeSyntaxNode_H */
