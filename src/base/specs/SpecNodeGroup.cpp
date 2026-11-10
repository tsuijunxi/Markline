//
//  SpecNodeGroup.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//



#include "SpecNodeGroup.h"
#include "InlineRenderNode.h"
#include "EmptySpecNode.h"
#include <memory>

namespace md {

SpecNodeGroup::SpecNodeGroup() {
    this->elements = std::vector<std::shared_ptr<SpecNode>>();
}

SpecNodeGroup::SpecNodeGroup(const std::shared_ptr<SpecNode>& el) {
    if (el != nullptr) {
        if (const auto row = std::dynamic_pointer_cast<SpecNodeGroup>(el)) {
            this->elements = row->elements;
        } else {
            this->elements.push_back(el);
        }
    }
}

SpecNodeGroup::SpecNodeGroup(const std::vector<std::shared_ptr<SpecNode>>& children) {
    add(children);
}

void SpecNodeGroup::add(const std::vector<std::shared_ptr<SpecNode>>& children) {
    for (const std::shared_ptr<SpecNode>& child : children) {
        if (child != nullptr) {
            elements.push_back(child);
        }
    }
}


void SpecNodeGroup::add(const std::shared_ptr<SpecNode>& element) {
    if (!element) return;
    elements.push_back(element);
}



std::shared_ptr<SpecNode> SpecNodeGroup::simplify() {
    int s = (int)elements.size();
    if (s == 0) {
        return EmptySpecNode::get();
    } else if (s == 1) {
        return elements[0];
    }
    return shared_from_this();
}

const std::vector<std::shared_ptr<SpecNode>>& SpecNodeGroup::getElements() const {
    return elements;
}

std::unique_ptr<RenderNode> SpecNodeGroup::buildRenderNode(const RenderNodeMetadata& overrides) const {
    std::unique_ptr<InlineRenderNode> row = std::make_unique<InlineRenderNode>(renderMetadata(overrides));
    for (const auto& element : elements) {
        if (!element) continue;
        std::unique_ptr<RenderNode> child = element->buildRenderNode();
        if (child) row->appendChild(std::move(child));
    }
    return row;
}
}
