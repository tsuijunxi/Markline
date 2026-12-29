//
//  PortablePaintList.h
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "markline.h"
#include "PortableFontCollection.h"
#include "RenderPlan.h"
#include "CustomElementRasterImage.h"
#include <map>
#include <memory>
#include <vector>

namespace md {

struct PortablePathCache {
    using Key = std::pair<std::string, uint32_t>; // immutable font fingerprint + glyph
    struct Entry {
        uint32_t slot;
        double x, y, width, height;
    };
    static constexpr size_t maxPaths = 4096;
    using Paths = std::map<Key, Entry>;
    // Map nodes are stable until this publication is released. Never keep
    // pointers into a prior publication, even when a layer is carried over.
    using Layer = std::vector<const Paths::value_type*>;
    Paths paths;
};

struct PortablePaintResource {
    uint32_t slot = 0, previousSlot = 0;
    std::vector<MarklinePathCommand> commands;
    std::shared_ptr<const std::vector<uint8_t>> png;
};

// Adapter output, not another rendering tree. The shared RenderPlanPainter
// remains the only interpreter of published paint commands.
struct PortablePaintList final {
    std::vector<MarklinePaintItem> items;
    std::vector<PortablePaintResource> resources;
    static std::unique_ptr<PortablePaintList> create(const std::shared_ptr<const RenderPlan>& plan,
        const std::shared_ptr<const PortableFontCollection>& fonts, uint32_t foreground, std::string* failure = nullptr,
        PortablePathCache* cache = nullptr, const PortablePathCache* previous = nullptr,
        PortablePathCache::Layer* layer = nullptr);
};

} // namespace md
