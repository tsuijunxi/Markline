//
//  AndroidRetainedGlyphSink_Android.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidRetainedGlyphBackend.h"
#include "AndroidFontCatalogRegistry.h"

#include <jni.h>

namespace md {

class AndroidRetainedGlyphSinkFactory final {
public:
    static AndroidGlyphDrawSink create(jobject javaGraphics2D, const AndroidFontCatalogSnapshot& fonts);
};

}
