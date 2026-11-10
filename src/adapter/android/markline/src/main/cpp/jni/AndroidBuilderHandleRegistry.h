//
//  AndroidBuilderHandleRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderDocumentBuilder.h"
#include "AndroidOpaqueHandleRegistry.h"

#include <jni.h>
#include <memory>

namespace md {

class AndroidBuilderHandleRegistry final {
public:
    static jlong insert(const std::shared_ptr<RenderDocumentBuilder>& builder);
    static std::shared_ptr<RenderDocumentBuilder> acquire(jlong handle);
    static bool remove(jlong handle);
    static size_t size();
    static size_t drain();
    static AndroidOpaqueHandleTelemetry telemetry();
};

}
