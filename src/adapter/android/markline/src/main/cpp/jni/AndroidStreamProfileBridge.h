//
//  AndroidStreamProfileBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include <jni.h>
#include <cstdint>
#include <string>
#include "StreamRenderSession.h"
namespace md {
struct StreamBuildProfile;
class AndroidStreamProfileBridge final {
public:
    static jlongArray renderPayload(JNIEnv* env, StreamRenderStatus status, const StreamRenderResult& result, jlong documentHandle, const StreamBuildProfile& profile, bool hasProfile);
    static std::string fallbackReason(jlong handle, uint64_t revision);
    static jobject buildMetrics(JNIEnv* env, jlong handle, uint64_t revision);
};
} // namespace md
