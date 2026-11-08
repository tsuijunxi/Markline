#pragma once

#include "AndroidGlyphOutlinePathBackend.h"

#include <jni.h>

namespace md {

class AndroidGlyphPathSinkFactory final {
public:
    static AndroidGlyphPathSink create(jobject javaGraphics2D);
};

}
