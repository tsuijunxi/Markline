//
//  MLCustomViewGenerator.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "jni_def.h"
#include "jni_helper.h"
#include "MLCustomViewGenerator.h"
#include "AndroidCustomGeneratorHandleRegistry.h"
#include "JniScopedResource.h"

#include <algorithm>
#include <cctype>
#include "AndroidOpaqueHandleRegistry.h"
#include <stdexcept>
#include <thread>

namespace md {

MLCustomViewGenerator::MLCustomViewGenerator(jobject globalGenerator) : generator_(globalGenerator) {}

MLCustomViewGenerator::~MLCustomViewGenerator() {
    if (generator_) {
        JNIEnv* env = JNIRuntime::environment();
        if (env) env->DeleteGlobalRef(generator_);
    }
}

bool MLCustomViewGenerator::interceptTag(const std::string& name) const {
    std::string normalized = name;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    std::lock_guard<std::mutex> lock(namesMutex_);
    return names_.find(normalized) != names_.end();
}

 jobject MLCustomViewGenerator::createView(const std::string& name, const std::map<std::string, std::string>& attributes) const {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !generator_) return nullptr;
    JniScopedLocalRef<jobject> javaAttributes(env, JNIValueBridge::toJavaMap(attributes));
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    JniScopedLocalRef<jobject> javaView(env, env->CallObjectMethod(generator_, JNIRuntime::bindings().customView.create, javaName.get(), javaAttributes.get()));
    if (jniExceptionPendingAndClear(env) || !javaView.get()) return nullptr;
    return env->NewGlobalRef(javaView.get());
}

std::tuple<double, double, double> MLCustomViewGenerator::layoutView(const std::string& name, const std::map<std::string, std::string>& attributes) const {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !generator_) return std::make_tuple(0.0, 0.0, 0.0);
    JniScopedLocalRef<jobject> javaAttributes(env, JNIValueBridge::toJavaMap(attributes));
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    JniScopedLocalRef<jfloatArray> dimensions(env,
        static_cast<jfloatArray>(
        env->CallObjectMethod(
            generator_, JNIRuntime::bindings().customView.layout,
            javaName.get(), javaAttributes.get())));
    if (jniExceptionPendingAndClear(env) || !dimensions.get() || env->GetArrayLength(dimensions.get()) < 3) {
        jniExceptionPendingAndClear(env);
        return std::make_tuple(0.0, 0.0, 0.0);
    }
    JniScopedPrimitiveArray<jfloatArray, jfloat> values(env, dimensions.get());
    return values.get() ? std::make_tuple(static_cast<double>(values.get()[0]), static_cast<double>(values.get()[1]), static_cast<double>(values.get()[2]))
        : std::make_tuple(0.0, 0.0, 0.0);
}

bool MLCustomViewGenerator::supportsConstrainedMeasurement(const std::string& name) const {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !generator_ || !JNIRuntime::bindings().customView.supportsMeasure) return false;
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    const bool result = env->CallBooleanMethod(generator_, JNIRuntime::bindings().customView.supportsMeasure, javaName.get());
    return !jniExceptionPendingAndClear(env) && result;
}

ResourceSize MLCustomViewGenerator::measureView(const std::string& name, const std::map<std::string, std::string>& attributes, const CustomContentMeasureContext& context) const {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !generator_) return {};
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    JniScopedLocalRef<jstring> fontName(env, JNIValueBridge::toJavaString(env, context.fontName));
    JniScopedLocalRef<jobject> info(env, JNIValueBridge::toJavaMap(attributes));
    JniScopedLocalRef<jdoubleArray> constraints(env, env->NewDoubleArray(5));
    if (!javaName.get() || !fontName.get() || !info.get() || !constraints.get()) return {};
    const jdouble values[] = {context.constraints.minWidth, context.constraints.maxWidth, context.constraints.minHeight, context.constraints.maxHeight, context.fontSize};
    env->SetDoubleArrayRegion(constraints.get(), 0, 5, values);
    JniScopedLocalRef<jfloatArray> dimensions(env, static_cast<jfloatArray>(env->CallObjectMethod(generator_, JNIRuntime::bindings().customView.measure,
        javaName.get(), info.get(), constraints.get(), fontName.get(), static_cast<jint>(context.fontStyle))));
    if (jniExceptionPendingAndClear(env) || !dimensions.get() || env->GetArrayLength(dimensions.get()) < 3) return {};
    JniScopedPrimitiveArray<jfloatArray, jfloat> measured(env, dimensions.get());
    return measured.get() ? ResourceSize{measured.get()[0], measured.get()[1], measured.get()[2]} : ResourceSize{};
}

namespace {
struct LayoutAccess { CustomContainerLayoutContext context; std::thread::id owner = std::this_thread::get_id(); };
AndroidOpaqueHandleRegistry<LayoutAccess, AndroidOpaqueHandleDomain::ContainerLayout> layoutHandles;
}

bool MLCustomViewGenerator::isContainer(const std::string& name) const {
    std::lock_guard<std::mutex> lock(namesMutex_);
    return containers_.count(name) != 0;
}

CustomMarkdownContent MLCustomViewGenerator::containerContent(const std::string& name, const std::map<std::string, std::string>& attrs, const std::string& body) const {
    auto* env = JNIRuntime::environment();
    JniScopedLocalRef<jclass> type(env, env->GetObjectClass(generator_));
    const auto method = env->GetMethodID(type.get(), "containerContent", "(Ljava/lang/String;Ljava/util/Map;Ljava/lang/String;)[Ljava/lang/String;");
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    JniScopedLocalRef<jstring> javaBody(env, JNIValueBridge::toJavaString(env, body));
    JniScopedLocalRef<jobject> javaAttrs(env, JNIValueBridge::toJavaMap(attrs));
    JniScopedLocalRef<jobjectArray> values(env, static_cast<jobjectArray>(env->CallObjectMethod(generator_, method, javaName.get(), javaAttrs.get(), javaBody.get())));
    if (jniExceptionPendingAndClear(env) || !values.get() || env->GetArrayLength(values.get()) != 2) throw std::invalid_argument("business Markdown content callback failed");
    JniScopedLocalRef<jstring> identifier(env, static_cast<jstring>(env->GetObjectArrayElement(values.get(), 0)));
    JniScopedLocalRef<jstring> source(env, static_cast<jstring>(env->GetObjectArrayElement(values.get(), 1)));
    return {JNIValueBridge::toString(env, identifier.get()), JNIValueBridge::toString(env, source.get())};
}

CustomContainerGeometry MLCustomViewGenerator::layoutContainer(const std::string& name, const std::map<std::string, std::string>& attrs, const CustomContainerLayoutContext& context) const {
    auto access = std::make_shared<LayoutAccess>(); access->context = context;
    const auto handle = layoutHandles.insert(access);
    if (!handle) throw std::runtime_error("container layout capacity exceeded");
    auto* env = JNIRuntime::environment();
    JniScopedLocalRef<jclass> type(env, env->GetObjectClass(generator_));
    const auto method = env->GetMethodID(type.get(), "layoutContainer", "(Ljava/lang/String;Ljava/util/Map;JD)[D");
    JniScopedLocalRef<jstring> javaName(env, JNIValueBridge::toJavaString(env, name));
    JniScopedLocalRef<jobject> javaAttrs(env, JNIValueBridge::toJavaMap(attrs));
    JniScopedLocalRef<jdoubleArray> values(env, static_cast<jdoubleArray>(env->CallObjectMethod(generator_, method, javaName.get(), javaAttrs.get(), handle, context.maxWidth)));
    layoutHandles.remove(handle);
    if (jniExceptionPendingAndClear(env) || !values.get() || env->GetArrayLength(values.get()) != 5) throw std::invalid_argument("business container layout callback failed");
    jdouble result[5]; env->GetDoubleArrayRegion(values.get(), 0, 5, result);
    return {{result[0], result[1], result[2], result[3]}, result[4]};
}

void MLCustomViewGenerator::registerName(const std::string& name, bool container) {
    std::string normalized = name;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    std::lock_guard<std::mutex> lock(namesMutex_);
    if (container) containers_.insert(normalized);
    else containers_.erase(normalized);
    names_.insert(std::move(normalized));
}

class AndroidCustomViewGeneratorJniBridge final {
public:
    static jlong create(JNIEnv* env, jobject generator) {
        if (!env || !generator) return 0L;
        return AndroidCustomGeneratorHandleRegistry::insert(std::make_shared<MLCustomViewGenerator>(env->NewGlobalRef(generator)));
    }

    static void release(jlong handle) {
        AndroidCustomGeneratorHandleRegistry::remove(handle);
    }

    static void registerName(JNIEnv* env, jlong handle, jstring name, bool container) {
        const std::shared_ptr<MLCustomViewGenerator> generator = AndroidCustomGeneratorHandleRegistry::acquire(handle);
        if (generator) generator->registerName(JNIValueBridge::toString(env, name), container);
    }
};

} // namespace md

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_native_1_plugin_CustomViewGeneratorManager_nCreate(JNIEnv* env, jobject, jobject generator) {
    return md::AndroidCustomViewGeneratorJniBridge::create(env, generator);
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_native_1_plugin_CustomViewGeneratorManager_nFinalize(JNIEnv*, jobject, jlong handle) {
    md::AndroidCustomViewGeneratorJniBridge::release(handle);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_native_1_plugin_CustomViewGeneratorManager_nRegister(
    JNIEnv* env, jobject, jstring name, jlong handle, jboolean container) {
    md::AndroidCustomViewGeneratorJniBridge::registerName(env, handle, name, container);
}

extern "C" JNIEXPORT jdouble JNICALL Java_com_tsuijunxi_markline_api_CustomContainerLayoutContext_nMeasure(JNIEnv* env, jobject, jlong handle, jdouble width) {
    const auto access = md::layoutHandles.acquire(handle);
    if (!access || access->owner != std::this_thread::get_id()) {
        env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), "Container layout context expired"); return 0;
    }
    try { return access->context.measureMarkdown(width); }
    catch (const std::exception& error) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), error.what()); return 0; }
}
