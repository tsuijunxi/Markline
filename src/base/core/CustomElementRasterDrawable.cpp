#include "CustomElementRasterDrawable.h"

#include "FactoryProvider.h"
#include "Graphics2D.h"
#include "GraphicsFactory.h"

namespace md {

std::shared_ptr<const CustomElementRasterDrawable> CustomElementRasterDrawable::create(std::vector<uint8_t> png) {
    auto image = std::make_shared<const CustomElementRasterImage>(std::move(png));
    const auto provider = FactoryProvider::getInstance();
    const auto graphics = provider ? provider->getGraphicsFactory() : nullptr;
    if (!graphics || !graphics->prepareRasterImage(image))
        return {};
    return std::shared_ptr<const CustomElementRasterDrawable>(new CustomElementRasterDrawable(std::move(image)));
}

bool CustomElementRasterDrawable::paint(Graphics2D& graphics, double x, double y, double width, double height) const {
    return graphics.drawRasterImage(image_, x, y, width, height);
}

}  // namespace md
