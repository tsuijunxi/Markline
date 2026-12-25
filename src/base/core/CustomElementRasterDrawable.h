#pragma once

#include "CustomElement.h"
#include "CustomElementRasterImage.h"

namespace md {

/// A convenient cross-platform drawing product. Creation prepares native image
/// data on the build thread; a failed decoder never becomes a ready product.
class CustomElementRasterDrawable final : public CustomElementDrawable {
   public:
    static std::shared_ptr<const CustomElementRasterDrawable> create(std::vector<uint8_t> png);
    bool paint(Graphics2D& graphics, double x, double y, double width, double height) const override;
    size_t memoryCost() const override {
        return sizeof(*this) + image_->memoryCost();
    }

   private:
    explicit CustomElementRasterDrawable(std::shared_ptr<const CustomElementRasterImage> image)
        : image_(std::move(image)) {}
    const std::shared_ptr<const CustomElementRasterImage> image_;
};

}  // namespace md
