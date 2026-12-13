//
//  View_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "View_Android.h"

#include <utility>
#include "jni_def.h"
#include "JniScopedResource.h"

namespace md {

View_Android::View_Android(double width, double height, double depth, jobject view) : view_(view), width_(width), height_(height), depth_(depth) {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !view_) return;
    JniScopedLocalRef<jclass> type(env, env->GetObjectClass(view_));
    if (type.get()) setLayoutSize_ = env->GetMethodID(type.get(), "setLayoutSize", "(DDD)V");
    // Legacy third-party IView implementations need not provide this optional method.
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (type.get()) setContentRect_ = env->GetMethodID(type.get(), "setContentRect", "(DDDD)V");
    if (env->ExceptionCheck()) env->ExceptionClear();
}

View_Android::~View_Android() {
    JNIEnv* env = JNIRuntime::environment();
    if (env && view_) env->DeleteGlobalRef(view_);
}

void * View_Android::getNativeView() {
    return view_;
}

void View_Android::setX(double x) {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !view_) return;
    JniScopedLocalRef<jclass> viewClass(env, env->GetObjectClass(view_));
    if (!viewClass.get()) return;
    const jmethodID method = env->GetMethodID(viewClass.get(), "setX", "(D)V");
    if (method) env->CallVoidMethod(view_, method, x);
}

void View_Android::setY(double y) {
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !view_) return;
    JniScopedLocalRef<jclass> viewClass(env, env->GetObjectClass(view_));
    if (!viewClass.get()) return;
    const jmethodID method = env->GetMethodID(viewClass.get(), "setY", "(D)V");
    if (method) env->CallVoidMethod(view_, method, y);
}

void View_Android::setSize(double width, double height, double depth) {
    if (width_ == width && height_ == height && depth_ == depth) return;
    width_ = width;
    height_ = height;
    depth_ = depth;
    JNIEnv* env = JNIRuntime::environment();
    if (env && view_ && setLayoutSize_) {
        env->CallVoidMethod(view_, setLayoutSize_, width, height, depth);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
}

void View_Android::setContentRect(double x, double y, double width, double height) {
    auto* env = JNIRuntime::environment();
    if (env && setContentRect_) env->CallVoidMethod(view_, setContentRect_, x, y, width, height);
}

double View_Android::getHeight() {
    return height_;
}

double View_Android::getWidth() {
    return width_;
}

double View_Android::getDepth() {
    return depth_;
}

void View_Android::setForegroundColor(const std::shared_ptr<Color>&) {}

void View_Android::setBackgroundColor(const std::shared_ptr<Color>&) {}

} // namespace md
