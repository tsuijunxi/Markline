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
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace md {
namespace {

std::shared_ptr<const FontData> registeredSystemFont(const std::string& path, const AndroidTypefaceBlobRequest& request, size_t size) {
    if (!request.variations.empty()) return {};
    JNIEnv* env = JNIRuntime::environment();
    const auto& bindings = JNIRuntime::bindings().fontAsset;
    if (!env || !bindings.type || !bindings.systemBuffer) return {};
    JniScopedLocalRef<jstring> file(env, JNIValueBridge::toJavaString(env, path));
    if (jniExceptionPendingAndClear(env) || !file.get()) return {};
    JniScopedLocalRef<jobject> buffer(env, env->CallStaticObjectMethod(bindings.type, bindings.systemBuffer, file.get(),
        static_cast<jint>(request.faceIndex), static_cast<jint>(request.weight), static_cast<jboolean>(request.italic)));
    if (jniExceptionPendingAndClear(env) || !buffer.get()) return {};
    const auto capacity = env->GetDirectBufferCapacity(buffer.get());
    if (jniExceptionPendingAndClear(env) || capacity != static_cast<jlong>(size)) return {};
    const auto* data = static_cast<const uint8_t*>(env->GetDirectBufferAddress(buffer.get()));
    if (jniExceptionPendingAndClear(env) || !data) return {};
    // Runs and HarfBuzz faces can outlive the catalog and die on a worker thread.
    jobject ref = env->NewGlobalRef(buffer.get());
    if (jniExceptionPendingAndClear(env) || !ref) return {};
    std::shared_ptr<const void> owner(data, [ref](const void*) {
        if (JNIEnv* current = JNIRuntime::environment()) current->DeleteGlobalRef(ref);
    });
    return std::make_shared<const FontData>(std::move(owner), data, size);
}

AndroidFontMapping systemFontFile(const AndroidTypefaceBlobRequest& request, bool metadataOnly) {
    const auto& source = request.assetPath;
    const std::string prefix = "system-font/";
    if (source.compare(0, prefix.size(), prefix) != 0) return {};
    const std::string name = source.substr(prefix.size());
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos || name.find('\\') != std::string::npos || name.find('\0') != std::string::npos) return {};
    const std::string path = "/system/fonts/" + name;
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return {};
    struct stat status{};
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size <= 0 || status.st_size > 64 * 1024 * 1024) { close(fd); return {}; }
    const size_t size = static_cast<size_t>(status.st_size);
    // Use the opened file's version, never a caller-provided path alone. A full
    // content scan faults in even unused glyph outlines of large collections.
    const std::string version = std::to_string(status.st_dev) + ":" + std::to_string(status.st_ino) + ":" +
        std::to_string(size) + ":" + std::to_string(status.st_mtim.tv_sec) + ":" + std::to_string(status.st_mtim.tv_nsec) +
        ":" + std::to_string(status.st_ctim.tv_sec) + ":" + std::to_string(status.st_ctim.tv_nsec);
    if (metadataOnly) {
        close(fd);
        return {nullptr, version};
    }
    auto storage = registeredSystemFont(path, request, size);
    if (!storage) {
        void* address = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (address == MAP_FAILED) { close(fd); return {}; }
        std::shared_ptr<const void> owner(address, [size](const void* memory) { munmap(const_cast<void*>(memory), size); });
        storage = std::make_shared<const FontData>(std::move(owner), static_cast<const uint8_t*>(address), size);
    }
    close(fd);
    return {std::move(storage), version};
}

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
    static AndroidAssetFontProviderRuntime provider(assetReader(),
        [](const AndroidTypefaceBlobRequest& request) { return systemFontFile(request, false); },
        [](const AndroidTypefaceBlobRequest& request) { return systemFontFile(request, true).systemVersion; });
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
