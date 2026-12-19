//
//  jni_engine.cpp
//  Markline
//
//  Created by tsuijunxi on 23/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "jni_log.h"
#include <string>
#include <jni.h>
#include <stddef.h>

#include "jni_helper.h"
#include "AndroidBuilderHandleRegistry.h"
#include "AndroidDocumentHandleRegistry.h"
#include "AndroidCustomGeneratorHandleRegistry.h"
#include "AndroidStreamHandleRegistry.h"
#include "RenderDocumentBuilder.h"
#include "ResourceSizeRegistry.h"

namespace md {

class AndroidEngineJniBridge final {
public:
    static bool canParse(JNIEnv* env, jstring content) {
        const std::string source = JNIValueBridge::toString(env, content);
        try {
            RenderDocumentBuilder builder;
            builder.callback = [&source](const std::string& message) {
                JNIValueBridge::reportParseError(source, message);
            };
            builder.parse(source);
            return builder.parsedDocumentReady();
        } catch (const std::exception& error) {
            JNIValueBridge::reportParseError(source, error.what());
            return false;
        }
    }

    static void shutdown() {
        AndroidBuilderHandleRegistry::drain();
        AndroidDocumentHandleRegistry::drain();
        AndroidCustomGeneratorHandleRegistry::drain();
        AndroidStreamHandleRegistry::drain();
    }

#if defined(DEBUG) && DEBUG
    static jlongArray handleTelemetry(JNIEnv* env) {
        const AndroidOpaqueHandleTelemetry values[] = {AndroidBuilderHandleRegistry::telemetry(), AndroidDocumentHandleRegistry::telemetry(),
            AndroidCustomGeneratorHandleRegistry::telemetry(), AndroidStreamHandleRegistry::telemetry()};
        jlong payload[29] = {2};
        for (size_t domain = 0; domain < 4; ++domain) {
            const size_t base = 1 + domain * 7;
            payload[base] = static_cast<jlong>(values[domain].live);
            payload[base + 1] = static_cast<jlong>(values[domain].inserted);
            payload[base + 2] = static_cast<jlong>(values[domain].capacityRejected);
            payload[base + 3] = static_cast<jlong>(values[domain].removed);
            payload[base + 4] = static_cast<jlong>(values[domain].invalidRemove);
            payload[base + 5] = static_cast<jlong>(values[domain].drained);
            payload[base + 6] = static_cast<jlong>(values[domain].drainCalls);
        }
        jlongArray result = env->NewLongArray(29);
        if (result) env->SetLongArrayRegion(result, 0, 29, payload);
        return result;
    }
#endif

};

} // namespace md

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineEngine_nInit(JNIEnv*, jobject) {}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineEngine_nFree(JNIEnv*, jobject) {
    md::AndroidEngineJniBridge::shutdown();
}

#if defined(DEBUG) && DEBUG
extern "C" JNIEXPORT jlongArray JNICALL Java_com_tsuijunxi_markline_api_MarklineEngine_nNativeHandleTelemetry(JNIEnv* env, jobject) {
    return md::AndroidEngineJniBridge::handleTelemetry(env);
}
#endif

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineEngine_nCanParse(JNIEnv* env, jobject, jstring content) {
    return md::AndroidEngineJniBridge::canParse(env, content) ? JNI_TRUE : JNI_FALSE;
}

extern "C"
JNIEXPORT jboolean JNICALL
Java_com_tsuijunxi_markline_api_MarklineEngine_nPublishImageIntrinsicSize(
    JNIEnv* env, jobject, jstring resourceId, jdouble width, jdouble height) {
    return md::ResourceSizeRegistry::shared().publish(md::JNIValueBridge::toString(env, resourceId), {width, height, 0.0}) ? JNI_TRUE : JNI_FALSE;
}
