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
#include <memory>
#include <vector>

namespace md {

struct PortablePaintResource {
    std::vector<MarklinePathCommand> commands;
    std::shared_ptr<const std::vector<uint8_t>> png;
};

// Adapter output, not another rendering tree. The shared RenderPlanPainter
// remains the only interpreter of published paint commands.
struct PortablePaintList final {
    std::vector<MarklinePaintItem> items;
    std::vector<PortablePaintResource> resources;
    static std::unique_ptr<PortablePaintList> create(const std::shared_ptr<const RenderPlan>& plan,
        const std::shared_ptr<const PortableFontCollection>& fonts, uint32_t foreground, std::string* failure = nullptr);
};

} // namespace md
