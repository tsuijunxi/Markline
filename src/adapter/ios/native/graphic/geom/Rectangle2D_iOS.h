//
//  Rectangle2D_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef Rectangle2D_iOS_h
#define Rectangle2D_iOS_h


#include "Rectangle2D.h"

namespace md {

class Rectangle2D_iOS : public Rectangle2D {
public:
    
    CGRect _rectangle;
    
    double _x, _y , _w , _h;
    
    Rectangle2D_iOS(double x, double y, double w, double h) : _x(x), _y(y), _w(w), _h(h) {
        _rectangle = CGRectMake(x, y, w, h);
    }
    
    virtual double getX() override;

    virtual double getY() override;

    virtual double getWidth() override;

    virtual double getHeight() override;
};

}

#endif /* Rectangle2D_iOS_h */
#endif  // __OS_iOS__
