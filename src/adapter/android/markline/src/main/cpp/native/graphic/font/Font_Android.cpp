//
//  Font_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Font_Android.h"
#include <jni.h>
#include "jni_def.h"
#include "jni_log.h"
#include "jni_helper.h"
#include "JniScopedResource.h"

#include <map>
#include <mutex>

namespace md {
namespace {

class AndroidFontRegistry final {
public:
    static AndroidFontRegistry& shared() {
        static AndroidFontRegistry registry;
        return registry;
    }

    jobject fontForFamily(const std::string& family, int style, int size) {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key = family + "|" + std::to_string(style) + "|" + std::to_string(size);
        const auto cached = familyFonts_.find(key);
        if (cached != familyFonts_.end()) return cached->second;

        JNIEnv* env = JNIRuntime::environment();
        if (!env) return nullptr;
        JniScopedLocalRef<jstring> name(env, JNIValueBridge::toJavaString(env, family));
        if (!name.get()) return nullptr;
        const JNIFontBindings& bindings = JNIRuntime::bindings().font;
        JniScopedLocalRef<jobject> local(env, env->CallStaticObjectMethod(bindings.type, bindings.createFromName, name.get(), style, static_cast<float>(size)));
        jobject font = local.get() ? env->NewGlobalRef(local.get()) : nullptr;
        if (font) familyFonts_[key] = font;
        return font;
    }

private:
    std::mutex mutex_;
    std::map<std::string, jobject> familyFonts_;
};

std::string normalizeFamily(const std::string& family) {
    if (family == "Serif") return "serif";
    if (family == "SansSerif") return "sans";
    return family;
}

} // namespace

Font_Android::Font_Android(const std::string& family, int style, int size) : _size(size) {
    const std::string normalizedFamily = normalizeFamily(family);
    AndroidFontRegistry& registry = AndroidFontRegistry::shared();
    _javaFont = registry.fontForFamily(normalizedFamily, style, _size);
}

jobject Font_Android::getJavaFont() const {
    return _javaFont;
}

int Font_Android::getSize() {
    return _size;
}

} // namespace md
