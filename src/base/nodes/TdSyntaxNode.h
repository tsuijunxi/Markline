//
//  TdSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TdSyntaxNode_H
#define TdSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class TdSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<TdSyntaxNode>(*this);
    }
public:
    TdSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}

};

}
#endif /* TdSyntaxNode_H */
