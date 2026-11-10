//
//  ULineSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ULineSyntaxNode_H
#define ULineSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class ULineSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ULineSyntaxNode>(*this);
    }
public:
    ULineSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    NodeCode getNodeCode() override;
};

}
#endif /* ULineSyntaxNode_H */
