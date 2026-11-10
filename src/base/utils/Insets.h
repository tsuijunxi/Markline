//
//  Insets.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>
#include <memory>


namespace md {

class Insets  {
    
public:
    double top = 0, left = 0, bottom = 0, right = 0;
    
    Insets(double top, double left, double bottom, double right);
    
};
}
