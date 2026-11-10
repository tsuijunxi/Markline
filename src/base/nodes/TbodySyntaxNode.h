//
//  TbodySyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TbodySyntaxNode_H
#define TbodySyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class TbodySyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<TbodySyntaxNode>(*this);
    }
public:
    TbodySyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}
};

}
#endif /* TbodySyntaxNode_H */
