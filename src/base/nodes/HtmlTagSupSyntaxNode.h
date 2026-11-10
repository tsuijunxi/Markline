//
//  HtmlTagSupSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 11/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HtmlTagSupSyntaxNode_H
#define HtmlTagSupSyntaxNode_H

#include "HtmlTagNodeAlias.h"

namespace md {
class HtmlTagSupSyntaxNode : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<HtmlTagSupSyntaxNode>(*this);
    }
public:
    HtmlTagSupSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}) : SyntaxNode(name, attributes) {}
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
};

}
#endif /* HtmlTagSupSyntaxNode_H */
