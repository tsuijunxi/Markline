//
//  HxxSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef HxxSyntaxNode_H
#define HxxSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class HxxSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<HxxSyntaxNode>(*this);
    }
public:
    HxxSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    
    virtual SyntaxNodeType getNodeType() override;
};

}
#endif /* HxxSyntaxNode_H */
