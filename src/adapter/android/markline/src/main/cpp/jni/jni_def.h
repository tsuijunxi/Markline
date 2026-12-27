//
//  jni_def.h
//  Markline
//
//  Created by tsuijunxi on 22/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MARKLINE_JNI_DEF_H
#define MARKLINE_JNI_DEF_H

#include <jni.h>
#include "CodeSyntaxColors.h"

namespace md {

struct JNIRectBindings final {
    jfieldID x = nullptr;
    jfieldID y = nullptr;
    jfieldID width = nullptr;
    jfieldID height = nullptr;
};

struct JNITextLayoutBindings final {
    jclass type = nullptr;
    jmethodID getBounds = nullptr;
};

struct JNIFontBindings final {
    jclass type = nullptr;
    jmethodID createFromName = nullptr;
};

struct JNIFontAssetBindings final {
    jmethodID systemBuffer = nullptr;
    jclass type = nullptr;
    jmethodID read = nullptr;
};

struct JNIGraphicsBindings final {
    jclass type = nullptr;
    jmethodID record = nullptr;
    jmethodID setColor = nullptr;
    jfieldID playbackTextOpacity = nullptr;
    jmethodID drawStyledText = nullptr;
    jmethodID drawGlyphPathCommands = nullptr;
    jmethodID drawRetainedGlyphs = nullptr;
    jmethodID beginTextRenderTransaction = nullptr;
    jmethodID commitTextRenderTransaction = nullptr;
    jmethodID discardTextRenderTransaction = nullptr;
    jmethodID getTextRenderViewportWidth = nullptr;
    jmethodID getTextRenderClip = nullptr;
};

struct JNICustomViewBindings final {
    jclass type = nullptr, requestType = nullptr, contextType = nullptr, preparedType = nullptr;
    jmethodID declare = nullptr, prepare = nullptr, builtinImage = nullptr;
    jmethodID requestConstruct = nullptr, contextConstruct = nullptr;
    jfieldID dimensions = nullptr, view = nullptr, bitmap = nullptr, accessibilityText = nullptr;
    jfieldID foreground = nullptr, background = nullptr, rasterScale = nullptr;
};

struct JNIMapBindings final {
    jclass type = nullptr;
    jmethodID construct = nullptr;
    jmethodID put = nullptr;
};

struct JNIStyleBindings final {
    jclass type = nullptr;
    jfieldID tableBorderWidth = nullptr;
    jfieldID tableBorderColor = nullptr;
    jfieldID tableHeaderBackgroundColor = nullptr;
    jfieldID tableBackgroundColor = nullptr;
    jfieldID tableCellInsets = nullptr;
    jfieldID quoteLeftRuleWidth = nullptr;
    jfieldID quoteLeftRuleBackgroundColor = nullptr;
    jfieldID quoteContentInsets = nullptr;
    jfieldID quoteForegroundColor = nullptr;
    jfieldID linkForegroundColor = nullptr;
    jfieldID codeBackgroundColor = nullptr;
    jfieldID codeContentInsets = nullptr;
    jfieldID showsCodeBlockLineNumbers = nullptr;
    jfieldID showsCodeBlockLanguage = nullptr;
    jfieldID showsCodeBlockCopyButton = nullptr;
    jfieldID wrapsCodeBlockLines = nullptr;
#define ML_CODE_COLOR_BINDING(kind, field, rgba) jfieldID field = nullptr;
    MARKLINE_CODE_COLOR_FIELDS(ML_CODE_COLOR_BINDING)
#undef ML_CODE_COLOR_BINDING
    jfieldID codeLineNumberColor = nullptr;
    jfieldID listLeftPadding = nullptr;
    jfieldID strikeThroughBorderWidth = nullptr;
    jfieldID strikeThroughColor = nullptr;
    jfieldID underlineBorderWidth = nullptr;
    jfieldID underlineBottomPaddingFactor = nullptr;
    jfieldID underlineColor = nullptr;
    jfieldID insetTop = nullptr;
    jfieldID insetLeft = nullptr;
    jfieldID insetBottom = nullptr;
    jfieldID insetRight = nullptr;
};

struct JNIParamBindings final {
    jclass type = nullptr;
    jmethodID getWidth = nullptr;
    jmethodID getFontSize = nullptr;
    jmethodID getFontStyle = nullptr;
    jmethodID getLineHeightMultiple = nullptr;
    jmethodID getAlignment = nullptr;
    jmethodID getFontName = nullptr;
    jmethodID getEnableRTL = nullptr;
    jmethodID getEnableMath = nullptr;
    jmethodID getContent = nullptr;
    jmethodID getLayoutStyle = nullptr;
};

struct JNIBindings final {
    JNIRectBindings rect;
    JNITextLayoutBindings textLayout;
    JNIFontBindings font;
    JNIFontAssetBindings fontAsset;
    JNIGraphicsBindings graphics;
    JNICustomViewBindings customView;
    JNIMapBindings map;
    JNIParamBindings param;
    JNIStyleBindings style;
};

class JNIRuntime final {
public:
    static bool initialize(JavaVM* vm);
    static JNIEnv* environment();
    static const JNIBindings& bindings();

private:
    static bool loadBindings(JNIEnv* env, JNIBindings& bindings);
    static JNIBindings& mutableBindings();
};

} // namespace md

#endif // MARKLINE_JNI_DEF_H
