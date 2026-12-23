//
//  PortableCustomMeasure.h
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "markline.h"
#include "PortableCustomView.h"

namespace md {
// Capture a handler independently of the caller's borrowed definition array.
PortableCustomViewMeasure retainPortableCustomMeasure(MarklineCustomMeasureHandler* handler);
}
