#pragma once

#include "AndroidOpaqueHandleRegistry.h"
#include "AndroidStreamRenderState.h"

#include <jni.h>
#include <memory>

namespace md {

class AndroidStreamHandleRegistry final {
public:
    static jlong insert(const std::shared_ptr<AndroidStreamRenderState>& stream);
    static std::shared_ptr<AndroidStreamRenderState> acquire(jlong handle);
    static bool remove(jlong handle);
    static size_t drain();
    static AndroidOpaqueHandleTelemetry telemetry();
};

} // namespace md
