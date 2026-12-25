#pragma once

#include "ResourceSizing.h"
#include "View.h"

namespace md {

/// Portable hosts load image resources from published image metadata. This
/// marker keeps image preparation in the same provider pipeline as other elements.
class PortableImageElement final : public View {
   public:
    explicit PortableImageElement(ResourceSize size) : size_(size) {}
    void* getNativeView() override {
        return nullptr;
    }
    void setX(double) override {}
    void setY(double) override {}
    void setSize(double, double, double) override {}
    double getWidth() override {
        return size_.width;
    }
    double getHeight() override {
        return size_.height;
    }
    double getDepth() override {
        return size_.depth;
    }
    void setForegroundColor(const std::shared_ptr<Color>&) override {}
    void setBackgroundColor(const std::shared_ptr<Color>&) override {}

   private:
    const ResourceSize size_;
};

}  // namespace md
