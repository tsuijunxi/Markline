//
//  AndroidGlyphPathSink_Android.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidGlyphOutlinePathBackend.h"

#include <jni.h>

namespace md {

class AndroidGlyphPathSinkFactory final {
public:
    static AndroidGlyphPathSink create(jobject javaGraphics2D);
};

}
