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


using SpecNodeArray1D = std::vector<std::shared_ptr<md::SpecNode>>;
using SpecNodeArray2D = std::vector<std::vector<std::shared_ptr<md::SpecNode>>>;


namespace md {
class TableSpecNode : public SpecNode {
public:
    TableSpecNode(const std::vector<Align>& aligns, const SpecNodeArray1D& headCells, const SpecNodeArray2D& bodyCells);
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    SpecNodeArray1D heads;
    SpecNodeArray2D cells;
    std::vector<Align> aligns;
    double maxWidth;
};
}

#endif /* TableSpecNode_H */
