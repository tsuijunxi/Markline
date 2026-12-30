//
//  jni_document.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//


#include <cstdint>
#include <cmath>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include <unordered_set>

#include <jni.h>

#include "AndroidEventBridge.h"
#include "AndroidDocumentHandleRegistry.h"
#include "RenderDocument.h"
#include "JniScopedResource.h"
#include "BlockContainerMountSpec.h"
#include "RenderPlan.h"
#include "RecordingPolicy.h"
#include "RenderSnapshot.h"
#include "RenderTree.h"
#include "Graphics2D_Android.h"
#include "View_Android.h"
#include "CustomElementView.h"
#include "ActivateEvent.h"
#include "DefaultAction.h"
#include "jni_def.h"
#include "jni_helper.h"

namespace md {

class BlockContainerMountTarget_Android final : public BlockContainerMountTarget {
public:
    explicit BlockContainerMountTarget_Android(JNIEnv* env) : env_(env), list_(env) {
        JniScopedLocalRef<jclass> listClass(env_, env_ ? env_->FindClass("java/util/ArrayList") : nullptr);
        if (!listClass.get()) return;
        listAdd_ = env_->GetMethodID(listClass.get(), "add", "(Ljava/lang/Object;)Z");
        const jmethodID listInit = env_->GetMethodID(listClass.get(), "<init>", "()V");
        if (listInit) list_.reset(env_->NewObject(listClass.get(), listInit));
    }

    void beginMount(size_t) override {}

    void mountContainer(size_t index, const BlockContainerMountSpec& spec, const std::shared_ptr<const RenderPlan>&, const std::shared_ptr<const RenderPlan>&) override {
        if (!list_.get() || !listAdd_) return;
        const JNIMapBindings& mapBindings = JNIRuntime::bindings().map;
        JniScopedLocalRef<jobject> map(env_, env_->NewObject(mapBindings.type, mapBindings.construct));
        if (!map.get()) return;
        const JNIMapWriter writer(env_, map.get());
        writer.putInt("index", static_cast<int>(index));
        writer.putString("identifier", spec.identifier);
        writer.putInt("kind", static_cast<int>(spec.kind));
        writer.putFloat("x", static_cast<float>(spec.frame.x));
        writer.putFloat("y", static_cast<float>(spec.frame.y));
        writer.putFloat("viewportWidth", static_cast<float>(spec.viewport.viewportRect.width));
        writer.putFloat("viewportHeight", static_cast<float>(spec.viewport.viewportRect.height));
        writer.putFloat("contentWidth", static_cast<float>(spec.viewport.contentRect.width));
        writer.putFloat("contentHeight", static_cast<float>(spec.viewport.contentRect.height));
        writer.putFloat("offsetX", static_cast<float>(spec.viewport.offset.x));
        writer.putFloat("offsetY", static_cast<float>(spec.viewport.offset.y));
        writer.putBoolean("horizontallyScrollable", spec.viewport.horizontallyScrollable());
        writer.putBoolean("verticallyScrollable", spec.viewport.verticallyScrollable());
        writer.putFloat("pinnedLeadingWidth", static_cast<float>(spec.pinnedLeadingWidth));
        writer.putFloat("headerHeight", static_cast<float>(spec.headerHeight));
        writer.putBoolean("showsCodeLanguage", spec.showsCodeLanguage);
        writer.putBoolean("showsCodeCopyButton", spec.showsCodeCopyButton);
        writer.putString("codeLanguage", spec.codeLanguage);
        writer.putString("codeText", spec.codeText());
        env_->CallBooleanMethod(list_.get(), listAdd_, map.get());
    }

    void endMount() override {}

    jobject release() { return list_.release(); }

private:
    JNIEnv* env_ = nullptr;
    JniScopedLocalRef<jobject> list_;
    jmethodID listAdd_ = nullptr;
};

class AndroidBlockContainerBridge final {
public:
    static bool paintMain(const std::shared_ptr<RenderDocument>& document, jobject graphics, int x, int y, int apiLevel, uint32_t foregroundRGBA) {
        if (!document || !graphics) return false;
        const auto plan = document->getMainRenderPlan();
        Graphics2D_Android canvas(graphics, apiLevel);
        canvas.setColor(std::make_shared<Color_Android>(foregroundRGBA));
        if (!plan) return false;
        const auto result = canvas.paint(plan, x, y);
        return result.publishable;
    }

    static bool paintHost(const std::shared_ptr<RenderDocument>& document, size_t index, jobject graphics, int apiLevel, uint32_t foregroundRGBA, bool pinned, BlockPaintLayer layer) {
        if (!document || !graphics) return false;
        const auto plan = document->getBlockContainerPlaybackPlan(index, pinned, layer);
        Graphics2D_Android canvas(graphics, apiLevel);
        canvas.setColor(std::make_shared<Color_Android>(foregroundRGBA));
        return plan && canvas.paint(plan).publishable;
    }

    static jobject describe(JNIEnv* env, const std::shared_ptr<RenderDocument>& document) {
        BlockContainerMountTarget_Android target(env);
        if (document) document->mountBlockContainers(target);
        return target.release();
    }
};

class AndroidDocumentPaintBridge final {
public:
    static bool paint(jlong handle, jobject graphics, int x, int y, int apiLevel, uint32_t foregroundRGBA) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        if (!document || !graphics) return false;
        const auto plan = document->renderPlan();
        Graphics2D_Android canvas(graphics, apiLevel);
        canvas.setColor(std::make_shared<Color_Android>(foregroundRGBA));
        return plan && canvas.paint(plan, x, y).publishable;
    }

    static bool paintMain(jlong handle, jobject graphics, int x, int y, int apiLevel, uint32_t foregroundRGBA) {
        return AndroidBlockContainerBridge::paintMain(AndroidDocumentHandleRegistry::acquire(handle), graphics, x, y, apiLevel, foregroundRGBA);
    }

    static bool paintBlockContainer(jlong handle, int index, jobject graphics, int apiLevel, uint32_t foregroundRGBA, bool pinned, BlockPaintLayer layer) {
        if (index < 0) return false;
        return AndroidBlockContainerBridge::paintHost(AndroidDocumentHandleRegistry::acquire(handle), static_cast<size_t>(index), graphics, apiLevel, foregroundRGBA, pinned, layer);
    }
};

class AndroidDocumentQueryBridge final {
public:
    static int width(jlong handle) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        return document ? document->getDocumentWidth() : 0;
    }

    static int height(jlong handle) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        return document ? document->getDocumentHeight() : 0;
    }

    static jstring rawContent(JNIEnv* env, jlong handle) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        return document ? JNIValueBridge::toJavaString(env, document->getRawContent()) : nullptr;
    }

    static jlong documentGeneration(jlong handle) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        const auto plan = document ? document->getMainRenderPlan() : nullptr;
        return plan ? static_cast<jlong>(plan->documentGeneration) : 0L;
    }

    static jobject areaInfo(JNIEnv* env, jlong handle, float x, float y) {
        const JNIMapBindings& mapBindings = JNIRuntime::bindings().map;
        JniScopedLocalRef<jobject> result(env, env->NewObject(mapBindings.type, mapBindings.construct));
        if (!result.get()) return nullptr;
        const JNIMapWriter map(env, result.get());
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        const std::shared_ptr<const ActivateEvent> event = document ? document->createActivateEvent(x, y, EventOrigin::Touch) : nullptr;
        if (event) {
            const EventTarget& target = event->target();
            map.putInt("targetFrameId", target.identifier());
            map.putString("url", target.url());
            map.putInt("role", static_cast<int>(target.role()));
            if (!target.taskMark().empty()) map.putString("task_mark", target.taskMark());
            if (target.sourceRange().isValid()) {
                map.putInt("sourceStart", target.sourceRange().start);
                map.putInt("sourceEnd", target.sourceRange().end);
            }
            map.putLong("documentGeneration", static_cast<jlong>(event->documentGeneration()));
            map.putLong("eventSequence", static_cast<jlong>(event->sequence()));
            const DefaultActionDecision decision = document->completeActivateEvent(*event, EventDisposition::Continue);
            map.putInt("defaultActionStatus", static_cast<int>(decision.status()));
            map.putBoolean("defaultPrevented", false);
        }
        return result.release();
    }

};

class AndroidDocumentAccessibilityBridge final {
public:
    static jboolean replaceDocumentIdentities(JNIEnv* env, jlong handle, jlong generation, jintArray nodeIds, jlongArray hostIds, jobjectArray stableIds) {
        if (!nodeIds || !hostIds || !stableIds) return JNI_FALSE;
        const jsize count = env->GetArrayLength(nodeIds);
        if (env->GetArrayLength(hostIds) != count || env->GetArrayLength(stableIds) != count) return JNI_FALSE;
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        if (!document) return JNI_FALSE;

        std::vector<jint> ids(static_cast<size_t>(count));
        std::vector<jlong> hosts(static_cast<size_t>(count));
        env->GetIntArrayRegion(nodeIds, 0, count, ids.data());
        env->GetLongArrayRegion(hostIds, 0, count, hosts.data());
        std::vector<AccessibilityDocumentIdentity> identities;
        identities.reserve(static_cast<size_t>(count));
        for (jsize index = 0; index < count; ++index) {
            JniScopedLocalRef<jstring> stableId(env, static_cast<jstring>(env->GetObjectArrayElement(stableIds, index)));
            identities.push_back({static_cast<uint64_t>(generation), static_cast<int>(ids[static_cast<size_t>(index)]),
                static_cast<uint64_t>(hosts[static_cast<size_t>(index)]), JNIValueBridge::toString(env, stableId.get())});
        }
        return document->replaceAccessibilityDocumentIdentities(generation, identities) ? JNI_TRUE : JNI_FALSE;
    }

    static void setDocumentIdentity(JNIEnv* env, jlong handle, jlong generation, jint nodeId, jlong hostId, jstring stableId) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        if (!document) return;
        document->setAccessibilityDocumentIdentity(static_cast<uint64_t>(generation), static_cast<int>(nodeId), static_cast<uint64_t>(hostId),
            JNIValueBridge::toString(env, stableId));
    }

    static void clearDocumentIdentities(jlong handle, jlong generation) {
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        if (document) {
            document->clearAccessibilityDocumentIdentities(static_cast<uint64_t>(generation));
        }
    }

    static jobject nodes(JNIEnv* env, jlong handle) {
        JniScopedLocalRef<jclass> listClass(env, env->FindClass("java/util/ArrayList"));
        if (!listClass.get()) return nullptr;
        const jmethodID listInit = env->GetMethodID(listClass.get(), "<init>", "()V");
        const jmethodID listAdd = env->GetMethodID(listClass.get(), "add", "(Ljava/lang/Object;)Z");
        JniScopedLocalRef<jobject> list(env, env->NewObject(listClass.get(), listInit));
        const std::shared_ptr<RenderDocument> document = AndroidDocumentHandleRegistry::acquire(handle);
        if (!list.get() || !document) return list.release();

        const AccessibilitySnapshot snapshot = document->getAccessibilitySnapshot();
        for (const AccessibilityNode& node : snapshot.nodes) {
            const JNIMapBindings& mapBindings = JNIRuntime::bindings().map;
            JniScopedLocalRef<jobject> map(env, env->NewObject(mapBindings.type, mapBindings.construct));
            if (!map.get()) continue;
            const JNIMapWriter writer(env, map.get());
            writer.putInt("nodeId", node.id);
            writer.putInt("targetIdentifier", node.targetIdentifier);
            writer.putLong("hostId", static_cast<jlong>(node.hostId));
            writer.putString("stableId", node.stableId);
            writer.putString("blockContainerIdentifier", node.blockContainerId);
            writer.putInt("parentId", node.parentId);
            writer.putLong("snapshotRevision", static_cast<jlong>(node.snapshotRevision));
            writer.putInt("role", static_cast<int>(node.role));
            writer.putInt("headingLevel", node.headingLevel);
            writer.putBoolean("checked", node.checked);
            writer.putFloat("x", static_cast<float>(node.rect.x));
            writer.putFloat("y", static_cast<float>(node.rect.y));
            writer.putFloat("width", static_cast<float>(node.rect.width));
            writer.putFloat("height", static_cast<float>(node.rect.height));
            writer.putInt("sourceStart", node.sourceRange.start);
            writer.putInt("sourceEnd", node.sourceRange.end);
            writer.putBoolean("interactive", node.interactive);
            writer.putString("url", node.url);
            writer.putString("label", node.label);
            writer.putStringArray("imageResourceUrls", node.imageResourceIds);
            writer.putIntArray("children", node.children);
            std::vector<int> actions;
            for (const AccessibilityAction action : {AccessibilityAction::Activate, AccessibilityAction::Open,
                    AccessibilityAction::Toggle, AccessibilityAction::Copy, AccessibilityAction::Inspect}) {
                if (node.supportsAction(action)) actions.push_back(static_cast<int>(action));
            }
            writer.putIntArray("actions", actions);
            env->CallBooleanMethod(list.get(), listAdd, map.get());
        }
        return list.release();
    }

};

} // namespace md

// Restrict the software buffer only. Layout and host coordinates stay unchanged.
extern "C" JNIEXPORT jfloat JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nForegroundRight(
        JNIEnv*, jobject, jlong handle, jint index) {
    if (index < 0) return 0;
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (!document) return 0;
    const auto plan = document->getBlockContainerPlaybackPlan(index, false, md::BlockPaintLayer::Foreground);
    md::FrameRect ink;
    if (!plan || !plan->indexedPaintBounds(ink)) return 0;
    // Round outwards in 16 dp steps to avoid fragmenting the exact-size pool.
    return static_cast<jfloat>(std::ceil((ink.x + ink.width) / 16.0) * 16.0);
}

// Compare while both handles are live. No native plan or document escapes to
// the UI cache. Each descriptor is [first, signed count, top, bottom] in dp.
// A negative count means the identical range may reuse its recording.
extern "C" JNIEXPORT jintArray JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGutterPages(
        JNIEnv* env, jobject, jlong handle, jlong previousHandle, jint index) {
    if (index < 0) return nullptr;
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto previous = md::AndroidDocumentHandleRegistry::acquire(previousHandle);
    if (!document || !previous) return nullptr;
    const auto plan = document->getBlockContainerPlaybackPlan(index, true, md::BlockPaintLayer::Foreground);
    constexpr auto role = md::RecordingLayer::LineNumbers;
    if (!plan || plan->commands.size() <= md::recordingThreshold(role) || !plan->validationForPaint().ready()) return nullptr;
    const auto prior = previous->getBlockContainerPlaybackPlan(index, true, md::BlockPaintLayer::Foreground);
    const auto shared = prior ? plan->sharedCommandPrefix(*prior) : 0;
    std::vector<jint> pages;
    for (size_t first = 0; first < plan->commands.size();) {
        const size_t count = md::recordingSpan(role, plan->commands.size() - first);
        md::RecordingBand band;
        for (size_t i = first; i < first + count; ++i) {
            const auto& command = plan->commands.publishedAt(i);
            if (command.type != md::FrameRenderCommandType::DrawText ||
                command.payload.platformView || command.payload.resourceSizing) return nullptr;
            band.include(command.paintBounds());
        }
        if (!band.valid() || band.top < INT32_MIN || band.bottom > INT32_MAX) return nullptr;
        const bool same = first + count <= shared ||
            (prior && plan->matchesRecording(first, count, *prior, first));
        const auto length = static_cast<jint>(count);
        pages.insert(pages.end(), {static_cast<jint>(first), same ? -length : length,
                                   static_cast<jint>(std::floor(band.top)), static_cast<jint>(std::ceil(band.bottom))});
        first += count;
    }
    auto result = env->NewIntArray(pages.size());
    if (result) env->SetIntArrayRegion(result, 0, pages.size(), pages.data());
    return result;
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nPaintGutterPage(
        JNIEnv*, jobject, jlong handle, jint index, jobject graphics, jint apiLevel, jint color, jint first, jint count) {
    if (!graphics || index < 0 || first < 0 || count <= 0) return JNI_FALSE;
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (!document) return JNI_FALSE;
    const auto plan = document->getBlockContainerPlaybackPlan(index, true, md::BlockPaintLayer::Foreground);
    if (!plan) return JNI_FALSE;
    const auto slice = plan->recordingSlice(first, count, {});
    if (!slice) return JNI_FALSE;
    md::Graphics2D_Android canvas(graphics, apiLevel);
    canvas.setColor(std::make_shared<md::Color_Android>(static_cast<uint32_t>(color)));
    return canvas.paint(slice).publishable ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCanReuseBlockPaint(
        JNIEnv*, jobject, jlong handle, jlong previousHandle, jint index, jboolean pinned) {
    if (index < 0) return JNI_FALSE;
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto previous = md::AndroidDocumentHandleRegistry::acquire(previousHandle);
    if (!document || !previous) return JNI_FALSE;
    const auto plan = document->getBlockContainerRenderPlan(index, pinned == JNI_TRUE);
    const auto prior = previous->getBlockContainerRenderPlan(index, pinned == JNI_TRUE);
    return plan && prior && plan->canReusePaint(*prior) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jfloatArray JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetPaintDamage(JNIEnv* env, jobject, jlong handle, jlong previousHandle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto previous = md::AndroidDocumentHandleRegistry::acquire(previousHandle);
    const auto plan = document ? document->getMainRenderPlan() : nullptr;
    const auto previousPlan = previous ? previous->getMainRenderPlan() : nullptr;
    if (!plan || !previousPlan) return nullptr;
    const md::FrameRect rect = plan->damageFrom(*previousPlan);
    const jfloat values[] = {static_cast<jfloat>(rect.x), static_cast<jfloat>(rect.y), static_cast<jfloat>(rect.width), static_cast<jfloat>(rect.height)};
    jfloatArray result = env->NewFloatArray(4);
    if (result) env->SetFloatArrayRegion(result, 0, 4, values);
    return result;
}

extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetWidth(JNIEnv*, jobject, jlong handle) {
    return md::AndroidDocumentQueryBridge::width(handle);
}

extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetHeight(JNIEnv*, jobject, jlong handle) {
    return md::AndroidDocumentQueryBridge::height(handle);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nPaintDocument(
    JNIEnv*, jobject, jlong handle, jobject graphics, jint x, jint y,
    jint apiLevel, jint foregroundColor) {
    return md::AndroidDocumentPaintBridge::paint(handle, graphics, x, y, apiLevel, static_cast<uint32_t>(foregroundColor)) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nPaintMain(
    JNIEnv*, jobject, jlong handle, jobject graphics, jint x, jint y,
    jint apiLevel, jint foregroundColor) {
    return md::AndroidDocumentPaintBridge::paintMain(handle, graphics, x, y, apiLevel, static_cast<uint32_t>(foregroundColor)) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nPaintBlockContainer(
    JNIEnv*, jobject, jlong handle, jint index, jobject graphics,
    jint apiLevel, jint foregroundColor, jboolean pinned, jint layer) {
    if (layer < 0 || layer > 2) return JNI_FALSE;
    return md::AndroidDocumentPaintBridge::paintBlockContainer(handle, index, graphics, apiLevel, static_cast<uint32_t>(foregroundColor), pinned == JNI_TRUE, static_cast<md::BlockPaintLayer>(layer)) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nRetain(JNIEnv*, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    return document ? md::AndroidDocumentHandleRegistry::insert(document) : 0;
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nFinalize(JNIEnv*, jobject, jlong handle) {
    md::AndroidDocumentHandleRegistry::remove(handle);
}

extern "C" JNIEXPORT jstring JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetRawContent(JNIEnv* env, jobject, jlong handle) {
    return md::AndroidDocumentQueryBridge::rawContent(env, handle);
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetCustomViews(JNIEnv* env, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    // Read the canonical fragment order across main and nested hosts without
    // materializing a combined paint plan just to enumerate mounted views.
    const auto publication = document ? document->presentationSnapshot() : nullptr;
    const auto snapshot = publication && publication->tree ? publication->tree->renderSnapshot() : nullptr;
    md::JniScopedLocalRef<jclass> type(env, env->FindClass("java/util/ArrayList"));
    if (!type.get()) return nullptr;
    const auto init = env->GetMethodID(type.get(), "<init>", "()V");
    if (!init) return nullptr;
    const auto add = env->GetMethodID(type.get(), "add", "(Ljava/lang/Object;)Z");
    if (!add) return nullptr;
    md::JniScopedLocalRef<jobject> result(env, env->NewObject(type.get(), init));
    if (!result.get()) return nullptr;
    std::unordered_set<const md::View*> seen;
    if (snapshot) for (const auto& item : snapshot->fragments()) {
        const auto* view = item.platformView.get();
        if (!view || !seen.insert(view).second) continue;
        const auto* element = dynamic_cast<const md::CustomElementView*>(view);
        auto* androidView = dynamic_cast<md::View_Android*>(element ? element->hostedView().get() : item.platformView.get());
        if (!androidView) continue;
        const auto native = static_cast<jobject>(androidView->getNativeView());
        if (!native) continue;
        env->CallBooleanMethod(result.get(), add, native);
        if (env->ExceptionCheck()) return nullptr;
    }
    return result.release();
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetDocumentGeneration(JNIEnv*, jobject, jlong handle) {
    return md::AndroidDocumentQueryBridge::documentGeneration(handle);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nUsesResource(
    JNIEnv* env, jobject, jlong handle, jstring resourceId) {
    const std::shared_ptr<md::RenderDocument> document = md::AndroidDocumentHandleRegistry::acquire(handle);
    return document && document->usesResource(md::JNIValueBridge::toString(env, resourceId)) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCreateActivateEvent(
    JNIEnv* env, jobject, jlong handle, jfloat x, jfloat y, jint origin) {
    return md::AndroidEventBridge::createActivateEvent(env, handle, x, y, origin);
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCreateActivateEventForTarget(
    JNIEnv* env, jobject, jlong handle, jint targetIdentifier, jint origin) {
    return md::AndroidEventBridge::createActivateEventForTarget(env, handle, targetIdentifier, origin);
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCreateSelectionEvent(
    JNIEnv* env, jobject, jlong handle, jfloat anchorX, jfloat anchorY, jfloat focusX, jfloat focusY, jint phase, jint origin) {
    return md::AndroidEventBridge::createSelectionEvent(env, handle, anchorX, anchorY, focusX, focusY, phase, origin);
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCompleteActivateEvent(
    JNIEnv* env, jobject, jlong handle, jobject event, jint disposition) {
    return md::AndroidEventBridge::completeActivateEvent(env, handle, event, disposition);
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nCreateSelectAllEvent(JNIEnv* env, jobject, jlong handle) {
    return md::AndroidEventBridge::createSelectAllEvent(env, handle);
}

extern "C" JNIEXPORT jobject JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetAreaInfo(
    JNIEnv* env, jobject, jlong handle, jfloat x, jfloat y) {
    return md::AndroidDocumentQueryBridge::areaInfo(env, handle, x, y);
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetBlockContainers(JNIEnv* env, jobject, jlong handle) {
    return md::AndroidBlockContainerBridge::describe(env, md::AndroidDocumentHandleRegistry::acquire(handle));
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nReplaceAccessibilityDocumentIdentities(
    JNIEnv* env, jobject, jlong handle, jlong generation, jintArray nodeIds, jlongArray hostIds, jobjectArray stableIds) {
    return md::AndroidDocumentAccessibilityBridge::replaceDocumentIdentities(env, handle, generation, nodeIds, hostIds, stableIds);
}

extern "C" JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nSetAccessibilityDocumentIdentity(
    JNIEnv* env, jobject, jlong handle, jlong generation, jint nodeId,
    jlong hostId, jstring stableId) {
    md::AndroidDocumentAccessibilityBridge::setDocumentIdentity(env, handle, generation, nodeId, hostId, stableId);
}

extern "C" JNIEXPORT void JNICALL
Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nClearAccessibilityDocumentIdentities(
    JNIEnv*, jobject, jlong handle, jlong generation) {
    md::AndroidDocumentAccessibilityBridge::clearDocumentIdentities(handle, generation);
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetAccessibilityNodes(JNIEnv* env, jobject, jlong handle) {
    return md::AndroidDocumentAccessibilityBridge::nodes(env, handle);
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nFindText(JNIEnv* env, jobject, jlong handle, jstring query, jboolean caseSensitive, jint limit) {
    return md::AndroidEventBridge::findText(env, handle, query, caseSensitive == JNI_TRUE, limit);
}

extern "C" JNIEXPORT jdouble JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nAdvancePlaybackProgress(JNIEnv* env, jobject, jlong handle, jdouble progress, jdouble budget, jdoubleArray scrollOverrides, jdoubleArray remainingBudget) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (!document) return 0.0;
    std::vector<md::PlaybackViewport> overrides;
    if (scrollOverrides) {
        const auto split = document->getBlockContainerRenderPlanSplit();
        const jsize count = env->GetArrayLength(scrollOverrides);
        if (split && count > 0 && count % 2 == 0 && static_cast<size_t>(count / 2) <= split->containers.size()) {
            std::vector<jdouble> offsets(static_cast<size_t>(count));
            env->GetDoubleArrayRegion(scrollOverrides, 0, count, offsets.data());
            if (env->ExceptionCheck()) return progress;
            for (jsize i = 0; i < count; i += 2) {
                const double index = offsets[i], offset = offsets[i + 1];
                if (!std::isfinite(index) || index < 0 || index >= split->containers.size() || std::floor(index) != index || !std::isfinite(offset)) continue;
                const auto& spec = split->containers[static_cast<size_t>(index)].spec;
                overrides.push_back({spec.identifier, spec.frame.x + offset + spec.pinnedLeadingWidth,
                    spec.frame.x + offset + spec.viewport.viewportRect.width});
            }
        }
    }
    jdouble remaining = 0;
    const double advanced = document->advancePlaybackProgress(progress, budget, overrides, remainingBudget ? &remaining : nullptr);
    // Kotlin resets its retained output slot. Touch the array only on a handoff.
    if (remainingBudget && remaining > 0 && env->GetArrayLength(remainingBudget) == 1)
        env->SetDoubleArrayRegion(remainingBudget, 0, 1, &remaining);
    return advanced;
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetPlaybackFrame(JNIEnv* env, jobject, jlong handle, jdouble progress, jint resumeSource, jboolean includeText, jint visualSourceStart) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto frame = document ? document->playbackFrame(progress, resumeSource, includeText == JNI_TRUE, visualSourceStart) : md::PlaybackFrame();
    const auto& bindings = md::JNIRuntime::bindings().map;
    md::JniScopedLocalRef<jobject> map(env, env->NewObject(bindings.type, bindings.construct));
    if (!map.get()) return nullptr;
    const md::JNIMapWriter writer(env, map.get());
    writer.putDouble("progress", frame.progress);
    writer.putDouble("total", frame.total);
    writer.putDouble("nextProgress", frame.nextProgress);
    writer.putFloat("height", static_cast<float>(frame.contentHeight));
    writer.putFloat("rowTop", static_cast<float>(frame.rowTop));
    writer.putInt("sourceEnd", frame.sourceEnd);
    writer.putBoolean("complete", frame.complete);
    writer.putString("text", frame.text);
    writer.putString("activeBlockContainerId", frame.activeBlockContainerId);
    std::vector<double> clips;
    for (const auto& rect : frame.clips) clips.insert(clips.end(), {rect.x, rect.y, rect.width, rect.height});
    writer.putDoubleArray("clips", clips);
    clips.clear();
    for (const auto& rect : frame.chromeClips) clips.insert(clips.end(), {rect.x, rect.y, rect.width, rect.height});
    writer.putDoubleArray("chromeClips", clips);
    writer.putBoolean("hasTrailingCaret", frame.hasTrailingCaret);
    writer.putDoubleArray("trailingCaret", {frame.trailingCaret.x, frame.trailingCaret.y,
        frame.trailingCaret.width, frame.trailingCaret.height, frame.trailingRightToLeft ? 1.0 : 0.0});
    writer.putString("trailingBlockContainerId", frame.trailingBlockContainerId);
    std::vector<double> visualUnits;
    size_t index = 0;
    for (const auto& unit : frame.visualUnits) {
        visualUnits.insert(visualUnits.end(), {unit.rect.x, unit.rect.y, unit.rect.width, unit.rect.height,
            static_cast<double>(unit.sourceStart), static_cast<double>(unit.sourceEnd), unit.progress, unit.rightToLeft ? 1.0 : 0.0});
        writer.putString("visualBlock" + std::to_string(index++), unit.blockContainerId);
    }
    writer.putDoubleArray("visualUnits", visualUnits);
    return map.release();
}

extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nDiscardPlaybackCaches(JNIEnv*, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (document) document->discardPlaybackCaches();
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nPreparePlayback(JNIEnv*, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (!document) return JNI_FALSE;
    document->playbackFrame(0);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nSourceExtends(JNIEnv*, jobject, jlong handle, jlong previousHandle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto previous = md::AndroidDocumentHandleRegistry::acquire(previousHandle);
    return document && previous && document->sourceExtends(*previous) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetSourceContent(JNIEnv* env, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto publication = document ? document->presentationSnapshot() : nullptr;
    const std::string emptySource;
    return md::JNIValueBridge::toJavaString(env, publication ? publication->sourceContent : emptySource);
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetPresentationSourceEnd(JNIEnv*, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    return document ? static_cast<jlong>(document->getPresentationSourceEnd()) : -1L;
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetSummary(JNIEnv* env, jobject, jlong handle, jint lineLimit) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    const auto summary = document ? document->summarize(static_cast<size_t>(std::max(0, static_cast<int>(lineLimit)))) : md::TextSummary();
    const auto& bindings = md::JNIRuntime::bindings().map;
    md::JniScopedLocalRef<jobject> map(env, env->NewObject(bindings.type, bindings.construct));
    if (!map.get()) return nullptr;
    const md::JNIMapWriter writer(env, map.get());
    writer.putString("text", summary.text);
    writer.putFloat("contentHeight", static_cast<float>(summary.contentHeight));
    writer.putInt("lineCount", static_cast<int>(summary.lineCount));
    writer.putBoolean("truncated", summary.truncated);
    return map.release();
}

extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineDocument_00024Companion_nGetHeadings(JNIEnv* env, jobject, jlong handle) {
    md::JniScopedLocalRef<jclass> listClass(env, env->FindClass("java/util/ArrayList"));
    if (!listClass.get()) return nullptr;
    const jmethodID init = env->GetMethodID(listClass.get(), "<init>", "()V");
    const jmethodID add = env->GetMethodID(listClass.get(), "add", "(Ljava/lang/Object;)Z");
    if (!init || !add) return nullptr;
    md::JniScopedLocalRef<jobject> list(env, env->NewObject(listClass.get(), init));
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    if (!list.get() || !document) return list.release();
    const auto& bindings = md::JNIRuntime::bindings().map;
    for (const auto& heading : document->getHeadings()) {
        md::JniScopedLocalRef<jobject> map(env, env->NewObject(bindings.type, bindings.construct));
        if (!map.get()) continue;
        const md::JNIMapWriter writer(env, map.get());
        writer.putString("identifier", heading.identifier);
        writer.putString("title", heading.title);
        writer.putInt("level", heading.level);
        writer.putFloat("x", heading.rect.x);
        writer.putFloat("y", heading.rect.y);
        writer.putFloat("width", heading.rect.width);
        writer.putFloat("height", heading.rect.height);
        writer.putInt("sourceStart", heading.sourceRange.start);
        writer.putInt("sourceEnd", heading.sourceRange.end);
        env->CallBooleanMethod(list.get(), add, map.get());
    }
    return list.release();
}
