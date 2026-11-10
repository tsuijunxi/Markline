//
//  AndroidCustomGeneratorHandleRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "MLCustomViewGenerator.h"
#include "AndroidOpaqueHandleRegistry.h"

#include <jni.h>
#include <memory>

namespace md {
class AndroidCustomGeneratorHandleRegistry final {
public:
    static jlong insert(const std::shared_ptr<MLCustomViewGenerator>& generator);
    static std::shared_ptr<MLCustomViewGenerator> acquire(jlong handle);
    static bool remove(jlong handle);
    static size_t size();
    static size_t drain();
    static AndroidOpaqueHandleTelemetry telemetry();
};
}
