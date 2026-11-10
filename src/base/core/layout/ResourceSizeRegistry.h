//
//  ResourceSizeRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ResourceSizing.h"

#include <cstdint>
#include <list>
#include <mutex>
#include <string>
#include <unordered_map>

namespace md {

class ResourceSizeRegistry final {
public:
    // Bound both entry overhead and resource IDs (which can contain inline data).
    explicit ResourceSizeRegistry(size_t maxEntries = 1024, size_t maxResourceIdBytes = 1024 * 1024);
    static ResourceSizeRegistry& shared();

    bool publish(const std::string& resourceId, ResourceSize intrinsicSize);
    ResourceSize intrinsicSize(const std::string& resourceId) const;
    uint64_t generation() const;
    void clear();

private:
    struct Entry {
        ResourceSize size;
        std::list<std::string>::iterator recency;
    };

    mutable std::mutex mutex_;
    mutable std::list<std::string> recency_;
    std::unordered_map<std::string, Entry> sizes_;
    const size_t maxEntries_;
    const size_t maxResourceIdBytes_;
    size_t resourceIdBytes_ = 0;
    uint64_t generation_ = 0;
};

} // namespace md
