//
//  Rectangle2D_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef Rectangle2D_iOS_h
#define Rectangle2D_iOS_h


#include "Rectangle2D.h"

namespace md {

class Rectangle2D_Android : public Rectangle2D {
public:

    double _x, _y , _w , _h;
    
    Rectangle2D_Android(double x, double y, double w, double h) : _x(x), _y(y), _w(w), _h(h) {
    }
    
    virtual double getX() override;

    virtual double getY() override;

    virtual double getWidth() override;

    virtual double getHeight() override;
};

}

#endif /* Rectangle2D_iOS_h */
