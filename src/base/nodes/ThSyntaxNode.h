//
//  ThSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ThSyntaxNode_H
#define ThSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class ThSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<ThSyntaxNode>(*this);
    }
public:
    ThSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {});
    explicit ThSyntaxNode(Align alignment) : SyntaxNode("th"), align(alignment) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    Align align;
};

}
#endif /* ThSyntaxNode_H */
