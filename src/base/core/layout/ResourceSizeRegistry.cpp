//
//  ResourceSizeRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ResourceSizeRegistry.h"

#include <cmath>

namespace md {

ResourceSizeRegistry::ResourceSizeRegistry(size_t maxEntries, size_t maxResourceIdBytes)
    : maxEntries_(maxEntries), maxResourceIdBytes_(maxResourceIdBytes) {}

ResourceSizeRegistry& ResourceSizeRegistry::shared() {
    static ResourceSizeRegistry registry;
    return registry;
}

bool ResourceSizeRegistry::publish(const std::string& resourceId, ResourceSize intrinsicSize) {
    intrinsicSize = intrinsicSize.normalized();
    if (resourceId.empty() || intrinsicSize.width <= 0.0 || intrinsicSize.height <= 0.0
        || maxEntries_ == 0 || resourceId.size() > maxResourceIdBytes_) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sizes_.find(resourceId);
    if (found != sizes_.end()) {
        recency_.splice(recency_.begin(), recency_, found->second.recency);
        if (std::abs(found->second.size.width - intrinsicSize.width) <= 0.5
            && std::abs(found->second.size.height - intrinsicSize.height) <= 0.5
            && std::abs(found->second.size.depth - intrinsicSize.depth) <= 0.5) return false;
        found->second.size = intrinsicSize;
    } else {
        while (sizes_.size() >= maxEntries_ || resourceIdBytes_ > maxResourceIdBytes_ - resourceId.size()) {
            const auto& victim = recency_.back();
            resourceIdBytes_ -= victim.size();
            sizes_.erase(victim);
            recency_.pop_back();
        }
        recency_.push_front(resourceId);
        sizes_.emplace(resourceId, Entry{intrinsicSize, recency_.begin()});
        resourceIdBytes_ += resourceId.size();
    }
    ++generation_;
    return true;
}

ResourceSize ResourceSizeRegistry::intrinsicSize(const std::string& resourceId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sizes_.find(resourceId);
    if (found == sizes_.end()) return {};
    recency_.splice(recency_.begin(), recency_, found->second.recency);
    return found->second.size;
}

uint64_t ResourceSizeRegistry::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

void ResourceSizeRegistry::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sizes_.empty()) return;
    sizes_.clear();
    recency_.clear();
    resourceIdBytes_ = 0;
    ++generation_;
}

} // namespace md
