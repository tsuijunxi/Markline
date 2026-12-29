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
// Transfers an already snapshotted native font buffer into the engine. No
// borrowed Dart/ArkTS memory enters the collection; null denotes invalid fonts.
MarklineEngine* portableEngineFromFonts(std::vector<HarfBuzzFontBlob> fonts);
// Playback preparation is a per-stream opt-in, independent of scheduling.
MarklineStatus portableCreateStream(const MarklineEngine* engine, const MarklineOptions* options,
    const MarklineLayoutStyle* style, bool preparesPlayback, MarklineStream** stream);
bool sameBlock(const MarklineBlockView& a, const MarklineBlockView& b);
bool reusablePlan(const MarklineDocument* current, const MarklineDocument* previous, int32_t index, bool pinned);
PortableRenderPublication portableRenderPublication(const MarklineDocument* document,
    int32_t blockIndex, bool pinned, int32_t layer);
}
