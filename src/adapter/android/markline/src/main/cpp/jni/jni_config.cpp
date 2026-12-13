//
//  jni_config.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/6/19.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include <jni.h>
#include "CodeSyntaxColors.h"
#include "MLLayoutConfig.h"
#include "Color_Android.h"
#include "Insets.h"
#include "jni_helper.h"
#include "jni_def.h"
#include "JniScopedResource.h"
#include "LayoutEnvironment.h"

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetTableBorderColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setTableBorderColor(std::make_shared<md::Color_Android>(c));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetTableBorderWidth(JNIEnv*, jobject, jfloat width) {
    md::MLLayoutConfig::Instance().setTableBorderWidth(width);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineConfig_nSetTableCellInsets(
    JNIEnv*, jobject, jint top, jint left, jint bottom, jint right) {
    md::MLLayoutConfig::Instance().setTableCellInsets(std::make_shared<md::Insets>(top, left, bottom, right));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetQuoteLeftRuleBackgroundColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setQuoteLeftRuleBackgroundColor(std::make_shared<md::Color_Android>(c));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetQuoteLeftRuleWidth(JNIEnv*, jobject, jfloat width) {
    md::MLLayoutConfig::Instance().setQuoteLeftRuleWidth(width);
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetQuoteForegroundColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setQuoteForegroundColor(std::make_shared<md::Color_Android>(c));
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineConfig_nSetQuoteContentInsets(
    JNIEnv*, jobject, jint top, jint left, jint bottom, jint right) {
    md::MLLayoutConfig::Instance().setQuoteContentInsets(std::make_shared<md::Insets>(top, left, bottom, right));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetLinkForegroundColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setLinkForegroundColor(std::make_shared<md::Color_Android>(c));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetCodeBackgroundColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setCodeBackgroundColor(std::make_shared<md::Color_Android>(c));
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineConfig_nSetCodeContentInsets(
    JNIEnv*, jobject, jint top, jint left, jint bottom, jint right) {
    md::MLLayoutConfig::Instance().setCodeContentInsets(std::make_shared<md::Insets>(top, left, bottom, right));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetShowsCodeBlockLineNumbers(JNIEnv*, jobject, jboolean showsLineNumbers) {
    md::MLLayoutConfig::Instance().setShowsCodeBlockLineNumbers(showsLineNumbers == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetListLeftPadding(JNIEnv*, jobject, jfloat listLeftPadding) {
    md::MLLayoutConfig::Instance().setListLeftPadding(listLeftPadding);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineConfig_nSetStrikeThroughBorderWidth(
    JNIEnv*, jobject, jfloat strikeThroughBorderWidth) {
    md::MLLayoutConfig::Instance().setStrikeThroughBorderWidth(strikeThroughBorderWidth);
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetStrikeThroughColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setStrikeThroughColor(std::make_shared<md::Color_Android>(c));
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetUnderlineBorderWidth(JNIEnv*, jobject, jfloat underlineBorderWidth) {
    md::MLLayoutConfig::Instance().setUnderlineBorderWidth(underlineBorderWidth);
}

extern "C"
JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineConfig_nSetUnderlineBottomPaddingFactor(
    JNIEnv*, jobject, jfloat underlineBottomPaddingFactor) {
    md::MLLayoutConfig::Instance().setUnderlineBottomPaddingFactor(underlineBottomPaddingFactor);
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSetUnderlineColor(JNIEnv*, jobject, jint c) {
    md::MLLayoutConfig::Instance().setUnderlineColor(std::make_shared<md::Color_Android>(c));
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineConfig_nSnapshot(JNIEnv* env, jobject) {
    const auto style = md::MLLayoutConfig::Instance().snapshot();
    const auto& map = md::JNIRuntime::bindings().map;
    jobject result = env->NewObject(map.type, map.construct);
    md::JNIMapWriter writer(env, result);
    writer.putDouble("tableBorderWidth", style.tableBorderWidth);
    writer.putInt("tableHeaderBackgroundColor", style.tableHeaderBackgroundRGBA);
    writer.putInt("tableBackgroundColor", style.tableBackgroundRGBA);
    writer.putInt("tableBorderColor", style.tableBorderColor ? std::static_pointer_cast<md::Color_Android>(style.tableBorderColor)->argb : 0);
    writer.putDouble("tableCellInsetsTop", style.tableCellInsets.top);
    writer.putDouble("tableCellInsetsLeft", style.tableCellInsets.left);
    writer.putDouble("tableCellInsetsBottom", style.tableCellInsets.bottom);
    writer.putDouble("tableCellInsetsRight", style.tableCellInsets.right);
    writer.putDouble("quoteLeftRuleWidth", style.quoteRuleWidth);
    writer.putInt("quoteLeftRuleBackgroundColor", style.quoteRuleColor ? std::static_pointer_cast<md::Color_Android>(style.quoteRuleColor)->argb : 0);
    writer.putDouble("quoteContentInsetsTop", style.quoteContentInsets.top);
    writer.putDouble("quoteContentInsetsLeft", style.quoteContentInsets.left);
    writer.putDouble("quoteContentInsetsBottom", style.quoteContentInsets.bottom);
    writer.putDouble("quoteContentInsetsRight", style.quoteContentInsets.right);
    writer.putInt("quoteForegroundColor", style.quoteForegroundColor ? std::static_pointer_cast<md::Color_Android>(style.quoteForegroundColor)->argb : 0);
    writer.putInt("linkForegroundColor", style.linkForegroundColor ? std::static_pointer_cast<md::Color_Android>(style.linkForegroundColor)->argb : 0);
    writer.putInt("codeBackgroundColor", style.codeBackgroundColor ? std::static_pointer_cast<md::Color_Android>(style.codeBackgroundColor)->argb : 0);
    writer.putDouble("codeContentInsetsTop", style.codeContentInsets.top);
    writer.putDouble("codeContentInsetsLeft", style.codeContentInsets.left);
    writer.putDouble("codeContentInsetsBottom", style.codeContentInsets.bottom);
    writer.putDouble("codeContentInsetsRight", style.codeContentInsets.right);
    writer.putBoolean("showsCodeBlockLineNumbers", style.showsCodeBlockLineNumbers);
    writer.putBoolean("showsCodeBlockLanguage", style.showsCodeBlockLanguage);
    writer.putBoolean("showsCodeBlockCopyButton", style.showsCodeBlockCopyButton);
    writer.putBoolean("wrapsCodeBlockLines", style.wrapsCodeBlockLines);
#define ML_WRITE_CODE_COLOR(kind, field, rgba) writer.putInt(#field, style.codeTokenColors[static_cast<size_t>(md::CodeTokenKind::kind)]);
    MARKLINE_CODE_COLOR_FIELDS(ML_WRITE_CODE_COLOR)
#undef ML_WRITE_CODE_COLOR
    writer.putInt("codeLineNumberColor", style.codeLineNumberRGBA);
    writer.putDouble("listLeftPadding", style.listLeftPadding);
    writer.putDouble("strikeThroughBorderWidth", style.strikeThroughWidth);
    writer.putInt("strikeThroughColor", style.strikeThroughColor ? std::static_pointer_cast<md::Color_Android>(style.strikeThroughColor)->argb : 0);
    writer.putDouble("underlineBorderWidth", style.underlineWidth);
    writer.putDouble("underlineBottomPaddingFactor", style.underlineBottomPaddingFactor);
    writer.putInt("underlineColor", style.underlineColor ? std::static_pointer_cast<md::Color_Android>(style.underlineColor)->argb : 0);
    return result;
}
