//
//  EventPath.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace md {

class EventPath final {
public:
    EventPath() = default;
    explicit EventPath(std::vector<int> nodeIdentifiers) : nodeIdentifiers_(std::move(nodeIdentifiers)) {}

    const std::vector<int>& nodeIdentifiers() const { return nodeIdentifiers_; }
    bool empty() const { return nodeIdentifiers_.empty(); }
    size_t size() const { return nodeIdentifiers_.size(); }
    bool contains(int nodeIdentifier) const { return std::find(nodeIdentifiers_.begin(), nodeIdentifiers_.end(), nodeIdentifier) != nodeIdentifiers_.end(); }

private:
    std::vector<int> nodeIdentifiers_;
};

} // namespace md
