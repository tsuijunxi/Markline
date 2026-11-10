//
//  ItalicSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ItalicSyntaxNode_H
#define ItalicSyntaxNode_H

#include "SyntaxNode.h"

namespace md {
class ItalicSyntaxNode : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ItalicSyntaxNode>(*this);
    }
public:
    ItalicSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}) : SyntaxNode(name, attributes) {}
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    NodeCode getNodeCode() override;
};

}
#endif /* ItalicSyntaxNode_H */
