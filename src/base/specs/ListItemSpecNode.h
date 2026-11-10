//
//  ListItemSpecNode.h
//  Markline
//
//  Created by tsuijunxi on 27/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef ListItemSpecNode_H
#define ListItemSpecNode_H

#include "SpecNode.h"
#include "InlineItem.h"
#include <memory>
#include <vector>
#include <string>

namespace md { class SpecNode; }

namespace md {
class ListItemSpecNode : public SpecNode {
public:
    ListItemSpecNode(const std::shared_ptr<SpecNode>& base, int orderIndex, std::string orderDelimiter = ".", bool isTask = false, const std::string& mark = "", const SourceRange& taskMarkRange = SourceRange(), const std::string& interactionOwnerId = "", const std::vector<std::shared_ptr<SpecNode>>& subs = {}, std::vector<InlineItem> directInlineItems = {});
    
    std::unique_ptr<RenderNode> buildRenderNode(const RenderNodeMetadata& overrides = {}) const override;
    
private:
    static bool isBlockKind(RenderNodeKind kind);

    int orderIndex;
    std::string orderDelimiter;
    bool isTask;
    std::string mark;
    SourceRange taskMarkRange;
    std::string interactionOwnerId;
    std::shared_ptr<SpecNode> base;
    std::vector<std::shared_ptr<SpecNode>> subs;
    std::vector<InlineItem> directInlineItems;
};
}

#endif /* ListItemSpecNode_H */
