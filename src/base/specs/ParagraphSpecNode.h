//
//  ParagraphSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 2023/5/31.
//

#ifndef ParagraphSpecNode_H
#define ParagraphSpecNode_H

#include "SpecNode.h"
#include "InlineItem.h"
#include <memory>
#include <vector>

namespace md { class SpecNode; }

namespace md {
class ParagraphSpecNode : public SpecNode {
public:
    ParagraphSpecNode(const std::shared_ptr<SpecNode>& base, bool haveParagraphSpace, std::vector<InlineItem> inlineItems = {});
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    std::shared_ptr<SpecNode> base;
    bool haveParagraphSpace;
    std::vector<InlineItem> inlineItems;
};
}


#endif /* ParagraphSpecNode_H */
