//
//  SyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 17/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SyntaxNode.h"
#include "SpecNodeGroup.h"
#include "LineBreakSpecNode.h"
#include "SyntaxNodeCode.h"

#include <algorithm>
#include <utility>

namespace md {
SyntaxNode::SyntaxNode(const std::string& name, const std::map<std::string, std::string>& attributes) : mName(name), mAttributes(attributes) {
    mBorthOrder = -1;
}

SyntaxNodeType SyntaxNode::getNodeType() {
    return SyntaxNodeType::SyntaxNodeTypeInline;
}

void SyntaxNode::addChild(const std::shared_ptr<SyntaxNode>& child) {
    if (!child) return;
    mChildren.push_back(child);
    child->setBorthOrder((int)mChildren.size() - 1);
    child->setParent(shared_from_this());
}

void SyntaxNode::replaceChildren(std::vector<std::shared_ptr<SyntaxNode>> children) {
    mChildren.clear();
    mChildren.reserve(children.size());
    for (auto& child : children) addChild(child);
}

std::shared_ptr<SpecNode> SyntaxNode::buildSpecNode() {
    std::vector<std::shared_ptr<SpecNode>> elements;
    for(auto& node : mChildren) {
        if (!node) continue;
        std::shared_ptr<SpecNode> element = node->buildSpecNode();
        if (!element) continue;
        if (node->getNodeType() == SyntaxNodeType::SyntaxNodeTypeBlock) elements.push_back(LineBreakSpecNode::get());
        const auto rowElement = std::dynamic_pointer_cast<SpecNodeGroup>(element);
        if (rowElement && !rowElement->interaction.active()) {
            const auto& rowChildren = rowElement->getElements();
            elements.insert(elements.end(), rowChildren.begin(), rowChildren.end());
        } else {
            elements.push_back(element);
        }
        if (node->getNodeType() == SyntaxNodeType::SyntaxNodeTypeBlock) elements.push_back(LineBreakSpecNode::get());
    }
    std::shared_ptr<SpecNodeGroup> rowElement = std::make_shared<SpecNodeGroup>(elements);
    // Collapsing a wrapper must not replace its child's identity or source range.
    return elements.size() == 1 ? elements.front() : bindSpecNode(rowElement->simplify());
}

std::shared_ptr<SpecNode> SyntaxNode::bindSpecNode(std::shared_ptr<SpecNode> element) const {
    if (!element) return {};
    if (mSourceRange.isValid()) element->sourceRange = mSourceRange;
    if (!stableNodeId_.empty()) element->stableNodeId = stableNodeId_;
    return element;
}

std::string SyntaxNode::getRawContent() {
    std::string result;
    for(auto& node : mChildren) {
        if (node) result += node->getRawContent();
    }
    return result;
}

std::string& SyntaxNode::getName() {
    return mName;
}

void SyntaxNode::setName(const std::string& name) {
    mName = name;
}

void SyntaxNode::setParent(const std::shared_ptr<SyntaxNode>& parent) {
    mParent = parent;
}

std::weak_ptr<SyntaxNode>& SyntaxNode::getParent() {
    return mParent;
}

void SyntaxNode::setSourceRange(const SourceRange& sourceRange) {
    mSourceRange = sourceRange;
}

SourceRange SyntaxNode::getSourceRange() const {
    return mSourceRange;
}

void SyntaxNode::setStableNodeId(std::string stableNodeId) {
    stableNodeId_ = std::move(stableNodeId);
}

const std::string& SyntaxNode::stableNodeId() const {
    return stableNodeId_;
}

void SyntaxNode::finalizeSubtreeIdentity(const std::string& path, size_t stableChildPrefix) {
    SourceRange aggregate = mSourceRange;
    for (size_t index = 0; index < mChildren.size(); ++index) {
        const std::shared_ptr<SyntaxNode>& child = mChildren[index];
        if (!child) continue;
        child->setParent(shared_from_this());
        if (index >= stableChildPrefix) child->finalizeSubtreeIdentity(path + "." + std::to_string(index));
        const SourceRange childRange = child->getSourceRange();
        if (!childRange.isValid() || isCustomContainer()) continue;
        if (!aggregate.isValid()) aggregate = childRange;
        else {
            aggregate.start = std::min(aggregate.start, childRange.start);
            aggregate.end = std::max(aggregate.end, childRange.end);
        }
    }
    mSourceRange = aggregate;
    const auto explicitId = mAttributes.find("stableId");
    if (explicitId != mAttributes.end() && !explicitId->second.empty()) {
        stableNodeId_ = explicitId->second;
        return;
    }
    stableNodeId_.clear();
    stableNodeId_.reserve(path.size() + 48);
    stableNodeId_.append("ast/").append(path).append("/").append(std::to_string(static_cast<int>(getNodeCode())));
    stableNodeId_.append("/").append(std::to_string(mSourceRange.start)).append(":").append(std::to_string(mSourceRange.end));
}

void SyntaxNode::shiftSourceRanges(int offset) {
    if (offset == 0) return;
    if (mSourceRange.isValid()) {
        mSourceRange.start += offset;
        mSourceRange.end += offset;
    }
    if (isCustomContainer()) return;
    for (const auto& child : mChildren) if (child) child->shiftSourceRanges(offset);
}

size_t SyntaxNode::subtreeNodeCount() const {
    size_t count = 1;
    for (const auto& child : mChildren) if (child) count += child->subtreeNodeCount();
    return count;
}

void SyntaxNode::setBorthOrder(int borthOrder) {
    mBorthOrder = borthOrder;
}

int SyntaxNode::getBorthOrder() {
    return mBorthOrder;
}

NodeCode SyntaxNode::getNodeCode() {
    return NodeCode::Base;
}

}
