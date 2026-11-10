//
//  ParagraphSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ParagraphSyntaxNode_H
#define ParagraphSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class ParagraphSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ParagraphSyntaxNode>(*this);
    }
public:
    ParagraphSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {}
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    virtual SyntaxNodeType getNodeType() override;
};

}
#endif /* ParagraphSyntaxNode_H */
