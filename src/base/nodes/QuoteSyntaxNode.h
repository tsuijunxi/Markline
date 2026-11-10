//
//  QuoteSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef QuoteSyntaxNode_H
#define QuoteSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class QuoteSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<QuoteSyntaxNode>(*this);
    }
public:
    QuoteSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    virtual SyntaxNodeType getNodeType() override;
};

}
#endif /* QuoteSyntaxNode_H */
