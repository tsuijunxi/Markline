//
//  jni_def.cpp
//  Markline
//
//  Created by tsuijunxi on 22/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "jni_def.h"
#include "CodeSyntaxColors.h"
#include "jni_log.h"

namespace md {
namespace {
JavaVM* javaVm = nullptr;

struct JniThreadAttachment {
    bool attachedByMarkline = false;
    ~JniThreadAttachment() {
        if (attachedByMarkline && javaVm) javaVm->DetachCurrentThread();
    }
};
thread_local JniThreadAttachment gThreadAttachment;

class LocalClass final {
public:
    LocalClass(JNIEnv* env, const char* name) : env_(env), value_(env->FindClass(name)) {}

    ~LocalClass() {
        if (value_) env_->DeleteLocalRef(value_);
    }

    explicit operator bool() const { return value_ != nullptr; }
    jclass get() const { return value_; }

private:
    JNIEnv* env_;
    jclass value_;
};

jclass retainClass(JNIEnv* env, const LocalClass& local) {
    return local ? static_cast<jclass>(env->NewGlobalRef(local.get())) : nullptr;
}
}

JNIBindings& JNIRuntime::mutableBindings() {
    static JNIBindings value;
    return value;
}

const JNIBindings& JNIRuntime::bindings() {
    return mutableBindings();
}

JNIEnv* JNIRuntime::environment() {
    if (!javaVm) return nullptr;
    JNIEnv* env = nullptr;
    const jint status = javaVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (status == JNI_OK) return env;
    if (status != JNI_EDETACHED || javaVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
    gThreadAttachment.attachedByMarkline = true;
    return env;
}

bool JNIRuntime::loadBindings(JNIEnv* env, JNIBindings& bindings) {
    if (!env) return false;

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/graphic/Font");
        bindings.font.type = retainClass(env, local);
        if (!bindings.font.type) return false;
        bindings.font.createFromName = env->GetStaticMethodID(
            bindings.font.type, "create",
            "(Ljava/lang/String;IF)Lcom/tsuijunxi/markline/native_/graphic/Font;");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/graphic/AndroidFontAssetProvider");
        bindings.fontAsset.type = retainClass(env, local);
        if (!bindings.fontAsset.type) return false;
        bindings.fontAsset.systemBuffer = env->GetStaticMethodID(bindings.fontAsset.type, "systemBuffer", "(Ljava/lang/String;IIZ)Ljava/nio/ByteBuffer;");
        if (!bindings.fontAsset.systemBuffer) return false;
        bindings.fontAsset.read = env->GetStaticMethodID(bindings.fontAsset.type, "readAsset", "(Ljava/lang/String;)[B");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/graphic/TextLayout");
        bindings.textLayout.type = retainClass(env, local);
        if (!bindings.textLayout.type) return false;
        bindings.textLayout.getBounds = env->GetStaticMethodID(bindings.textLayout.type, "getBounds",
            "(Ljava/lang/String;Lcom/tsuijunxi/markline/native_/graphic/Font;)"
            "Lcom/tsuijunxi/markline/native_/graphic/Rect;");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/graphic/Rect");
        if (!local) return false;
        bindings.rect.x = env->GetFieldID(local.get(), "x", "F");
        bindings.rect.y = env->GetFieldID(local.get(), "y", "F");
        bindings.rect.width = env->GetFieldID(local.get(), "w", "F");
        bindings.rect.height = env->GetFieldID(local.get(), "h", "F");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/graphic/Graphics2D");
        bindings.graphics.type = retainClass(env, local);
        if (!bindings.graphics.type) return false;
        bindings.graphics.record = env->GetMethodID(bindings.graphics.type, "record", "(ILjava/lang/Object;[F)V");
        bindings.graphics.setColor = env->GetMethodID(bindings.graphics.type, "setColor", "(I)V");
        bindings.graphics.playbackTextOpacity = env->GetFieldID(bindings.graphics.type, "playbackTextOpacity", "[D");
        bindings.graphics.drawStyledText = env->GetMethodID(bindings.graphics.type, "drawStyledText", "(Ljava/lang/String;FF[I[I[IZFFFF)V");
        bindings.graphics.drawGlyphPathCommands = env->GetMethodID(bindings.graphics.type, "drawGlyphPathCommands", "([I[FF)I");
        bindings.graphics.drawRetainedGlyphs = env->GetMethodID(bindings.graphics.type, "drawRetainedGlyphs", "([I[FLjava/lang/String;JFF)I");
        bindings.graphics.beginTextRenderTransaction = env->GetMethodID(bindings.graphics.type, "beginTextRenderTransaction", "()I");
        bindings.graphics.commitTextRenderTransaction = env->GetMethodID(bindings.graphics.type, "commitTextRenderTransaction", "()I");
        bindings.graphics.discardTextRenderTransaction = env->GetMethodID(bindings.graphics.type, "discardTextRenderTransaction", "()V");
        bindings.graphics.getTextRenderViewportWidth = env->GetMethodID(bindings.graphics.type, "getTextRenderViewportWidth", "()D");
        bindings.graphics.getTextRenderClip = env->GetMethodID(bindings.graphics.type, "getTextRenderClip", "()[D");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/native_/plugin/CustomElementProviderManager");
        auto& custom = bindings.customView;
        custom.type = retainClass(env, local);
        if (!custom.type) return false;
        LocalClass request(env, "com/tsuijunxi/markline/api/CustomElementRequest");
        LocalClass context(env, "com/tsuijunxi/markline/api/CustomElementContext");
        LocalClass prepared(env, "com/tsuijunxi/markline/native_/plugin/NativePreparedCustomElement");
        custom.requestType = retainClass(env, request); custom.contextType = retainClass(env, context);
        custom.preparedType = retainClass(env, prepared);
        if (!custom.requestType || !custom.contextType || !custom.preparedType) return false;
        custom.declare = env->GetMethodID(custom.type, "declareElement", "(Lcom/tsuijunxi/markline/api/CustomElementRequest;)[Ljava/lang/String;");
        custom.prepare = env->GetMethodID(custom.type, "prepareElement", "(Lcom/tsuijunxi/markline/api/CustomElementRequest;Lcom/tsuijunxi/markline/api/CustomElementContext;)Lcom/tsuijunxi/markline/native_/plugin/NativePreparedCustomElement;");
        custom.builtinImage = env->GetMethodID(custom.type, "builtinImage", "(Ljava/util/Map;DD)Lcom/tsuijunxi/markline/native_/utils/IView;");
        custom.requestConstruct = env->GetMethodID(custom.requestType, "<init>", "(ILjava/lang/String;ILjava/util/Map;Ljava/lang/String;Ljava/lang/String;IIZ)V");
        custom.contextConstruct = env->GetMethodID(custom.contextType, "<init>", "([DLjava/lang/String;IIIJ)V");
        custom.dimensions = env->GetFieldID(custom.preparedType, "dimensions", "[D");
        custom.view = env->GetFieldID(custom.preparedType, "view", "Lcom/tsuijunxi/markline/native_/utils/IView;");
        custom.bitmap = env->GetFieldID(custom.preparedType, "bitmap", "Landroid/graphics/Bitmap;");
        custom.accessibilityText = env->GetFieldID(custom.preparedType, "accessibilityText", "Ljava/lang/String;");
        custom.foreground = env->GetFieldID(custom.type, "foregroundColor", "I");
        custom.background = env->GetFieldID(custom.type, "backgroundColor", "I");
        custom.rasterScale = env->GetFieldID(custom.type, "rasterScale", "D");
    }

    {
        LocalClass local(env, "java/util/HashMap");
        bindings.map.type = retainClass(env, local);
        if (!bindings.map.type) return false;
        bindings.map.construct = env->GetMethodID(bindings.map.type, "<init>", "()V");
        bindings.map.put = env->GetMethodID(bindings.map.type, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/api/MarklineParam");
        bindings.param.type = retainClass(env, local);
        if (!bindings.param.type) return false;
        bindings.param.getWidth = env->GetMethodID(bindings.param.type, "logicalMaxWidth", "()D");
        bindings.param.getFontSize = env->GetMethodID(bindings.param.type, "getTextSize", "()F");
        bindings.param.getFontStyle = env->GetMethodID(bindings.param.type, "getFontStyle", "()I");
        bindings.param.getLineHeightMultiple = env->GetMethodID(bindings.param.type, "getLineHeightMultiple", "()D");
        bindings.param.getAlignment = env->GetMethodID(bindings.param.type, "getAlignValue", "()I");
        bindings.param.getFontName = env->GetMethodID(bindings.param.type, "getFontName", "()Ljava/lang/String;");
        bindings.param.getEnableRTL = env->GetMethodID(bindings.param.type, "getEnableSemanticContentRightToLeft", "()Z");
        bindings.param.getEnableMath = env->GetMethodID(bindings.param.type, "getEnableMath", "()Z");
        bindings.param.getContent = env->GetMethodID(bindings.param.type, "getContent", "()Ljava/lang/String;");
        bindings.param.getLayoutStyle = env->GetMethodID(bindings.param.type, "getLayoutStyle", "()Lcom/tsuijunxi/markline/api/MarklineStyle;");
    }

    {
        LocalClass local(env, "com/tsuijunxi/markline/api/MarklineStyle");
        bindings.style.type = retainClass(env, local);
        if (!bindings.style.type) return false;
        bindings.style.tableBorderWidth = env->GetFieldID(bindings.style.type, "tableBorderWidth", "D");
        bindings.style.tableBorderColor = env->GetFieldID(bindings.style.type, "tableBorderColor", "I");
        bindings.style.tableHeaderBackgroundColor = env->GetFieldID(bindings.style.type, "tableHeaderBackgroundColor", "I");
        bindings.style.tableBackgroundColor = env->GetFieldID(bindings.style.type, "tableBackgroundColor", "I");
        bindings.style.tableCellInsets = env->GetFieldID(bindings.style.type, "tableCellInsets", "Lcom/tsuijunxi/markline/api/MarklineInsets;");
        bindings.style.quoteLeftRuleWidth = env->GetFieldID(bindings.style.type, "quoteLeftRuleWidth", "D");
        bindings.style.quoteLeftRuleBackgroundColor = env->GetFieldID(bindings.style.type, "quoteLeftRuleBackgroundColor", "I");
        bindings.style.quoteContentInsets = env->GetFieldID(bindings.style.type, "quoteContentInsets", "Lcom/tsuijunxi/markline/api/MarklineInsets;");
        bindings.style.quoteForegroundColor = env->GetFieldID(bindings.style.type, "quoteForegroundColor", "I");
        bindings.style.linkForegroundColor = env->GetFieldID(bindings.style.type, "linkForegroundColor", "I");
        bindings.style.codeBackgroundColor = env->GetFieldID(bindings.style.type, "codeBackgroundColor", "I");
        bindings.style.codeContentInsets = env->GetFieldID(bindings.style.type, "codeContentInsets", "Lcom/tsuijunxi/markline/api/MarklineInsets;");
        bindings.style.showsCodeBlockLineNumbers = env->GetFieldID(bindings.style.type, "showsCodeBlockLineNumbers", "Z");
        bindings.style.showsCodeBlockLanguage = env->GetFieldID(bindings.style.type, "showsCodeBlockLanguage", "Z");
        bindings.style.showsCodeBlockCopyButton = env->GetFieldID(bindings.style.type, "showsCodeBlockCopyButton", "Z");
        bindings.style.wrapsCodeBlockLines = env->GetFieldID(bindings.style.type, "wrapsCodeBlockLines", "Z");
#define ML_BIND_CODE_COLOR(kind, field, rgba) bindings.style.field = env->GetFieldID(bindings.style.type, #field, "I");
    MARKLINE_CODE_COLOR_FIELDS(ML_BIND_CODE_COLOR)
#undef ML_BIND_CODE_COLOR
        bindings.style.codeLineNumberColor = env->GetFieldID(bindings.style.type, "codeLineNumberColor", "I");
        bindings.style.listLeftPadding = env->GetFieldID(bindings.style.type, "listLeftPadding", "D");
        bindings.style.strikeThroughBorderWidth = env->GetFieldID(bindings.style.type, "strikeThroughBorderWidth", "D");
        bindings.style.strikeThroughColor = env->GetFieldID(bindings.style.type, "strikeThroughColor", "I");
        bindings.style.underlineBorderWidth = env->GetFieldID(bindings.style.type, "underlineBorderWidth", "D");
        bindings.style.underlineBottomPaddingFactor = env->GetFieldID(bindings.style.type, "underlineBottomPaddingFactor", "D");
        bindings.style.underlineColor = env->GetFieldID(bindings.style.type, "underlineColor", "I");
        LocalClass insets(env, "com/tsuijunxi/markline/api/MarklineInsets");
        if (!insets) return false;
        bindings.style.insetTop = env->GetFieldID(insets.get(), "top", "D");
        bindings.style.insetLeft = env->GetFieldID(insets.get(), "left", "D");
        bindings.style.insetBottom = env->GetFieldID(insets.get(), "bottom", "D");
        bindings.style.insetRight = env->GetFieldID(insets.get(), "right", "D");
    }

    return !env->ExceptionCheck();
}

bool JNIRuntime::initialize(JavaVM* vm) {
    if (!vm) return false;
    javaVm = vm;
    return loadBindings(environment(), mutableBindings());
}

} // namespace md

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
#if defined(DEBUG) && DEBUG
    __android_log_print(ANDROID_LOG_INFO, md::jni::logTag, "Load jni, initialize java methods...");
#endif
    return md::JNIRuntime::initialize(vm) ? JNI_VERSION_1_6 : JNI_ERR;
}
