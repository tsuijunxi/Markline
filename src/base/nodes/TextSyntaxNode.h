//
//  TextSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TextSyntaxNode_H
#define TextSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class TextSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<TextSyntaxNode>(*this);
    }
public:
    TextSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes) : SyntaxNode(name, attributes) {}
    
    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
   
    std::string getRawContent() override;
    

    
    NodeCode getNodeCode() override;
};

}
#endif /* TextSyntaxNode_H */
