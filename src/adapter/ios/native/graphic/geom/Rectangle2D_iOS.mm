//
//  Rectangle2D_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Rectangle2D_iOS.h"
#import <CoreGraphics/CoreGraphics.h>

namespace md {

double Rectangle2D_iOS::getX() {
    return _x;
}

double Rectangle2D_iOS::getY() {
    return _y;
}

double Rectangle2D_iOS::getWidth() {
    return _w;
}

double Rectangle2D_iOS::getHeight() {
    return _h;
}

} // namespace md
