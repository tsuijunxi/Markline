//
//  TextLayout_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextLayout_Android.h"
#include "Rectangle2D_Android.h"
#include "Font_Android.h"
#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"

namespace md {

TextLayout_Android::TextLayout_Android(const std::string& src, const std::shared_ptr<Font>& font) : _src(src), _font(font) {
    
}

std::shared_ptr<Rectangle2D> TextLayout_Android::getBounds() {
    JNIEnv* env = JNIRuntime::environment();
    std::shared_ptr<Font_Android> fontA = std::static_pointer_cast<Font_Android>(_font);
    jobject jfont = fontA->getJavaFont();
    JniScopedLocalRef<jstring> text(env, JNIValueBridge::toJavaString(env, _src));
    if (!text.get()) return nullptr;
    const JNIBindings& bindings = JNIRuntime::bindings();
    JniScopedLocalRef<jobject> bounds(env, env->CallStaticObjectMethod(bindings.textLayout.type, bindings.textLayout.getBounds, text.get(), jfont));
    if (!bounds.get() || jniExceptionPendingAndClear(env)) return nullptr;
    const double x = env->GetFloatField(bounds.get(), bindings.rect.x);
    const double y = env->GetFloatField(bounds.get(), bindings.rect.y);
    const double w = env->GetFloatField(bounds.get(), bindings.rect.width);
    const double h = env->GetFloatField(bounds.get(), bindings.rect.height);
    return std::make_shared<Rectangle2D_Android>(x, y, w, h);
}

} // namespace md
