//
//  UlSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef UlSyntaxNode_H
#define UlSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class UlSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<UlSyntaxNode>(*this);
    }
public:
    UlSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {}

    virtual SyntaxNodeType getNodeType() override;
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;

    virtual std::string getRawContent() override;
    
    NodeCode getNodeCode() override;
};

}
#endif /* UlSyntaxNode_H */
