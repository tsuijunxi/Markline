//
//  jni_helper.cpp
//  Markline
//
//  Created by tsuijunxi on 22/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "jni_helper.h"
#include "CodeSyntaxColors.h"
#include "jni_log.h"
#include "jni_def.h"
#include "SyntaxNode.h"
#include "JniScopedResource.h"
#include "MLLayoutConfig.h"
#include "LayoutEnvironment.h"
#include "Color_Android.h"
#include <string>
#include <vector>

namespace md {

void JNIValueBridge::appendUtf8(std::string& output, uint32_t codePoint) {
    if (codePoint <= 0x7f) {
        output.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else if (codePoint <= 0xffff) {
        output.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else {
        output.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    }
}

jstring JNIValueBridge::toJavaString(JNIEnv* env, const std::string& value) {
    if (!env) return nullptr;
    std::vector<jchar> utf16;
    utf16.reserve(value.size());
    for (size_t offset = 0; offset < value.size();) {
        const unsigned char first = static_cast<unsigned char>(value[offset]);
        uint32_t codePoint = 0xfffd;
        size_t length = 1;
        if (first < 0x80) {
            codePoint = first;
        } else {
            size_t expected = 0;
            uint32_t minimum = 0;
            if ((first & 0xe0) == 0xc0) {
                expected = 2; codePoint = first & 0x1f; minimum = 0x80;
            } else if ((first & 0xf0) == 0xe0) {
                expected = 3; codePoint = first & 0x0f; minimum = 0x800;
            } else if ((first & 0xf8) == 0xf0) {
                expected = 4; codePoint = first & 0x07; minimum = 0x10000;
            }
            bool valid = expected > 0 && offset + expected <= value.size();
            for (size_t index = 1; valid && index < expected; ++index) {
                const unsigned char continuation = static_cast<unsigned char>(value[offset + index]);
                valid = (continuation & 0xc0) == 0x80;
                if (valid) codePoint = (codePoint << 6) | (continuation & 0x3f);
            }
            valid = valid && codePoint >= minimum && codePoint <= 0x10ffff && !(codePoint >= 0xd800 && codePoint <= 0xdfff);
            if (valid) length = expected;
            else codePoint = 0xfffd;
        }
        if (codePoint <= 0xffff) {
            utf16.push_back(static_cast<jchar>(codePoint));
        } else {
            codePoint -= 0x10000;
            utf16.push_back(static_cast<jchar>(0xd800 + (codePoint >> 10)));
            utf16.push_back(static_cast<jchar>(0xdc00 + (codePoint & 0x3ff)));
        }
        offset += length;
    }
    return env->NewString(utf16.data(), static_cast<jsize>(utf16.size()));
}

std::string JNIValueBridge::toString(JNIEnv* env, jstring value) {
    if (!env || !value) return {};
    const jsize length = env->GetStringLength(value);
    const jchar* chars = env->GetStringChars(value, nullptr);
    if (!chars || jniExceptionPendingAndClear(env)) return {};
    std::string result;
    result.reserve(static_cast<size_t>(length) * 3);
    for (jsize index = 0; index < length; ++index) {
        uint32_t codePoint = chars[index];
        if (codePoint >= 0xd800 && codePoint <= 0xdbff && index + 1 < length) {
            const uint32_t low = chars[index + 1];
            if (low >= 0xdc00 && low <= 0xdfff) {
                codePoint = 0x10000 + ((codePoint - 0xd800) << 10) + (low - 0xdc00);
                ++index;
            }
        }
        if (codePoint >= 0xd800 && codePoint <= 0xdfff) codePoint = 0xfffd;
        appendUtf8(result, codePoint);
    }
    env->ReleaseStringChars(value, chars);
    return result;
}

std::string JNIValueBridge::buildContent(jobject param) {
    JNIEnv *env = JNIRuntime::environment();
    const JNIParamBindings& bindings = JNIRuntime::bindings().param;
    JniScopedLocalRef<jstring> jContextStr(env, static_cast<jstring>(env->CallObjectMethod(param, bindings.getContent)));
    if (jniExceptionPendingAndClear(env)) return "";
    jstring contentValue = jContextStr.get();
    std::string content = toString(env, contentValue);
    return content;
}

std::shared_ptr<md::MLBuildParam> JNIValueBridge::buildParam(jobject param) {
    JNIEnv *env = JNIRuntime::environment();
    const JNIParamBindings& bindings = JNIRuntime::bindings().param;
    double maxWidth = env->CallDoubleMethod(param, bindings.getWidth);
    float fontSize = env->CallFloatMethod(param, bindings.getFontSize);
    int fontStyle = env->CallIntMethod(param, bindings.getFontStyle);
    double lineHeightMultiple = env->CallDoubleMethod(param, bindings.getLineHeightMultiple);
    int alignValue = env->CallIntMethod(param, bindings.getAlignment);
    JniScopedLocalRef<jstring> fontName(env, static_cast<jstring>(env->CallObjectMethod(param, bindings.getFontName)));
    bool enableRTL = env->CallBooleanMethod(param, bindings.getEnableRTL);

    std::shared_ptr<md::MLBuildParam> buildParam = std::make_shared<md::MLBuildParam>();
    buildParam->fontSize = fontSize;
    buildParam->style = fontStyle;
    buildParam->lineHeightMultiple = lineHeightMultiple;
    buildParam->maxWidth = maxWidth;
    jstring fontNameValue = fontName.get();
    buildParam->fontName = toString(env, fontNameValue);
    buildParam->enableRTL = enableRTL;
    buildParam->enableMath = env->CallBooleanMethod(param, bindings.getEnableMath);
    buildParam->align = static_cast<md::Align>(alignValue);
    return buildParam;
}

std::shared_ptr<const MarkdownLayoutStyle> JNIValueBridge::layoutStyle(jobject param) {
    JNIEnv* env = JNIRuntime::environment();
    const auto& bindings = JNIRuntime::bindings();
    JniScopedLocalRef<jobject> value(env, env->CallObjectMethod(param, bindings.param.getLayoutStyle));
    if (jniExceptionPendingAndClear(env)) return {};
    auto style = std::make_shared<MarkdownLayoutStyle>(MLLayoutConfig::Instance().snapshot());
    if (!value.get()) return style;
    const auto insets = [&](jfieldID field) {
        JniScopedLocalRef<jobject> inset(env, env->GetObjectField(value.get(), field));
        if (!inset.get()) return LayoutInsets();
        return LayoutInsets(env->GetDoubleField(inset.get(), bindings.style.insetTop), env->GetDoubleField(inset.get(), bindings.style.insetLeft),
            env->GetDoubleField(inset.get(), bindings.style.insetBottom), env->GetDoubleField(inset.get(), bindings.style.insetRight));
    };
    style->tableBorderWidth = env->GetDoubleField(value.get(), bindings.style.tableBorderWidth);
    style->tableHeaderBackgroundRGBA = static_cast<uint32_t>(env->GetIntField(value.get(), bindings.style.tableHeaderBackgroundColor));
    style->tableBackgroundRGBA = static_cast<uint32_t>(env->GetIntField(value.get(), bindings.style.tableBackgroundColor));
    style->tableBorderColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.tableBorderColor));
    style->tableCellInsets = insets(bindings.style.tableCellInsets);
    style->quoteRuleWidth = env->GetDoubleField(value.get(), bindings.style.quoteLeftRuleWidth);
    style->quoteRuleColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.quoteLeftRuleBackgroundColor));
    style->quoteContentInsets = insets(bindings.style.quoteContentInsets);
    style->quoteForegroundColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.quoteForegroundColor));
    style->linkForegroundColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.linkForegroundColor));
    style->codeBackgroundColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.codeBackgroundColor));
    style->codeContentInsets = insets(bindings.style.codeContentInsets);
    style->showsCodeBlockLineNumbers = env->GetBooleanField(value.get(), bindings.style.showsCodeBlockLineNumbers) == JNI_TRUE;
    style->showsCodeBlockLanguage = env->GetBooleanField(value.get(), bindings.style.showsCodeBlockLanguage) == JNI_TRUE;
    style->showsCodeBlockCopyButton = env->GetBooleanField(value.get(), bindings.style.showsCodeBlockCopyButton) == JNI_TRUE;
    style->wrapsCodeBlockLines = env->GetBooleanField(value.get(), bindings.style.wrapsCodeBlockLines) == JNI_TRUE;
#define ML_READ_CODE_COLOR(kind, field, rgba) style->codeTokenColors[static_cast<size_t>(CodeTokenKind::kind)] = static_cast<uint32_t>(env->GetIntField(value.get(), bindings.style.field));
    MARKLINE_CODE_COLOR_FIELDS(ML_READ_CODE_COLOR)
#undef ML_READ_CODE_COLOR
    style->codeLineNumberRGBA = static_cast<uint32_t>(env->GetIntField(value.get(), bindings.style.codeLineNumberColor));
    style->listLeftPadding = env->GetDoubleField(value.get(), bindings.style.listLeftPadding);
    style->strikeThroughWidth = env->GetDoubleField(value.get(), bindings.style.strikeThroughBorderWidth);
    style->strikeThroughColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.strikeThroughColor));
    style->underlineWidth = env->GetDoubleField(value.get(), bindings.style.underlineBorderWidth);
    style->underlineBottomPaddingFactor = env->GetDoubleField(value.get(), bindings.style.underlineBottomPaddingFactor);
    style->underlineColor = std::make_shared<Color_Android>(env->GetIntField(value.get(), bindings.style.underlineColor));
    return jniExceptionPendingAndClear(env) ? nullptr : style;
}

jobject JNIValueBridge::toJavaMap(const std::map<std::string, std::string>& values) {
    const JNIMapBindings& bindings = JNIRuntime::bindings().map;
    if (!bindings.type) {
        return nullptr;
    }
    JNIEnv *env = JNIRuntime::environment();
    jobject jMap = env->NewObject(bindings.type, bindings.construct);
    for (const auto& entry : values) {
        JniScopedLocalRef<jstring> key(env, toJavaString(env, entry.first));
        JniScopedLocalRef<jstring> value(env, toJavaString(env, entry.second));
        if (!key.get() || !value.get()) continue;
        env->CallObjectMethod(jMap, bindings.put, key.get(), value.get());
    }
    return jMap;
}

void JNIValueBridge::reportParseError(const std::string& content, const std::string& errorMessage) {
    JNIEnv *env = JNIRuntime::environment();
    if (!env) return;
    jclass texEngineClass = env->FindClass("com/tsuijunxi/markline/api/MarklineEngine");
    if (!texEngineClass || env->ExceptionCheck()) { env->ExceptionClear(); return; }
    jmethodID reportMid = env->GetStaticMethodID(texEngineClass, "onParseError", "(Ljava/lang/String;Ljava/lang/String;)V");
    if (!reportMid || env->ExceptionCheck()) { env->ExceptionClear(); env->DeleteLocalRef(texEngineClass); return; }
    jstring jContent = toJavaString(env, content);
    jstring jMsg = toJavaString(env, errorMessage);
    env->CallStaticVoidMethod(texEngineClass, reportMid, jContent, jMsg);
    env->DeleteLocalRef(jContent);
    env->DeleteLocalRef(jMsg);
    env->DeleteLocalRef(texEngineClass);
}

void JNIMapWriter::putObject(const std::string& key, jobject value) const {
    if (!env_ || !map_ || !value) return;
    JniScopedLocalRef<jstring> javaKey(env_, JNIValueBridge::toJavaString(env_, key));
    if (javaKey.get()) {
        env_->CallObjectMethod(map_, JNIRuntime::bindings().map.put, javaKey.get(), value);
    }
}

void JNIMapWriter::putFloat(const std::string& key, float value) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/Float"));
    if (!type.get()) return;
    const jmethodID valueOf = env_->GetStaticMethodID(type.get(), "valueOf", "(F)Ljava/lang/Float;");
    JniScopedLocalRef<jobject> boxed(env_, env_->CallStaticObjectMethod(type.get(), valueOf, value));
    putObject(key, boxed.get());
}

void JNIMapWriter::putDoubleArray(const std::string& key, const std::vector<double>& values) const {
    JniScopedLocalRef<jdoubleArray> array(env_, env_->NewDoubleArray(static_cast<jsize>(values.size())));
    if (!array.get()) return;
    if (!values.empty()) env_->SetDoubleArrayRegion(array.get(), 0, static_cast<jsize>(values.size()), values.data());
    putObject(key, array.get());
}

void JNIMapWriter::putDouble(const std::string& key, double value) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/Double"));
    if (!type.get()) return;
    const jmethodID valueOf = env_->GetStaticMethodID(type.get(), "valueOf", "(D)Ljava/lang/Double;");
    JniScopedLocalRef<jobject> boxed(env_, env_->CallStaticObjectMethod(type.get(), valueOf, value));
    putObject(key, boxed.get());
}

void JNIMapWriter::putInt(const std::string& key, int value) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/Integer"));
    if (!type.get()) return;
    const jmethodID valueOf = env_->GetStaticMethodID(type.get(), "valueOf", "(I)Ljava/lang/Integer;");
    JniScopedLocalRef<jobject> boxed(env_, env_->CallStaticObjectMethod(type.get(), valueOf, value));
    putObject(key, boxed.get());
}

void JNIMapWriter::putBoolean(const std::string& key, bool value) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/Boolean"));
    if (!type.get()) return;
    const jmethodID valueOf = env_->GetStaticMethodID(type.get(), "valueOf", "(Z)Ljava/lang/Boolean;");
    JniScopedLocalRef<jobject> boxed(env_, env_->CallStaticObjectMethod(type.get(), valueOf, value ? JNI_TRUE : JNI_FALSE));
    putObject(key, boxed.get());
}

void JNIMapWriter::putLong(const std::string& key, jlong value) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/Long"));
    if (!type.get()) return;
    const jmethodID valueOf = env_->GetStaticMethodID(type.get(), "valueOf", "(J)Ljava/lang/Long;");
    JniScopedLocalRef<jobject> boxed(env_, env_->CallStaticObjectMethod(type.get(), valueOf, value));
    putObject(key, boxed.get());
}

void JNIMapWriter::putString(const std::string& key, const std::string& value) const {
    JniScopedLocalRef<jstring> javaValue(env_, JNIValueBridge::toJavaString(env_, value));
    putObject(key, javaValue.get());
}

void JNIMapWriter::putIntArray(const std::string& key, const std::vector<int>& values) const {
    JniScopedLocalRef<jintArray> array(env_, env_->NewIntArray(static_cast<jsize>(values.size())));
    if (!array.get()) return;
    if (!values.empty()) {
        env_->SetIntArrayRegion(array.get(), 0, static_cast<jsize>(values.size()), values.data());
    }
    putObject(key, array.get());
}

void JNIMapWriter::putStringArray(const std::string& key, const std::vector<std::string>& values) const {
    JniScopedLocalRef<jclass> type(env_, env_->FindClass("java/lang/String"));
    if (!type.get()) return;
    JniScopedLocalRef<jobjectArray> array(env_, env_->NewObjectArray(static_cast<jsize>(values.size()), type.get(), nullptr));
    if (!array.get()) return;
    for (size_t index = 0; index < values.size(); ++index) {
        JniScopedLocalRef<jstring> value(env_, JNIValueBridge::toJavaString(env_, values[index]));
        env_->SetObjectArrayElement(array.get(), static_cast<jsize>(index), value.get());
    }
    putObject(key, array.get());
}

} // namespace md
