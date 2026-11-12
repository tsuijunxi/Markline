//
//  jni_helper.h
//  Markline
//
//  Created by tsuijunxi on 22/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MARKDOWN_JNI_HELPER_H
#define MARKDOWN_JNI_HELPER_H

#include <string>
#include <vector>
#include <jni.h>
#include "SyntaxNode.h"
#include "ImageSyntaxNode.h"

namespace md {

struct MarkdownLayoutStyle;

class JNIValueBridge final {
public:
    static jstring toJavaString(JNIEnv* env, const std::string& value);
    static std::string toString(JNIEnv* env, jstring value);
    static std::shared_ptr<md::MLBuildParam> buildParam(jobject param);
    static std::string buildContent(jobject param);
    static std::shared_ptr<const MarkdownLayoutStyle> layoutStyle(jobject param);
    static jobject toJavaMap(const std::map<std::string, std::string>& values);
    static void reportParseError(const std::string& content, const std::string& errorMessage);

private:
    static void appendUtf8(std::string& output, uint32_t codePoint);
};

class JNIMapWriter final {
public:
    JNIMapWriter(JNIEnv* env, jobject map) : env_(env), map_(map) {}

    void putFloat(const std::string& key, float value) const;
    void putDouble(const std::string& key, double value) const;
    void putInt(const std::string& key, int value) const;
    void putBoolean(const std::string& key, bool value) const;
    void putLong(const std::string& key, jlong value) const;
    void putString(const std::string& key, const std::string& value) const;
    void putStringArray(const std::string& key, const std::vector<std::string>& values) const;
    void putIntArray(const std::string& key, const std::vector<int>& values) const;
    void putDoubleArray(const std::string& key, const std::vector<double>& values) const;

private:
    void putObject(const std::string& key, jobject value) const;

    JNIEnv* env_ = nullptr;
    jobject map_ = nullptr;
};

} // namespace md

#endif //MARKDOWN_JNI_HELPER_H
