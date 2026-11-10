//
//  BrSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef BrSyntaxNode_H
#define BrSyntaxNode_H

#include "SyntaxNode.h"

namespace md {
class BrSyntaxNode : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<BrSyntaxNode>(*this);
    }
public:
    BrSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}) : SyntaxNode(name, attributes) {}
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    virtual SyntaxNodeType getNodeType() override;
    std::string getRawContent() override;
};

}
#endif /* BrSyntaxNode_H */
