//
//  LiSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "LiSyntaxNode.h"
#include "InlineContent.h"
#include "EmptySpecNode.h"
#include "SpecNode.h"
#include "SpecNodeGroup.h"
#include "ListItemSpecNode.h"
#include "UlSyntaxNode.h"
#include "OlSyntaxNode.h"
#include "SyntaxNodeCode.h"

#include <algorithm>

namespace md {

namespace {

int integerAttribute(const std::map<std::string, std::string>& attributes, const std::string& name, int fallback) {
    const auto entry = attributes.find(name);
    if (entry == attributes.end()) return fallback;
    try {
        size_t consumed = 0;
        const int value = std::stoi(entry->second, &consumed);
        return consumed == entry->second.size() ? value : fallback;
    } catch (...) {
        return fallback;
    }
}

}

LiSyntaxNode::LiSyntaxNode(const std::string &name, const std::map<std::string, std::string> &attributes) : SyntaxNode(name, attributes) {
    isTask = integerAttribute(attributes, "is_task", 0) != 0;
    mark = attributes.find("mark") != attributes.end() ? attributes.at("mark") : "";
    if (isTask) {
        taskMarkRange.start = std::max(0, integerAttribute(attributes, "offset", 0));
        taskMarkRange.end = taskMarkRange.start + 1;
    }
}

void LiSyntaxNode::shiftSourceRanges(int offset) {
    SyntaxNode::shiftSourceRanges(offset);
    if (offset == 0 || !isTask || !taskMarkRange.isValid()) return;
    // Incremental tails must rebase the task target as well as the list body.
    taskMarkRange.start += offset;
    taskMarkRange.end += offset;
    mAttributes["offset"] = std::to_string(taskMarkRange.start);
}

std::shared_ptr<SpecNode> LiSyntaxNode::buildSpecNode() {
    return buildSpecNode(index, orderDelimiter);
}

std::shared_ptr<SpecNode> LiSyntaxNode::buildSpecNode(int listIndex, const std::string& delimiter) {
    std::vector<std::shared_ptr<SpecNode>> elements{};
    std::shared_ptr<SpecNodeGroup> ra = std::make_shared<SpecNodeGroup>();
    for (auto& child : mChildren) {
        if (!child) continue;
        if (SyntaxNodeClassifier::isUnorderedList(child)) {
            std::shared_ptr<UlSyntaxNode> ulNode = std::static_pointer_cast<UlSyntaxNode>(child);
            for (auto& node : ulNode->mChildren) {
                std::shared_ptr<LiSyntaxNode> liNode = std::dynamic_pointer_cast<LiSyntaxNode>(node);
                if (!liNode) continue;
                std::shared_ptr<SpecNode> element = liNode->buildSpecNode(-1, ".");
                elements.push_back(element);
            }
        } else if (SyntaxNodeClassifier::isOrderedList(child)) {
            std::shared_ptr<OlSyntaxNode> olNode = std::static_pointer_cast<OlSyntaxNode>(child);
            int nestedIndex = olNode->firstOrderIndex();
            for (auto& node : olNode->mChildren) {
                std::shared_ptr<LiSyntaxNode> liNode = std::dynamic_pointer_cast<LiSyntaxNode>(node);
                if (!liNode) continue;
                std::shared_ptr<SpecNode> element = liNode->buildSpecNode(nestedIndex++, olNode->orderDelimiter());
                elements.push_back(element);
            }
        } else {
            auto childElement = child->buildSpecNode();
            if (!childElement) continue;
            if (const auto row = std::dynamic_pointer_cast<SpecNodeGroup>(childElement)) {
                ra->add(row->getElements());
            } else {
                ra->add(childElement);
            }
        }
    }
    
    std::shared_ptr<ListItemSpecNode> liElement = std::make_shared<ListItemSpecNode>(ra, listIndex, delimiter, isTask, mark, taskMarkRange, stableNodeId(), elements, buildDirectInlineItems(*this));
    return bindSpecNode(liElement);
}

SyntaxNodeType LiSyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeBlock;
}

}
