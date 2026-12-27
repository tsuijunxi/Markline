//
//  jni_documentbuilder.cpp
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
#include "AndroidRenderDocumentBuilderFactory.h"
#include "RenderDocument.h"
#include "RenderDocumentBuilder.h"
#include <utility>


namespace md {

class AndroidDocumentBuilderJniBridge final {
public:
    static void release(jlong handle) {
        AndroidBuilderHandleRegistry::remove(handle);
    }

    static jlong parse(jobject param, jlong generatorHandle) {
        const std::shared_ptr<MLBuildParam> buildParam = JNIValueBridge::buildParam(param);
        const auto style = JNIValueBridge::layoutStyle(param);
        const std::string content = JNIValueBridge::buildContent(param);
        const std::shared_ptr<MLCustomViewGenerator> customViewGenerator = AndroidCustomGeneratorHandleRegistry::acquire(generatorHandle);
        if (!buildParam || !customViewGenerator || !style) return 0L;

        try {
            const auto builder = AndroidRenderDocumentBuilderFactory::create(buildParam, customViewGenerator, content, style);
            return AndroidBuilderHandleRegistry::insert(builder);
        } catch (const std::exception& error) {
            JNIValueBridge::reportParseError(content, error.what());
            return 0L;
        }
    }

    static jlong build(jlong builderHandle, JNIEnv* env, jstring content, jlong presentationSourceEnd) {
        if (builderHandle == 0L) return 0L;
        const std::string source = JNIValueBridge::toString(env, content);
        try {
            const std::shared_ptr<RenderDocumentBuilder> builder = AndroidBuilderHandleRegistry::acquire(builderHandle);
            if (!builder) return 0L;
            const size_t presentationEnd = presentationSourceEnd < 0 ? std::string::npos : static_cast<size_t>(presentationSourceEnd);
            const std::shared_ptr<RenderDocument> document = builder->build(source, presentationEnd);
            const auto display = document ? document->displayCopy() : nullptr;
            return display ? AndroidDocumentHandleRegistry::insert(display) : 0L;
        } catch (const std::exception& error) {
            JNIValueBridge::reportParseError(source, error.what());
        }
        return 0L;
    }

#if defined(DEBUG) && DEBUG
    static jint activeBuilderCount() {
        return static_cast<jint>(AndroidBuilderHandleRegistry::size());
    }

    static jint activeDocumentCount() {
        return static_cast<jint>(AndroidDocumentHandleRegistry::size());
    }
#endif
};

} // namespace md

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_native_1_runtime_DocumentBuildSession_00024Companion_nFinalize(JNIEnv*, jobject, jlong handle) {
    md::AndroidDocumentBuilderJniBridge::release(handle);
}

extern "C"
JNIEXPORT jlong JNICALL
Java_com_tsuijunxi_markline_native_1_runtime_DocumentBuildSession_00024Companion_nParse(
    JNIEnv*, jobject, jobject param, jlong generatorHandle) {
    return md::AndroidDocumentBuilderJniBridge::parse(param, generatorHandle);
}
extern "C"
JNIEXPORT jlong JNICALL
Java_com_tsuijunxi_markline_native_1_runtime_DocumentBuildSession_00024Companion_nBuild(
    JNIEnv* env, jobject, jlong builderHandle, jstring content, jlong presentationSourceEnd) {
    return md::AndroidDocumentBuilderJniBridge::build(builderHandle, env, content, presentationSourceEnd);
}

#if defined(DEBUG) && DEBUG
extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_native_1_runtime_DocumentBuildSession_00024Companion_nActiveBuilderHandleCount(JNIEnv *, jobject) {
    return md::AndroidDocumentBuilderJniBridge::activeBuilderCount();
}

extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_native_1_runtime_DocumentBuildSession_00024Companion_nActiveDocumentHandleCount(JNIEnv *, jobject) {
    return md::AndroidDocumentBuilderJniBridge::activeDocumentCount();
}
#endif
