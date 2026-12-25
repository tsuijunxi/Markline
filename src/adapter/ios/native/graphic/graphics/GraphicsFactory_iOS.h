//
//  GraphicsFactory_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef GraphicsFactory_iOS_h
#define GraphicsFactory_iOS_h

#include "GraphicsFactory.h"

namespace md {
class GraphicsFactory_iOS : public GraphicsFactory {
public:
    GraphicsFactory_iOS();

    bool prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) override;

    virtual std::shared_ptr<Color> createColor(int red, int green, int blue) override;
    std::shared_ptr<Color> createColor(int red, int green, int blue, int alpha) override;
};

}

#endif /* GraphicsFactory_iOS_h */
#endif  // __OS_iOS__
