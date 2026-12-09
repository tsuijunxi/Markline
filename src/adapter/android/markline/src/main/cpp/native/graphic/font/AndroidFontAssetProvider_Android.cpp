//
//  AndroidFontAssetProvider_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontAssetProvider_Android.h"

#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"

#include <jni.h>
#include <vector>

namespace md {
namespace {

std::vector<uint8_t> readAssetThroughJni(const std::string& assetPath) {
    std::vector<uint8_t> bytes;
    JNIEnv* env = JNIRuntime::environment();
    const JNIFontAssetBindings& bindings = JNIRuntime::bindings().fontAsset;
    if (!env || !bindings.type || !bindings.read) return bytes;
    JniScopedLocalRef<jstring> path(env, JNIValueBridge::toJavaString(env, assetPath));
    if (!path.get()) return bytes;
    JniScopedLocalRef<jbyteArray> array(env, static_cast<jbyteArray>(env->CallStaticObjectMethod(bindings.type, bindings.read, path.get())));
    if (jniExceptionPendingAndClear(env) || !array.get()) return bytes;
    const jsize size = env->GetArrayLength(array.get());
    if (size > 0) {
        bytes.resize(static_cast<size_t>(size));
        env->GetByteArrayRegion(array.get(), 0, size, reinterpret_cast<jbyte*>(bytes.data()));
        if (jniExceptionPendingAndClear(env)) {
            bytes.clear();
        }
    }
    return bytes;
}

}

AndroidFontAssetReader AndroidPlatformFontProvider::assetReader() {
    return [](const std::string& assetPath) { return readAssetThroughJni(assetPath); };
}

AndroidAssetFontProviderRuntime& AndroidPlatformFontProvider::runtime() {
    static AndroidAssetFontProviderRuntime provider(assetReader());
    return provider;
}

AndroidOwnedFontBlob AndroidPlatformFontProvider::load(const AndroidTypefaceBlobRequest& request) {
    return runtime().load(request);
}

bool AndroidPlatformFontProvider::covers(const AndroidOwnedFontBlob& font, int32_t codePoint) {
    return runtime().covers(font, codePoint);
}

void AndroidPlatformFontProvider::clearCache() {
    runtime().clear();
}

}
