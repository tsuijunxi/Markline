//
//  Graphics2D_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Graphics2D_Android.h"
#include "Font_Android.h"
#include "View_Android.h"
#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"
#include "AndroidFontCatalogHost_Android.h"
#include "AndroidFontOutlineProviderRegistry.h"
#include "AndroidGlyphPathSink_Android.h"
#include "AndroidRetainedGlyphSink_Android.h"
#include "RenderPlanPainter.h"
#include "CustomElementRasterImage.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {

RenderPlanPaintResult Graphics2D_Android::paint(const std::shared_ptr<const RenderPlan>& requestedPlan, double originX, double originY, const FrameRect* clip, PaintMode mode) {
    // Custom-view callbacks can replace the host's current plan during painting.
    const std::shared_ptr<const RenderPlan> plan = requestedPlan;
    if (!plan) {
        RenderPlanPaintResult rejected;
        rejected.mode = mode;
        rejected.publishable = false;
        rejected.publicationOutcome = TextPublicationOutcome::Discarded;
        rejected.stableLineFailureReason = "render-plan-unavailable";
        return rejected;
    }
    if (mode == PaintMode::Validate) return RenderPlanPainter(*plan, *this, originX, originY, clip, mode).paint();
    // Retry requires a fresh publication, not a second mount pass over stale glyphs.
    return paintTransaction(plan, originX, originY, clip);
}

RenderPlanPaintResult Graphics2D_Android::paintTransaction(const std::shared_ptr<const RenderPlan>& plan, double originX, double originY, const FrameRect* requestedClip) {
    const jobject canvas = javaGraphics2D_;
    RenderPlanPaintResult result;
    result.totalCommands = plan->commandCount();
    result.publishable = false;
    result.publicationOutcome = TextPublicationOutcome::Discarded;
    JNIEnv* env = JNIRuntime::environment();
    const JNIGraphicsBindings& bindings = JNIRuntime::bindings().graphics;
    if (!env || !canvas || !color_ || !bindings.beginTextRenderTransaction || !bindings.commitTextRenderTransaction || !bindings.discardTextRenderTransaction ||
        !bindings.getTextRenderViewportWidth || !bindings.getTextRenderClip) {
        result.stableLineFailureReason = "transactional-canvas-unavailable";
        return result;
    }
    const jdouble viewportWidth = env->CallDoubleMethod(canvas, bindings.getTextRenderViewportWidth);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result.stableLineFailureReason = "layout-width-unavailable";
        return result;
    }
    const RenderPlanViewportResult viewportFence = plan->viewportResult(viewportWidth);
    if (!viewportFence.ready()) {
        result.stableLineFailureReason = viewportFence.machineReason;
        return result;
    }
    const jint begun = env->CallIntMethod(canvas, bindings.beginTextRenderTransaction);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        result.stableLineFailureReason = "transaction-begin-failed";
        return result;
    }
    if (begun != 0) {
        result.stableLineFailureReason = begun == 7 ? "memory-budget-exceeded" : "transaction-begin-failed";
        return result;
    }

    jdoubleArray clipArray = static_cast<jdoubleArray>(env->CallObjectMethod(canvas, bindings.getTextRenderClip));
    jdouble clipValues[4] = {};
    bool clipReady = !env->ExceptionCheck() && clipArray && env->GetArrayLength(clipArray) == 4;
    if (clipReady) {
        env->GetDoubleArrayRegion(clipArray, 0, 4, clipValues);
        clipReady = !env->ExceptionCheck();
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (clipArray) env->DeleteLocalRef(clipArray);
    if (!clipReady) {
        env->CallVoidMethod(canvas, bindings.discardTextRenderTransaction);
        if (env->ExceptionCheck()) env->ExceptionClear();
        result.stableLineFailureReason = "paint-clip-unavailable";
        return result;
    }
    FrameRect clip = {clipValues[0] - originX, clipValues[1] - originY, clipValues[2], clipValues[3]};
    if (requestedClip) {
        const double right = std::min(clip.x + clip.width, requestedClip->x + requestedClip->width);
        const double bottom = std::min(clip.y + clip.height, requestedClip->y + requestedClip->height);
        clip.x = std::max(clip.x, requestedClip->x);
        clip.y = std::max(clip.y, requestedClip->y);
        clip.width = std::max(0.0, right - clip.x);
        clip.height = std::max(0.0, bottom - clip.y);
    }

    const AndroidFontCatalogSnapshot snapshot = AndroidFontCatalogHost::snapshot();
    const GenerationObserverNotification receipt = AndroidFontCatalogHost::lastRolloverNotification();
    AndroidFontOutlineProviderRegistry outlines(snapshot);
    AndroidGlyphPaintContext glyphPaint;
    glyphPaint.glyphSink = AndroidRetainedGlyphSinkFactory::create(canvas, snapshot);
    glyphPaint.glyphOptions.apiLevel = apiLevel_;
    glyphPaint.glyphOptions.currentFontGeneration = snapshot.generation;
    glyphPaint.glyphOptions.currentProviderRolloverGeneration = receipt.generation;
    glyphPaint.glyphOptions.currentProviderRolloverSequence = receipt.sequence;
    glyphPaint.outlineCache = std::make_shared<AndroidGlyphOutlineCache>();
    glyphPaint.outlineProvider = outlines.provider();
    glyphPaint.pathSink = AndroidGlyphPathSinkFactory::create(canvas);
    glyphPaint.pathOptions.currentFontGeneration = snapshot.generation;
    setGlyphPainting(std::move(glyphPaint));
    setColor(color_);
    result = RenderPlanPainter(*plan, *this, originX, originY, &clip).paint();

    const GenerationObserverNotification currentReceipt = AndroidFontCatalogHost::lastRolloverNotification();
    if (AndroidFontCatalogHost::snapshot().generation != snapshot.generation || currentReceipt.sequence != receipt.sequence ||
        result.publicationOutcome == TextPublicationOutcome::Retry) {
        result.publicationOutcome = TextPublicationOutcome::Retry;
        result.publishable = false;
        result.stableLineFailureReason = "font-provider-generation-superseded";
    } else if (!result.publishable || result.retainedGlyphFailures != 0 || result.glyphPathFailures != 0 || result.tablePaintFailures != 0) {
        result.publicationOutcome = TextPublicationOutcome::Fallback;
        result.publishable = false;
        if (result.stableLineFailureReason.empty()) result.stableLineFailureReason = "cross-platform-paint-failed";
    }
    if (!result.publishable) {
        env->CallVoidMethod(canvas, bindings.discardTextRenderTransaction);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return result;
    }
    const jint committed = env->CallIntMethod(canvas, bindings.commitTextRenderTransaction);
    if (env->ExceptionCheck() || committed != 0) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->CallVoidMethod(canvas, bindings.discardTextRenderTransaction);
        if (env->ExceptionCheck()) env->ExceptionClear();
        result.publishable = false;
        result.publicationOutcome = TextPublicationOutcome::Fallback;
        result.stableLineFailureReason = "transaction-commit-failed";
    } else {
        result.publicationOutcome = TextPublicationOutcome::Committed;
    }
    return result;
}


bool Graphics2D_Android::clipBounds(FrameRect&) const {
    // The transactional canvas supplies an explicit clip when drawing.
    return false;
}

Graphics2D_Android::Graphics2D_Android(jobject javaGraphics2, int apiLevel) : apiLevel_(apiLevel) {
    JNIEnv* env = JNIRuntime::environment();
    javaGraphics2D_ = env ? env->NewGlobalRef(javaGraphics2) : nullptr;

    if (env && javaGraphics2 && JNIRuntime::bindings().graphics.playbackTextOpacity) {
        auto array = static_cast<jdoubleArray>(env->GetObjectField(javaGraphics2, JNIRuntime::bindings().graphics.playbackTextOpacity));
        if (array) {
            const auto count = env->GetArrayLength(array);
            std::vector<double> values(count);
            env->GetDoubleArrayRegion(array, 0, count, values.data());
            for (jsize index = 0; index + 2 < count; index += 3) {
                if (!std::isfinite(values[index]) || !std::isfinite(values[index + 1]) || !std::isfinite(values[index + 2]) ||
                    values[index] < 0 || values[index + 1] > std::numeric_limits<int>::max() || values[index] >= values[index + 1]) continue;
                textOpacity_.push_back({{static_cast<int>(values[index]), static_cast<int>(values[index + 1])}, values[index + 2]});
            }
            env->DeleteLocalRef(array);
        }
    }
    color_ = std::make_shared<Color_Android>(0x00000000);
    font_ = std::make_shared<Font_Android>("Serif", Font::PLAIN, 12);
}

Graphics2D_Android::~Graphics2D_Android() {
    JNIEnv* env = JNIRuntime::environment();
    if (env && javaGraphics2D_) env->DeleteGlobalRef(javaGraphics2D_);
}

void Graphics2D_Android::setGlyphPainting(AndroidGlyphPaintContext context) {
    if (context.glyphOptions.currentProviderRolloverSequence == 0) {
        const GenerationObserverNotification receipt = AndroidFontCatalogHost::lastRolloverNotification();
        context.glyphOptions.currentProviderRolloverGeneration = receipt.generation;
        context.glyphOptions.currentProviderRolloverSequence = receipt.sequence;
    }
    glyphPaint_ = std::move(context);
}

GlyphPaintResult Graphics2D_Android::drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode) {
    if (textOpacity_.empty() || !request.participatesInTextFade || mode != PaintMode::Draw || !request.valid()) return drawGlyphBatch(request, mode);
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !color_ || !javaGraphics2D_) return drawGlyphBatch(request, mode);
    const auto original = color_->argb;
    GlyphRunPaintRequest batch = request;
    GlyphPaintResult result;
    result.status = GlyphPaintStatus::Painted;
    const size_t end = std::min(request.glyphEnd, request.run->glyphs.size());
    for (size_t begin = request.glyphBegin; begin < end;) {
        const double alpha = glyphOpacity(textOpacity_, request.run->glyphs[begin].sourceRange);
        size_t next = begin + 1;
        while (next < end && glyphOpacity(textOpacity_, request.run->glyphs[next].sourceRange) == alpha) ++next;
        batch.glyphBegin = begin; batch.glyphEnd = next;
        const uint32_t rgba = (static_cast<uint32_t>(((original >> 24) & 255) * alpha) << 24) | (original & 0x00ffffff);
        env->CallVoidMethod(javaGraphics2D_, JNIRuntime::bindings().graphics.setColor, static_cast<jint>(rgba));
        // Even fully transparent glyphs validate the font/backend before publication.
        result = drawGlyphBatch(batch, mode);
        if (result.status != GlyphPaintStatus::Painted) break;
        begin = next;
    }
    env->CallVoidMethod(javaGraphics2D_, JNIRuntime::bindings().graphics.setColor, static_cast<jint>(original));
    return result;
}

GlyphPaintResult Graphics2D_Android::drawGlyphBatch(const GlyphRunPaintRequest& request, PaintMode mode) {
    const AndroidGlyphDrawSink validationSink = [](const AndroidGlyphDrawRequest&) { return AndroidGlyphSinkStatus::Drawn; };
    const AndroidRetainedGlyphPaintResult retained = AndroidRetainedGlyphBackend::paint(request, mode == PaintMode::Validate ? validationSink : glyphPaint_.glyphSink, glyphPaint_.glyphOptions);
    GlyphPaintResult result;
    if (retained.drawn()) {
        result.status = GlyphPaintStatus::Painted;
        return result;
    }
    if (retained.fallbackAction == AndroidRetainedGlyphFallbackAction::GlyphPathRequired) {
        result.glyphPathRequired = true;
        if (glyphPaint_.outlineCache) {
            const AndroidGlyphPathSink validationPathSink = [](const AndroidGlyphPathDrawRequest&) { return AndroidGlyphPathSinkStatus::Drawn; };
            const AndroidGlyphPathPaintResult path = AndroidGlyphPathBackend::paint(request, *glyphPaint_.outlineCache, glyphPaint_.outlineProvider, mode == PaintMode::Validate ? validationPathSink : glyphPaint_.pathSink, glyphPaint_.pathOptions);
            if (path.drawn()) {
                result.status = GlyphPaintStatus::Painted;
                result.usedGlyphPath = true;
                return result;
            }
            result.glyphPathFailed = true;
        }
    } else {
        result.retainedGlyphFailure = true;
    }
    return result;
}

bool Graphics2D_Android::makeRecord(Action action, jobject arg, const jfloat* args, int argsLen) {
    jfloatArray arr = nullptr;
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !javaGraphics2D_ || !JNIRuntime::bindings().graphics.record) return false;
    if (argsLen != 0) {
        arr = env->NewFloatArray(argsLen);
        if (!arr || env->ExceptionCheck()) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
        env->SetFloatArrayRegion(arr, 0, argsLen, args);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            env->DeleteLocalRef(arr);
            return false;
        }
    }
    env->CallVoidMethod(javaGraphics2D_, JNIRuntime::bindings().graphics.record, static_cast<int>(action), arg, arr);
    if (arr) env->DeleteLocalRef(arr);
    const bool succeeded = !env->ExceptionCheck();
    if (!succeeded) env->ExceptionClear();
    return succeeded;
}

void Graphics2D_Android::setColor(const std::shared_ptr<Color>& color) {
    if (color == nullptr) return;
    color_ = std::dynamic_pointer_cast<Color_Android>(color);
    if (!color_) return;
    JNIEnv* env = JNIRuntime::environment();
    if (!env || !javaGraphics2D_ || !JNIRuntime::bindings().graphics.setColor) return;
    env->CallVoidMethod(javaGraphics2D_, JNIRuntime::bindings().graphics.setColor, static_cast<jint>(color_->argb));
    if (env->ExceptionCheck()) env->ExceptionClear();
}

std::shared_ptr<Color> Graphics2D_Android::getColor() {
    return color_;
}

std::shared_ptr<Font> Graphics2D_Android::getFont() {
    return font_;
}

void Graphics2D_Android::setFont(const std::shared_ptr<Font>& font) {
    if (font == nullptr) {
        font_.reset();
        makeRecord(Action::SetFont, nullptr, nullptr, 0);
    } else {
        font_ = std::dynamic_pointer_cast<Font_Android>(font);
        if (!font_) return;
        makeRecord(Action::SetFont, font_->getJavaFont(), nullptr, 0);
    }
}

void Graphics2D_Android::fillRect(double x, double y, double width, double height) {
    jfloat p[] = {static_cast<jfloat>(x), static_cast<jfloat>(y), static_cast<jfloat>(width), static_cast<jfloat>(height)};
    makeRecord(Action::FillRect, nullptr, p, 4);
}

bool Graphics2D_Android::drawBitmap(jobject bitmap, double x, double y, double width, double height) {
    const jfloat bounds[] = {static_cast<jfloat>(x), static_cast<jfloat>(y), static_cast<jfloat>(width), static_cast<jfloat>(height)};
    return bitmap && makeRecord(Action::DrawBitmap, bitmap, bounds, 4);
}

void Graphics2D_Android::fillRoundedRect(double x, double y, double width, double height, double radiusX, double radiusY) {
    jfloat p[] = {static_cast<jfloat>(x), static_cast<jfloat>(y),
                  static_cast<jfloat>(width), static_cast<jfloat>(height),
                  static_cast<jfloat>(radiusX), static_cast<jfloat>(radiusY)};
    makeRecord(Action::FillRoundRect, nullptr, p, 6);
}

bool Graphics2D_Android::recordText(const std::string& text, double x, double baseline) {
    JNIEnv* env = JNIRuntime::environment();
    if (!env) return false;
    JniScopedLocalRef<jstring> value(env, JNIValueBridge::toJavaString(env, text));
    if (!value.get()) return false;
    const jfloat p[] = {static_cast<jfloat>(x), static_cast<jfloat>(baseline)};
    return makeRecord(Action::DrawText, value.get(), p, 2);
}

bool Graphics2D_Android::draw(const GraphicsTextPaint& paint) {
    if (paint.spans.empty() && !paint.clipped) {
        return recordText(paint.text, paint.x, paint.baseline);
    }
    std::vector<int> starts;
    std::vector<int> ends;
    std::vector<int> colors;
    starts.reserve(paint.spans.size());
    ends.reserve(paint.spans.size());
    colors.reserve(paint.spans.size());
    for (const TextSpan& span : paint.spans) {
        if (!span.hasForegroundColor || span.endUtf16 <= span.startUtf16) continue;
        starts.push_back(static_cast<int>(span.startUtf16));
        ends.push_back(static_cast<int>(span.endUtf16));
        colors.push_back(static_cast<int>(span.foregroundRGBA));
    }
    if (starts.empty() && !paint.clipped) {
        return recordText(paint.text, paint.x, paint.baseline);
    }
    JNIEnv* env = JNIRuntime::environment();
    const JNIGraphicsBindings& bindings = JNIRuntime::bindings().graphics;
    if (!env || !javaGraphics2D_ || !bindings.drawStyledText) return false;
    JniScopedLocalRef<jstring> value(env, JNIValueBridge::toJavaString(env, paint.text));
    JniScopedLocalRef<jintArray> startArray(env, env->NewIntArray(static_cast<jsize>(starts.size())));
    JniScopedLocalRef<jintArray> endArray(env, env->NewIntArray(static_cast<jsize>(ends.size())));
    JniScopedLocalRef<jintArray> colorArray(env, env->NewIntArray(static_cast<jsize>(colors.size())));
    if (!value.get() || !startArray.get() || !endArray.get() || !colorArray.get()) return false;
    env->SetIntArrayRegion(startArray.get(), 0, static_cast<jsize>(starts.size()), starts.data());
    env->SetIntArrayRegion(endArray.get(), 0, static_cast<jsize>(ends.size()), ends.data());
    env->SetIntArrayRegion(colorArray.get(), 0, static_cast<jsize>(colors.size()), colors.data());
    env->CallVoidMethod(javaGraphics2D_, bindings.drawStyledText, value.get(), static_cast<jfloat>(paint.x), static_cast<jfloat>(paint.baseline),
                        startArray.get(), endArray.get(), colorArray.get(), static_cast<jboolean>(paint.clipped), static_cast<jfloat>(paint.clipX),
                        static_cast<jfloat>(paint.clipY), static_cast<jfloat>(paint.clipWidth), static_cast<jfloat>(paint.clipHeight));
    const bool succeeded = !env->ExceptionCheck();
    if (!succeeded) env->ExceptionClear();
    return succeeded;
}

bool Graphics2D_Android::draw(const std::shared_ptr<View>& view) {
    if (!view) return false;
    jobject nativeView = static_cast<jobject>(view->getNativeView());
    const jfloat size[] = {static_cast<jfloat>(view->getWidth()), static_cast<jfloat>(view->getHeight() + view->getDepth())};
    return makeRecord(Action::DrawView, nativeView, size, 2);
}


namespace {
class AndroidRasterData final : public CustomElementRasterBackend {
public:
    AndroidRasterData(jobject bitmap, size_t bytes) : bitmap(bitmap), bytes(bytes) {}
    ~AndroidRasterData() override { if (auto* env = JNIRuntime::environment()) env->DeleteGlobalRef(bitmap); }
    size_t memoryCost() const override { return bytes; }
    const jobject bitmap;
    const size_t bytes;
};
}

bool Graphics2D_Android::prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) {
    if (!image) return false;
    return bool(image->prepareBackend<AndroidRasterData>([&]() -> std::shared_ptr<const AndroidRasterData> {
        auto* env = JNIRuntime::environment();
        if (!env) return {};
        JniScopedLocalRef<jclass> type(env, env->FindClass("android/graphics/BitmapFactory"));
        const auto decode = type.get() ? env->GetStaticMethodID(type.get(), "decodeByteArray", "([BII)Landroid/graphics/Bitmap;") : nullptr;
        if (jniExceptionPendingAndClear(env) || !decode) return {};
        const auto& png = image->png();
        JniScopedLocalRef<jbyteArray> data(env, env->NewByteArray(static_cast<jsize>(png.size())));
        if (jniExceptionPendingAndClear(env) || !data.get()) return {};
        env->SetByteArrayRegion(data.get(), 0, static_cast<jsize>(png.size()), reinterpret_cast<const jbyte*>(png.data()));
        if (jniExceptionPendingAndClear(env)) return {};
        JniScopedLocalRef<jobject> bitmap(env, env->CallStaticObjectMethod(type.get(), decode, data.get(), 0, static_cast<jint>(png.size())));
        if (jniExceptionPendingAndClear(env) || !bitmap.get()) return {};
        jobject owned = env->NewGlobalRef(bitmap.get());
        if (jniExceptionPendingAndClear(env) || !owned) return {};
        return std::make_shared<const AndroidRasterData>(owned, size_t(image->pixelWidth()) * image->pixelHeight() * 4);
    }));
}

bool Graphics2D_Android::drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image,
    double x, double y, double width, double height) {
    const auto resource = image ? image->backend<AndroidRasterData>() : nullptr;
    return resource && drawBitmap(resource->bitmap, x, y, width, height);
}

} // namespace md
