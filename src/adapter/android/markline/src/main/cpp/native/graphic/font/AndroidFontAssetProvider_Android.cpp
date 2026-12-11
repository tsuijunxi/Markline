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

std::shared_ptr<const FontData> mapSystemFont(const std::string& source) {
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
    void* address = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (address == MAP_FAILED) return {};
    std::shared_ptr<const void> owner(address, [size](const void* memory) { munmap(const_cast<void*>(memory), size); });
    return std::make_shared<const FontData>(std::move(owner), static_cast<const uint8_t*>(address), size);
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
    static AndroidAssetFontProviderRuntime provider(assetReader(), mapSystemFont);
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
