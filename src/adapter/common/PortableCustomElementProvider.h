#pragma once

#include <vector>

#include "CustomElementRegistry.h"
#include "View.h"
#include "markline_custom_element.h"

namespace md {

struct PortableCustomElementDefinition {
    CustomElementKey key;
    CustomElementStructure structure = CustomElementStructure::Inline;
    std::shared_ptr<const CustomElementProvider> provider;
};
using PortableCustomElementDefinitions = std::shared_ptr<const std::vector<PortableCustomElementDefinition>>;

bool validPortableCustomElements(const MarklineCustomElementDefinition* definitions, size_t count);
PortableCustomElementDefinitions copyPortableCustomElements(const MarklineCustomElementDefinition* definitions,
                                                            size_t count);

class RenderDocumentBuilder;
void configurePortableCustomElements(RenderDocumentBuilder& builder, PortableCustomElementDefinitions elements = {});

class PortableCustomElementLease;

/// Immutable metadata for a factory that remains in Flutter/ArkUI. The lease
/// releases its product token only after native publications no longer need it.
class PortablePreparedElementView final : public View {
   public:
    PortablePreparedElementView(CustomElementRequest request, ResourceSize size, FrameRect markdownRect,
                                CustomElementStatus status, uint64_t token, uint64_t revision,
                                std::shared_ptr<const PortableCustomElementLease> lease);

    const CustomElementRequest request;
    const ResourceSize size;
    const FrameRect markdownRect;
    const CustomElementStatus status;
    const uint64_t token, revision;

    void* getNativeView() override {
        return nullptr;
    }
    void setX(double) override {}
    void setY(double) override {}
    void setSize(double, double, double) override {}
    double getWidth() override {
        return size.width;
    }
    double getHeight() override {
        return size.height;
    }
    double getDepth() override {
        return size.depth;
    }
    void setForegroundColor(const std::shared_ptr<Color>&) override {}
    void setBackgroundColor(const std::shared_ptr<Color>&) override {}

   private:
    const std::shared_ptr<const PortableCustomElementLease> lease_;
};

}  // namespace md
