//
//  AndroidEventBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef AndroidEventBridge_h
#define AndroidEventBridge_h

#include <jni.h>

namespace md {

class AndroidEventBridge final {
public:
    static jobject createActivateEvent(JNIEnv* env, jlong handle, float x, float y, int origin);
    static jobject createActivateEventForTarget(JNIEnv* env, jlong handle, int targetIdentifier, int origin);
    static jobject createSelectionEvent(JNIEnv* env, jlong handle, float anchorX, float anchorY, float focusX, float focusY, int phase, int origin);
    static jobject completeActivateEvent(JNIEnv* env, jlong handle, jobject event, int disposition);
    static jobject createSelectAllEvent(JNIEnv* env, jlong handle);
    static jobject findText(JNIEnv* env, jlong handle, jstring query, bool caseSensitive, int limit);
};

}

#endif
