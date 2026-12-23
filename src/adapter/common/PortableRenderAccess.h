// Private C++ access for platform backends linked with the portable runtime.
// Not part of markline.h or the exported C ABI.
#pragma once
#include "markline.h"
#include "RenderPlan.h"
#include "PortableFontCollection.h"
#include <memory>
namespace md {
struct PortableRenderPublication {
    std::shared_ptr<const RenderPlan> plan;
    std::shared_ptr<const PortableFontCollection> fonts;
};
PortableRenderPublication portableRenderPublication(const MarklineDocument* document,
    int32_t blockIndex, bool pinned, int32_t layer);
}
