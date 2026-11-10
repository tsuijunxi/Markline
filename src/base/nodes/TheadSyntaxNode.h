//
//  TheadSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TheadSyntaxNode_H
#define TheadSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class TheadSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<TheadSyntaxNode>(*this);
    }
public:
    TheadSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}

};

}
#endif /* TheadSyntaxNode_H */
