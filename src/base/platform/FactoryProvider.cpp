#include "FactoryProvider.h"

namespace md {

FactoryProvider::FactoryProvider() {
}

std::shared_ptr<FontFactory> FactoryProvider::getFontFactory() {
    if (fontFactory == nullptr) {
        fontFactory = createFontFactory();
    }
    return fontFactory;
}

std::shared_ptr<GraphicsFactory> FactoryProvider::getGraphicsFactory() {
    if (graphicsFactory == nullptr) {
        graphicsFactory = createGraphicsFactory();
    }
    return graphicsFactory;
}

}
