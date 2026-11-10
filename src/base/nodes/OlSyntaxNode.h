//
//  OlSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef OlSyntaxNode_H
#define OlSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class OlSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<OlSyntaxNode>(*this);
    }
public:
    OlSyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes);

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;

    virtual SyntaxNodeType getNodeType() override;
    
    NodeCode getNodeCode() override;

    int firstOrderIndex() const { return firstOrderIndex_; }
    const std::string& orderDelimiter() const { return orderDelimiter_; }

private:
    int firstOrderIndex_ = 1;
    std::string orderDelimiter_ = ".";
};

}
#endif /* OlSyntaxNode_H */
