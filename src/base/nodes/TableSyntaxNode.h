//
//  TableSyntaxNode.h
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TableSyntaxNode_H
#define TableSyntaxNode_H

#include "SyntaxNode.h"

namespace md { class SpecNode; class RenderNode; }

namespace md {
class TableSyntaxNode : public SyntaxNode {
protected:
    std::shared_ptr<SyntaxNode> cloneShallow() const override {
        return std::make_shared<TableSyntaxNode>(*this);
    }
public:
    TableSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes = {}) : SyntaxNode(name, attributes) {}

    virtual std::shared_ptr<SpecNode> buildSpecNode() override;
    // Private parse baselines and layout use the same whitelist. References,
    // host elements and unknown extension nodes always pass through the builder.
    static bool canShareRow(const SyntaxNode& row, const SyntaxNode& prior);
    std::shared_ptr<SpecNode> buildWithPrevious(const TableSyntaxNode& prior, std::shared_ptr<const RenderNode> rendered);
private:
    std::shared_ptr<SpecNode> buildTable(const TableSyntaxNode* prior, std::shared_ptr<const RenderNode> rendered);
    
};

}
#endif /* TableSyntaxNode_H */
