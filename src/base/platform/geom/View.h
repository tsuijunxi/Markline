//
//  View.h
//  Markline
//
//  Created by tsuijunxi on 27/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef View_h
#define View_h

#include <memory>

namespace md {class Color;}
namespace md {

class View  {
public:
    virtual ~View() = default;

    virtual void* getNativeView() = 0;
    virtual void setX(double x) = 0;
    virtual void setY(double y) = 0;
    // Layout updates dimensions without creating or touching the native view.
    virtual void setSize(double width, double height, double depth) = 0;
    virtual double getWidth() = 0;
    virtual double getHeight() = 0;
    virtual double getDepth() = 0;
    virtual void setForegroundColor(const std::shared_ptr<Color>& color) = 0;
    virtual void setBackgroundColor(const std::shared_ptr<Color>& color) = 0;
};
}



#endif /* View_h */
