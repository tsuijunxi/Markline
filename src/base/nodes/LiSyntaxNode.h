//
//  LiSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef LiSyntaxNode_H
#define LiSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; }

namespace md {
class LiSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<LiSyntaxNode>(*this);
    }
public:
    LiSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes);

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    std::shared_ptr<SpecNode> buildSpecNode(int listIndex, const std::string& delimiter);

    virtual SyntaxNodeType getNodeType() override;
    void shiftSourceRanges(int offset) override;
    
    int index = -1;
    std::string orderDelimiter = ".";
    
    bool isTask;
    
    std::string mark;

    SourceRange taskMarkRange;
};

}
#endif /* LiSyntaxNode_H */
