//
//  jni_log.h
//  Markline
//
//  Created by tsuijunxi on 22/03/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MARKDOWN_JNI_LOG_H
#define MARKDOWN_JNI_LOG_H

#include <jni.h>
#include <android/log.h>
#include "DiagnosticConfig.h"
#define LOG_TAG "marklineNative"

#ifndef LOGD
#if MARKLINE_DEBUG_DIAGNOSTICS
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)
#else
#define LOGD(...) do {} while (false)
#endif
#endif

#ifndef LOGE
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#endif

#ifndef LOGI
#if MARKLINE_DEBUG_DIAGNOSTICS
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#else
#define LOGI(...) do {} while (false)
#endif
#endif

#endif //MARKDOWN_JNI_LOG_H
