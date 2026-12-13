//
//  AndroidEventBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidEventBridge.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

#include "AndroidDocumentHandleRegistry.h"
#include "RenderDocument.h"
#include "JniScopedResource.h"
#include "ActivateEvent.h"
#include "DefaultAction.h"
#include "SelectionEvent.h"
#include "jni_def.h"
#include "jni_helper.h"

namespace md {

class AndroidEventCodec final {
public:
    static EventOrigin coreOrigin(int code) {
        return code >= static_cast<int>(EventOrigin::Touch) && code <= static_cast<int>(EventOrigin::Programmatic)
            ? static_cast<EventOrigin>(code) : EventOrigin::Programmatic;
    }

    static EventDisposition coreDisposition(int code) {
        return code >= static_cast<int>(EventDisposition::Continue) && code <= static_cast<int>(EventDisposition::Handled)
            ? static_cast<EventDisposition>(code) : EventDisposition::Continue;
    }

    static jobject toJava(JNIEnv* env, const ActivateEvent& event) {
        JniScopedLocalRef<jclass> pointType(env, env->FindClass("com/tsuijunxi/markline/api/MarklineEventPoint"));
        JniScopedLocalRef<jclass> eventType(env, env->FindClass("com/tsuijunxi/markline/api/MarklineActivateEvent"));
        if (!pointType.get() || !eventType.get()) return nullptr;
        const jmethodID pointConstruct = env->GetMethodID(pointType.get(), "<init>", "(FF)V");
        const jmethodID eventConstruct = env->GetMethodID(eventType.get(), "<init>", "(JJLcom/tsuijunxi/markline/api/MarklineEventOrigin;Lcom/tsuijunxi/markline/api/MarklineEventPoint;Lcom/tsuijunxi/markline/api/MarklineEventTarget;)V");
        JniScopedLocalRef<jobject> origin(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineEventOrigin", static_cast<int>(event.origin())));
        JniScopedLocalRef<jobject> point(env, pointConstruct ? env->NewObject(pointType.get(), pointConstruct, static_cast<jfloat>(event.documentPoint().x()), static_cast<jfloat>(event.documentPoint().y())) : nullptr);
        JniScopedLocalRef<jobject> target(env, toJava(env, event.target()));
        if (!eventConstruct || !origin.get() || !point.get() || !target.get()) return nullptr;
        return env->NewObject(eventType.get(), eventConstruct, static_cast<jlong>(event.sequence()), static_cast<jlong>(event.documentGeneration()), origin.get(), point.get(), target.get());
    }

    static jobject toJava(JNIEnv* env, const SelectionEvent& event) {
        JniScopedLocalRef<jclass> pointType(env, env->FindClass("com/tsuijunxi/markline/api/MarklineEventPoint"));
        JniScopedLocalRef<jclass> eventType(env, env->FindClass("com/tsuijunxi/markline/api/MarklineSelectionEvent"));
        if (!pointType.get() || !eventType.get()) return nullptr;
        const jmethodID pointConstruct = env->GetMethodID(pointType.get(), "<init>", "(FF)V");
        const jmethodID eventConstruct = env->GetMethodID(eventType.get(), "<init>", "(JJLcom/tsuijunxi/markline/api/MarklineEventOrigin;Lcom/tsuijunxi/markline/api/MarklineSelectionPhase;Lcom/tsuijunxi/markline/api/MarklineEventPoint;Lcom/tsuijunxi/markline/api/MarklineEventPoint;IILjava/lang/String;Lcom/tsuijunxi/markline/api/MarklineSelectionSnapshot;)V");
        JniScopedLocalRef<jobject> origin(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineEventOrigin", static_cast<int>(event.origin())));
        JniScopedLocalRef<jobject> phase(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineSelectionPhase", static_cast<int>(event.phase())));
        JniScopedLocalRef<jobject> anchor(env, pointConstruct ? env->NewObject(pointType.get(), pointConstruct, static_cast<jfloat>(event.anchorPoint().x()), static_cast<jfloat>(event.anchorPoint().y())) : nullptr);
        JniScopedLocalRef<jobject> focus(env, pointConstruct ? env->NewObject(pointType.get(), pointConstruct, static_cast<jfloat>(event.focusPoint().x()), static_cast<jfloat>(event.focusPoint().y())) : nullptr);
        JniScopedLocalRef<jstring> selectedText(env, JNIValueBridge::toJavaString(env, event.selectedText()));
        JniScopedLocalRef<jobject> snapshot(env, toJava(env, event.snapshot()));
        if (!eventConstruct || !origin.get() || !phase.get() || !anchor.get() || !focus.get() || !selectedText.get() || !snapshot.get()) return nullptr;
        return env->NewObject(eventType.get(), eventConstruct, static_cast<jlong>(event.sequence()), static_cast<jlong>(event.documentGeneration()), origin.get(), phase.get(), anchor.get(), focus.get(), event.sourceRange().start, event.sourceRange().end, selectedText.get(), snapshot.get());
    }

    static jobject toJava(JNIEnv* env, const DefaultActionDecision& decision) {
        JniScopedLocalRef<jclass> type(env, env->FindClass("com/tsuijunxi/markline/api/MarklineDefaultActionDecision"));
        if (!type.get()) return nullptr;
        const jmethodID construct = env->GetMethodID(type.get(), "<init>", "(Lcom/tsuijunxi/markline/api/MarklineDefaultActionStatus;Lcom/tsuijunxi/markline/api/MarklineDefaultActionKind;Lcom/tsuijunxi/markline/api/MarklineEventTarget;Z)V");
        JniScopedLocalRef<jobject> status(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineDefaultActionStatus", static_cast<int>(decision.status())));
        JniScopedLocalRef<jobject> kind(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineDefaultActionKind", static_cast<int>(decision.action().kind())));
        JniScopedLocalRef<jobject> target(env, toJava(env, decision.action().target()));
        if (!construct || !status.get() || !kind.get() || !target.get()) return nullptr;
        return env->NewObject(type.get(), construct, status.get(), kind.get(), target.get(), decision.shouldExecute() ? JNI_TRUE : JNI_FALSE);
    }

    static bool fromJava(JNIEnv* env, jobject value, ActivateEvent& output) {
        if (!value) return false;
        JniScopedLocalRef<jclass> eventType(env, env->GetObjectClass(value));
        if (!eventType.get()) return false;
        const jmethodID getSequence = env->GetMethodID(eventType.get(), "getSequence", "()J");
        const jmethodID getGeneration = env->GetMethodID(eventType.get(), "getDocumentGeneration", "()J");
        const jmethodID getOrigin = env->GetMethodID(eventType.get(), "getOrigin", "()Lcom/tsuijunxi/markline/api/MarklineEventOrigin;");
        const jmethodID getPoint = env->GetMethodID(eventType.get(), "getDocumentPoint", "()Lcom/tsuijunxi/markline/api/MarklineEventPoint;");
        const jmethodID getTarget = env->GetMethodID(eventType.get(), "getTarget", "()Lcom/tsuijunxi/markline/api/MarklineEventTarget;");
        if (!getSequence || !getGeneration || !getOrigin || !getPoint || !getTarget) return false;
        JniScopedLocalRef<jobject> origin(env, env->CallObjectMethod(value, getOrigin));
        JniScopedLocalRef<jobject> point(env, env->CallObjectMethod(value, getPoint));
        JniScopedLocalRef<jobject> target(env, env->CallObjectMethod(value, getTarget));
        if (!point.get() || !target.get()) return false;

        JniScopedLocalRef<jclass> pointType(env, env->GetObjectClass(point.get()));
        JniScopedLocalRef<jclass> targetType(env, env->GetObjectClass(target.get()));
        const jmethodID getX = env->GetMethodID(pointType.get(), "getX", "()F");
        const jmethodID getY = env->GetMethodID(pointType.get(), "getY", "()F");
        const jmethodID getIdentifier = env->GetMethodID(targetType.get(), "getIdentifier", "()I");
        const jmethodID getParentIdentifier = env->GetMethodID(targetType.get(), "getParentIdentifier", "()I");
        const jmethodID getRole = env->GetMethodID(targetType.get(), "getRole", "()Lcom/tsuijunxi/markline/api/MarklineEventTargetRole;");
        const jmethodID getSourceStart = env->GetMethodID(targetType.get(), "getSourceStart", "()I");
        const jmethodID getSourceEnd = env->GetMethodID(targetType.get(), "getSourceEnd", "()I");
        const jmethodID getUrl = env->GetMethodID(targetType.get(), "getUrl", "()Ljava/lang/String;");
        const jmethodID getLabel = env->GetMethodID(targetType.get(), "getLabel", "()Ljava/lang/String;");
        const jmethodID getTaskMark = env->GetMethodID(targetType.get(), "getTaskMark", "()Ljava/lang/String;");
        if (!getX || !getY || !getIdentifier || !getParentIdentifier || !getRole || !getSourceStart || !getSourceEnd || !getUrl || !getLabel || !getTaskMark) return false;
        JniScopedLocalRef<jobject> role(env, env->CallObjectMethod(target.get(), getRole));
        JniScopedLocalRef<jstring> url(env, static_cast<jstring>(env->CallObjectMethod(target.get(), getUrl)));
        JniScopedLocalRef<jstring> label(env, static_cast<jstring>(env->CallObjectMethod(target.get(), getLabel)));
        JniScopedLocalRef<jstring> taskMark(env, static_cast<jstring>(env->CallObjectMethod(target.get(), getTaskMark)));
        const int roleCode = enumCode(env, role.get());
        if (roleCode < static_cast<int>(HitRegionRoleNone) || roleCode > static_cast<int>(HitRegionRoleTask)) return false;
        EventTarget coreTarget(env->CallIntMethod(target.get(), getIdentifier), env->CallIntMethod(target.get(), getParentIdentifier), static_cast<HitRegionRole>(roleCode), {env->CallIntMethod(target.get(), getSourceStart), env->CallIntMethod(target.get(), getSourceEnd)}, JNIValueBridge::toString(env, url.get()), JNIValueBridge::toString(env, label.get()), JNIValueBridge::toString(env, taskMark.get()));
        output = ActivateEvent(static_cast<uint64_t>(env->CallLongMethod(value, getSequence)), static_cast<uint64_t>(env->CallLongMethod(value, getGeneration)), coreOrigin(enumCode(env, origin.get())), EventPoint(env->CallFloatMethod(point.get(), getX), env->CallFloatMethod(point.get(), getY)), std::move(coreTarget));
        return !jniExceptionPendingAndClear(env);
    }

    static jobject toJava(JNIEnv* env, const std::vector<SelectionSnapshot>& matches) {
        JniScopedLocalRef<jclass> type(env, env->FindClass("java/util/ArrayList"));
        if (!type.get()) return nullptr;
        const auto init = env->GetMethodID(type.get(), "<init>", "()V");
        const auto add = env->GetMethodID(type.get(), "add", "(Ljava/lang/Object;)Z");
        if (!init || !add) return nullptr;
        JniScopedLocalRef<jobject> list(env, env->NewObject(type.get(), init));
        if (!list.get()) return nullptr;
        for (const auto& match : matches) {
            JniScopedLocalRef<jobject> value(env, toJava(env, match));
            if (value.get()) env->CallBooleanMethod(list.get(), add, value.get());
        }
        return list.release();
    }

private:
    static jobject toJava(JNIEnv* env, const FrameRect& rect, SourceRange sourceRange, const std::string& blockContainerIdentifier) {
        JniScopedLocalRef<jclass> type(env, env->FindClass("com/tsuijunxi/markline/api/MarklineSelectionRect"));
        if (!type.get()) return nullptr;
        const jmethodID construct = env->GetMethodID(type.get(), "<init>", "(FFFFIILjava/lang/String;)V");
        JniScopedLocalRef<jstring> host(env, JNIValueBridge::toJavaString(env, blockContainerIdentifier));
        if (!construct || !host.get()) return nullptr;
        return env->NewObject(type.get(), construct, static_cast<jfloat>(rect.x), static_cast<jfloat>(rect.y), static_cast<jfloat>(rect.width), static_cast<jfloat>(rect.height), sourceRange.isValid() ? sourceRange.start : -1, sourceRange.isValid() ? sourceRange.end : -1, host.get());
    }

    static jobject toJava(JNIEnv* env, const SelectionPosition& position) {
        JniScopedLocalRef<jclass> type(env, env->FindClass("com/tsuijunxi/markline/api/MarklineSelectionPosition"));
        if (!type.get()) return nullptr;
        const jmethodID construct = env->GetMethodID(type.get(), "<init>", "(ILcom/tsuijunxi/markline/api/MarklineTextAffinity;Lcom/tsuijunxi/markline/api/MarklineSelectionRect;Ljava/lang/String;ZLjava/lang/String;I)V");
        JniScopedLocalRef<jobject> affinity(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineTextAffinity", static_cast<int>(position.affinity)));
        JniScopedLocalRef<jobject> caret(env, toJava(env, position.caretRect, {}, position.blockContainerId));
        JniScopedLocalRef<jstring> host(env, JNIValueBridge::toJavaString(env, position.blockContainerId));
        if (!construct || !affinity.get() || !caret.get() || !host.get()) return nullptr;
        JniScopedLocalRef<jstring> region(env, JNIValueBridge::toJavaString(env, position.sourceRegionIdentifier));
        return env->NewObject(type.get(), construct, position.sourceOffset, affinity.get(), caret.get(), host.get(), position.rightToLeft ? JNI_TRUE : JNI_FALSE, region.get(), position.sourceRegionOffset);
    }

    static jobject toJava(JNIEnv* env, const SelectionSnapshot& snapshot) {
        JniScopedLocalRef<jclass> listType(env, env->FindClass("java/util/ArrayList"));
        JniScopedLocalRef<jclass> snapshotType(env, env->FindClass("com/tsuijunxi/markline/api/MarklineSelectionSnapshot"));
        if (!listType.get() || !snapshotType.get()) return nullptr;
        const jmethodID listConstruct = env->GetMethodID(listType.get(), "<init>", "()V");
        const jmethodID listAdd = env->GetMethodID(listType.get(), "add", "(Ljava/lang/Object;)Z");
        const jmethodID snapshotConstruct = env->GetMethodID(snapshotType.get(), "<init>", "(IILjava/lang/String;Ljava/util/List;Lcom/tsuijunxi/markline/api/MarklineSelectionPosition;Lcom/tsuijunxi/markline/api/MarklineSelectionPosition;Z)V");
        JniScopedLocalRef<jobject> fragments(env, listConstruct ? env->NewObject(listType.get(), listConstruct) : nullptr);
        if (!listAdd || !snapshotConstruct || !fragments.get()) return nullptr;
        for (const SelectionFragment& fragment : snapshot.fragments) {
            JniScopedLocalRef<jobject> value(env, toJava(env, fragment.rect, fragment.sourceRange, fragment.blockContainerId));
            if (value.get()) env->CallBooleanMethod(fragments.get(), listAdd, value.get());
        }
        JniScopedLocalRef<jstring> selectedText(env, JNIValueBridge::toJavaString(env, snapshot.selectedText));
        JniScopedLocalRef<jobject> start(env, toJava(env, snapshot.startPosition));
        JniScopedLocalRef<jobject> end(env, toJava(env, snapshot.endPosition));
        if (!selectedText.get() || !start.get() || !end.get()) return nullptr;
        return env->NewObject(snapshotType.get(), snapshotConstruct, snapshot.sourceRange.start, snapshot.sourceRange.end, selectedText.get(), fragments.get(), start.get(), end.get(), snapshot.backward ? JNI_TRUE : JNI_FALSE);
    }

    static jobject enumValue(JNIEnv* env, const char* className, int value) {
        JniScopedLocalRef<jclass> type(env, env->FindClass(className));
        if (!type.get()) return nullptr;
        const std::string signature = std::string("(I)L") + className + ";";
        const jmethodID method = env->GetStaticMethodID(type.get(), "fromNative", signature.c_str());
        return method ? env->CallStaticObjectMethod(type.get(), method, static_cast<jint>(value)) : nullptr;
    }

    static int enumCode(JNIEnv* env, jobject value) {
        if (!value) return -1;
        JniScopedLocalRef<jclass> type(env, env->GetObjectClass(value));
        const jmethodID method = type.get() ? env->GetMethodID(type.get(), "getNativeValue", "()I") : nullptr;
        return method ? env->CallIntMethod(value, method) : -1;
    }

    static jstring nullableString(JNIEnv* env, const std::string& value) {
        return value.empty() ? nullptr : JNIValueBridge::toJavaString(env, value);
    }

    static jobject toJava(JNIEnv* env, const EventTarget& target) {
        JniScopedLocalRef<jclass> type(env, env->FindClass("com/tsuijunxi/markline/api/MarklineEventTarget"));
        if (!type.get()) return nullptr;
        const jmethodID construct = env->GetMethodID(type.get(), "<init>", "(IILcom/tsuijunxi/markline/api/MarklineEventTargetRole;IILjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
        JniScopedLocalRef<jobject> role(env, enumValue(env, "com/tsuijunxi/markline/api/MarklineEventTargetRole", static_cast<int>(target.role())));
        JniScopedLocalRef<jstring> url(env, nullableString(env, target.url()));
        JniScopedLocalRef<jstring> label(env, nullableString(env, target.label()));
        JniScopedLocalRef<jstring> taskMark(env, nullableString(env, target.taskMark()));
        if (!construct || !role.get()) return nullptr;
        return env->NewObject(type.get(), construct, target.identifier(), target.parentIdentifier(), role.get(), target.sourceRange().start, target.sourceRange().end, url.get(), label.get(), taskMark.get());
    }
};

jobject AndroidEventBridge::createActivateEvent(JNIEnv* env, jlong handle, float x, float y, int origin) {
    const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
    const std::shared_ptr<const ActivateEvent> event = document ? document->createActivateEvent(x, y, AndroidEventCodec::coreOrigin(origin)) : nullptr;
    return event ? AndroidEventCodec::toJava(env, *event) : nullptr;
}

jobject AndroidEventBridge::createActivateEventForTarget(JNIEnv* env, jlong handle, int targetIdentifier, int origin) {
    const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
    const std::shared_ptr<const ActivateEvent> event = document ? document->createActivateEventForTarget(targetIdentifier, AndroidEventCodec::coreOrigin(origin)) : nullptr;
    return event ? AndroidEventCodec::toJava(env, *event) : nullptr;
}

jobject AndroidEventBridge::createSelectionEvent(JNIEnv* env, jlong handle, float anchorX, float anchorY, float focusX, float focusY, int phase, int origin) {
    const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
    const int boundedPhase = std::max(0, std::min(phase, 3));
    const std::shared_ptr<const SelectionEvent> event = document ? document->createSelectionEvent(anchorX, anchorY, focusX, focusY, static_cast<SelectionPhase>(boundedPhase), AndroidEventCodec::coreOrigin(origin)) : nullptr;
    return event ? AndroidEventCodec::toJava(env, *event) : nullptr;
}

jobject AndroidEventBridge::completeActivateEvent(JNIEnv* env, jlong handle, jobject javaEvent, int disposition) {
    const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
    ActivateEvent event(0, 0, EventOrigin::Programmatic, EventPoint(), EventTarget());
    if (!document || !AndroidEventCodec::fromJava(env, javaEvent, event)) return nullptr;
    return AndroidEventCodec::toJava(env, document->completeActivateEvent(event, AndroidEventCodec::coreDisposition(disposition)));
}

jobject AndroidEventBridge::createSelectAllEvent(JNIEnv* env, jlong handle) {
    const auto document = AndroidDocumentHandleRegistry::acquire(handle);
    const auto event = document ? document->createSelectAllEvent() : nullptr;
    return event ? AndroidEventCodec::toJava(env, *event) : nullptr;
}

jobject AndroidEventBridge::findText(JNIEnv* env, jlong handle, jstring query, bool caseSensitive, int limit) {
    const auto document = AndroidDocumentHandleRegistry::acquire(handle);
    const auto matches = document && limit > 0 ? document->findText(JNIValueBridge::toString(env, query), caseSensitive, static_cast<size_t>(limit)) : std::vector<SelectionSnapshot>();
    return AndroidEventCodec::toJava(env, matches);
}

}
