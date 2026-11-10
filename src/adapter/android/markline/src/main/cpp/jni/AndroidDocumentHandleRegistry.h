//
//  AndroidDocumentHandleRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderDocument.h"
#include "AndroidOpaqueHandleRegistry.h"

#include <jni.h>
#include <memory>

namespace md {
class AndroidDocumentHandleRegistry final {
public:
    static jlong insert(const std::shared_ptr<RenderDocument>& document);
    static std::shared_ptr<RenderDocument> acquire(jlong handle);
    static bool remove(jlong handle);
    static size_t size();
    static size_t drain();
    static AndroidOpaqueHandleTelemetry telemetry();
};
}
