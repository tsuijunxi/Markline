//
//  GraphicsFactory_Android.h
//  Markline
//
//  Created by tsuijunxi on 2023/04/04.
//
#ifndef GraphicsFactory_Android_h
#define GraphicsFactory_Android_h

#include "GraphicsFactory.h"

namespace md {
class GraphicsFactory_Android : public GraphicsFactory {
public:
    GraphicsFactory_Android();

    virtual std::shared_ptr<Color> createColor(int red, int green, int blue) override;
    std::shared_ptr<Color> createColor(int red, int green, int blue, int alpha) override;
};

}

#endif /* GraphicsFactory_Android_h */
