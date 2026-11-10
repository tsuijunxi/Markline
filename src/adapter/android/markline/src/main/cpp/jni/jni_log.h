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
#define __JNI_DEBUG
#define LOG_TAG "marklineNative"

#ifndef LOGD
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)
#endif

#ifndef LOGE
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#endif

#ifndef LOGI
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#endif

#endif //MARKDOWN_JNI_LOG_H
