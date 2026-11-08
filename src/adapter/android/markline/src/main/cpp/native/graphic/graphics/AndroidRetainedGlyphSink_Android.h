#pragma once

#include "AndroidRetainedGlyphBackend.h"

#include <jni.h>

namespace md {

class AndroidRetainedGlyphSinkFactory final {
public:
    static AndroidGlyphDrawSink create(jobject javaGraphics2D);
};

}
