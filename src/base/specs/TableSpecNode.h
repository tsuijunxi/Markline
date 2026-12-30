//
//  TableSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 22/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef TableSpecNode_H
#define TableSpecNode_H

#include "SpecNode.h"
#include <memory>
#include <vector>
#include <utility>


using SpecNodeArray1D = std::vector<std::shared_ptr<md::SpecNode>>;
using SpecNodeArray2D = std::vector<std::vector<std::shared_ptr<md::SpecNode>>>;


namespace md {
class TableSpecNode : public SpecNode {
public:
    TableSpecNode(std::vector<Align> aligns, SpecNodeArray1D headCells, SpecNodeArray2D bodyCells);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    SpecNodeArray1D heads;
    SpecNodeArray2D cells;
    std::vector<Align> aligns;
    friend class TableSyntaxNode;
    void retainRows(std::shared_ptr<const RenderNode> previous, size_t count) {
        previous_ = std::move(previous);
        retainedRows_ = count;
    }
    std::shared_ptr<const RenderNode> previous_;
    size_t retainedRows_ = 0;
};
}

#endif /* TableSpecNode_H */
