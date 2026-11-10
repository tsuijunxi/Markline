//
//  HtmlTagSubSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 11/4/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HtmlTagSubSyntaxNode_H
#define HtmlTagSubSyntaxNode_H

#include "HtmlTagNodeAlias.h"

namespace md {
class HtmlTagSubSyntaxNode : public SyntaxNode  {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<HtmlTagSubSyntaxNode>(*this);
    }
public:
    HtmlTagSubSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes = {}) : SyntaxNode(name, attributes) {}
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
};

}
#endif /* HtmlTagSubSyntaxNode_H */
