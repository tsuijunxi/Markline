//
//  JniScopedResource.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <jni.h>

namespace md {

template <typename T>
class JniScopedLocalRef {
public:
    explicit JniScopedLocalRef(JNIEnv* env, T value = nullptr) : env_(env), value_(value) {}
    ~JniScopedLocalRef() { if (env_ && value_) env_->DeleteLocalRef(value_); }
    JniScopedLocalRef(const JniScopedLocalRef&) = delete;
    JniScopedLocalRef& operator=(const JniScopedLocalRef&) = delete;
    T get() const { return value_; }
    T release() { T value = value_; value_ = nullptr; return value; }
    void reset(T value = nullptr) {
        if (env_ && value_) env_->DeleteLocalRef(value_);
        value_ = value;
    }
private:
    JNIEnv* env_;
    T value_;
};

class JniScopedUtfChars {
public:
    JniScopedUtfChars(JNIEnv* env, jstring value) : env_(env), value_(value), chars_(env && value ? env->GetStringUTFChars(value, nullptr) : nullptr) {}
    ~JniScopedUtfChars() { if (env_ && value_ && chars_) env_->ReleaseStringUTFChars(value_, chars_); }
    const char* get() const { return chars_; }
private:
    JNIEnv* env_;
    jstring value_;
    const char* chars_;
};

template <typename Array, typename Element> class JniScopedPrimitiveArray;

template <> class JniScopedPrimitiveArray<jintArray, jint> {
public:
    JniScopedPrimitiveArray(JNIEnv* env, jintArray value)
        : env_(env), value_(value), elements_(env && value ? env->GetIntArrayElements(value, nullptr) : nullptr) {}
    ~JniScopedPrimitiveArray() { if (env_ && value_ && elements_) env_->ReleaseIntArrayElements(value_, elements_, JNI_ABORT); }
    jint* get() const { return elements_; }
private:
    JNIEnv* env_; jintArray value_; jint* elements_;
};

template <> class JniScopedPrimitiveArray<jfloatArray, jfloat> {
public:
    JniScopedPrimitiveArray(JNIEnv* env, jfloatArray value)
        : env_(env), value_(value), elements_(env && value ? env->GetFloatArrayElements(value, nullptr) : nullptr) {}
    ~JniScopedPrimitiveArray() { if (env_ && value_ && elements_) env_->ReleaseFloatArrayElements(value_, elements_, JNI_ABORT); }
    jfloat* get() const { return elements_; }
private:
    JNIEnv* env_; jfloatArray value_; jfloat* elements_;
};

inline bool jniExceptionPendingAndClear(JNIEnv* env) {
    if (!env || !env->ExceptionCheck()) return false;
    env->ExceptionClear();
    return true;
}

} // namespace md
