#include "MLCustomViewGenerator.h"
#include "AndroidCustomGeneratorHandleRegistry.h"
#include "AndroidOpaqueHandleRegistry.h"
#include "Graphics2D_Android.h"
#include "ImageSyntaxNode.h"
#include "JniScopedResource.h"
#include "View_Android.h"
#include "RenderDocumentBuilder.h"
#include "jni_def.h"
#include "jni_helper.h"
#include <stdexcept>
#include <thread>

namespace md {
namespace {
struct LayoutAccess {
    CustomElementLayoutContext context;
    const std::thread::id owner = std::this_thread::get_id();
};
AndroidOpaqueHandleRegistry<LayoutAccess, AndroidOpaqueHandleDomain::ContainerLayout> layoutHandles;

jobject javaRequest(JNIEnv* env, const CustomElementRequest& request) {
    JniScopedLocalRef<jstring> tag(env, JNIValueBridge::toJavaString(env, request.key.tag));
    JniScopedLocalRef<jstring> body(env, JNIValueBridge::toJavaString(env, request.body));
    JniScopedLocalRef<jstring> id(env, JNIValueBridge::toJavaString(env, request.stableNodeId));
    JniScopedLocalRef<jobject> attributes(env, JNIValueBridge::toJavaMap(request.attributes));
    if (jniExceptionPendingAndClear(env) || !tag.get() || !body.get() || !id.get() || !attributes.get()) throw std::runtime_error("Cannot allocate CustomElement request");
    const auto& b = JNIRuntime::bindings().customView;
    return env->NewObject(b.requestType, b.requestConstruct, static_cast<jint>(request.key.kind), tag.get(),
        static_cast<jint>(request.structure), attributes.get(), body.get(), id.get(), request.sourceRange.start,
        request.sourceRange.end, static_cast<jboolean>(request.displayMath));
}

class BitmapProduct final : public CustomElementDrawable {
public:
    BitmapProduct(JNIEnv* env, jobject bitmap) : bitmap_(env->NewGlobalRef(bitmap)) {
        if (jniExceptionPendingAndClear(env) || !bitmap_) throw std::runtime_error("Cannot retain CustomElement bitmap");
    }
    ~BitmapProduct() override { if (auto* env = JNIRuntime::environment()) env->DeleteGlobalRef(bitmap_); }
    bool paint(Graphics2D& graphics, double x, double y, double width, double height) const override {
        auto* android = dynamic_cast<Graphics2D_Android*>(&graphics);
        return android && android->drawBitmap(bitmap_, x, y, width, height);
    }
    // Bitmap backing belongs to the retained Java object, not a duplicate buffer.
    size_t memoryCost() const override { return sizeof(*this); }
private:
    jobject bitmap_;
};

std::shared_ptr<View> retainView(JNIEnv* env,jobject view,double width,double height,double depth) {
    const auto global=env->NewGlobalRef(view);
    if(jniExceptionPendingAndClear(env)||!global) throw std::runtime_error("Cannot retain CustomElement view");
    try {return std::make_shared<View_Android>(width,height,depth,global);}
    catch(...) {env->DeleteGlobalRef(global);throw;}
}

class BusinessProvider final : public CustomElementProvider {
public:
    BusinessProvider(std::shared_ptr<MLCustomViewGenerator> owner, bool concurrent, bool reuseFormula)
        : owner_(std::move(owner)), concurrent_(concurrent), reuseFormula_(reuseFormula) {}
    CustomElementThreading threading() const override { return concurrent_ ? CustomElementThreading::Concurrent : CustomElementThreading::Serialized; }
    CustomElementDeclaration declare(const CustomElementRequest& request) const override {
        return reuseFormula_ ? CustomElementDeclaration{} : owner_->declare(request);
    }
    CustomElementPreparation prepare(const CustomElementRequest& request, const CustomElementLayoutContext& context) const override {
        if (!reuseFormula_ || !request.sourceRange.isValid() || context.measureMarkdown)
            return owner_->prepare(request, context);

        // The serialized binding owns this weak index. No iterator survives
        // a provider callback, and no publication shares mutable View state.
        const auto offset = request.sourceRange.start;
        {
            auto hit = formulas_.find(offset);
            if (hit != formulas_.end() && hit->second.matches(request, context)) {
                if (auto previous = hit->second.product.lock()) {
                    auto next = copyFormula(*previous);
                    if (next) {
                        hit->second.product = next;
                        return {CustomElementStatus::Ready, std::move(next)};
                    }
                }
            }
        }
        auto result = owner_->prepare(request, context);
        if (result.status == CustomElementStatus::Ready && result.ready() && result.element->hostedView) {
            if (++insertions_ >= formulas_.size() / 2 + 32) {
                for (auto it = formulas_.begin(); it != formulas_.end();) {
                    if (it->second.product.expired()) it = formulas_.erase(it);
                    else ++it;
                }
                insertions_ = 0;
            }
            formulas_[offset] = {request, context, result.element};
        }
        return result;
    }
private:
    struct Formula {
        CustomElementRequest request;
        CustomElementLayoutContext context;
        std::weak_ptr<const PreparedCustomElement> product;

        bool matches(const CustomElementRequest& other, const CustomElementLayoutContext& layout) const {
            return request.sourceRange.end == other.sourceRange.end && request.stableNodeId == other.stableNodeId &&
                   request.displayMath == other.displayMath && request.body == other.body &&
                   request.attributes == other.attributes && context.sameLayoutInputs(layout);
        }
    };

    static std::shared_ptr<PreparedCustomElement> copyFormula(const PreparedCustomElement& previous) {
        auto* env = JNIRuntime::environment();
        if (!env) return {};
        auto view = static_cast<jobject>(previous.hostedView->getNativeView());
        JniScopedLocalRef<jclass> type(env, env->GetObjectClass(view));
        if (jniExceptionPendingAndClear(env) || !type.get()) return {};
        const auto copy = env->GetMethodID(type.get(), "copyForPublication",
                                           "()Lcom/tsuijunxi/markline/native_/utils/IView;");
        if (jniExceptionPendingAndClear(env) || !copy) return {};
        JniScopedLocalRef<jobject> child(env, env->CallObjectMethod(view, copy));
        if (jniExceptionPendingAndClear(env) || !child.get()) return {};
        auto result = std::make_shared<PreparedCustomElement>(previous);
        const auto& size = previous.size;
        result->hostedView = retainView(env, child.get(), size.width, size.height, size.depth);
        return result;
    }

    mutable std::map<int, Formula> formulas_;
    mutable size_t insertions_ = 0;
    const std::shared_ptr<MLCustomViewGenerator> owner_;
    const bool concurrent_;
    const bool reuseFormula_;
};

class ImageSizing final : public ImageSyntaxNode {
public:
    using ImageSyntaxNode::ImageSyntaxNode;
    using ImageSyntaxNode::resolvedImageData;
};
class BuiltinImageProvider final : public CustomElementProvider {
public:
    BuiltinImageProvider(std::shared_ptr<MLCustomViewGenerator> owner, std::shared_ptr<MLBuildParam> param)
        : owner_(std::move(owner)), param_(std::move(param)) {}
    CustomElementThreading threading() const override { return CustomElementThreading::Concurrent; }
    CustomElementPreparation prepare(const CustomElementRequest& request, const CustomElementLayoutContext& context) const override {
        const auto src = request.attributes.find("src");
        if (src == request.attributes.end() || src->second.empty()) return {CustomElementStatus::Unsupported, {}};
        auto param = std::make_shared<MLBuildParam>(*param_);
        if (context.constraints.maxWidth > 0) param->maxWidth = context.constraints.maxWidth;
        const auto data = ImageSizing("img", request.attributes, param).resolvedImageData(request.body);
        auto attributes = request.attributes; attributes["alt"] = data->alt;
        auto result = std::make_shared<PreparedCustomElement>();
        result->size = {data->width, data->height, 0}; result->accessibilityText = data->alt;
        result->hostedView = owner_->builtinImage(attributes, data->width, data->height);
        return {CustomElementStatus::Pending, result};
    }
private:
    const std::shared_ptr<MLCustomViewGenerator> owner_;
    const std::shared_ptr<MLBuildParam> param_;
};
}

MLCustomViewGenerator::MLCustomViewGenerator(jobject globalManager) : manager_(globalManager) {}
MLCustomViewGenerator::~MLCustomViewGenerator() { if (auto* env = JNIRuntime::environment()) env->DeleteGlobalRef(manager_); }

void MLCustomViewGenerator::configureAppearance(RenderDocumentBuilder& builder) const {
    auto* env = JNIRuntime::environment();
    if (!env) throw std::runtime_error("CustomElement JNI environment unavailable");
    const auto& b = JNIRuntime::bindings().customView;
    builder.setRootColors(std::make_shared<Color_Android>(static_cast<unsigned int>(env->GetIntField(manager_, b.foreground))),
        std::make_shared<Color_Android>(static_cast<unsigned int>(env->GetIntField(manager_, b.background))));
    builder.buildParam()->screenScale = env->GetDoubleField(manager_, b.rasterScale);
    builder.buildParam()->normalize();
}

void MLCustomViewGenerator::registerElement(CustomElementKey key, CustomElementStructure structure, bool concurrent, bool reuseFormula) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool cache = reuseFormula && !concurrent && key.kind == CustomElementKind::LaTeX &&
                       structure == CustomElementStructure::Inline;
    registrations_[std::move(key)] = {structure, concurrent, cache};
}

std::vector<std::string> MLCustomViewGenerator::allowedTags() const {
    std::vector<std::string> tags;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& registration : registrations_) if (registration.first.kind == CustomElementKind::Tag) tags.push_back(registration.first.tag);
    return tags;
}

std::shared_ptr<const CustomElementRegistrySnapshot> MLCustomViewGenerator::snapshot(const std::shared_ptr<MLBuildParam>& parameters) {
    CustomElementRegistry registry;
    registry.registerBuiltin(CustomElementKey::image(), std::make_shared<BuiltinImageProvider>(shared_from_this(), parameters));
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : registrations_) registry.registerProvider(entry.first,
        std::make_shared<BusinessProvider>(shared_from_this(), entry.second.concurrent, entry.second.reuseFormula), entry.second.structure);
    return registry.snapshot();
}

CustomElementDeclaration MLCustomViewGenerator::declare(const CustomElementRequest& request) const {
    auto* env = JNIRuntime::environment();
    if (!env) throw std::runtime_error("CustomElement JNI environment unavailable");
    JniScopedLocalRef<jobject> input(env, javaRequest(env, request));
    if (jniExceptionPendingAndClear(env) || !input.get()) throw std::runtime_error("Cannot allocate CustomElement request");
    JniScopedLocalRef<jobjectArray> result(env, static_cast<jobjectArray>(env->CallObjectMethod(manager_, JNIRuntime::bindings().customView.declare, input.get())));
    if (jniExceptionPendingAndClear(env)) throw std::runtime_error("CustomElement declaration failed");
    if (!result.get()) return {false, {}, {}};
    if (env->GetArrayLength(result.get()) != 2) throw std::invalid_argument("Invalid CustomElement declaration");
    JniScopedLocalRef<jstring> id(env, static_cast<jstring>(env->GetObjectArrayElement(result.get(), 0)));
    JniScopedLocalRef<jstring> source(env, static_cast<jstring>(env->GetObjectArrayElement(result.get(), 1)));
    return {true, JNIValueBridge::toString(env, id.get()), JNIValueBridge::toString(env, source.get())};
}

CustomElementPreparation MLCustomViewGenerator::prepare(const CustomElementRequest& request, const CustomElementLayoutContext& context) const {
    auto* env = JNIRuntime::environment();
    if (!env) return {CustomElementStatus::Failed, {}};
    auto access = std::make_shared<LayoutAccess>(); access->context = context;
    const auto handle = context.measureMarkdown ? layoutHandles.insert(access) : 0;
    if (context.measureMarkdown && !handle) throw std::runtime_error("CustomElement measurement capacity exceeded");
    struct Release { jlong handle; ~Release() { if (handle) layoutHandles.remove(handle); } } release{handle};
    JniScopedLocalRef<jobject> input(env, javaRequest(env, request));
    if (jniExceptionPendingAndClear(env) || !input.get()) throw std::runtime_error("Cannot allocate CustomElement request");
    JniScopedLocalRef<jstring> font(env, JNIValueBridge::toJavaString(env, context.fontName));
    JniScopedLocalRef<jdoubleArray> dimensions(env, env->NewDoubleArray(6));
    const jdouble values[] = {context.constraints.minWidth, context.constraints.maxWidth, context.constraints.minHeight,
        context.constraints.maxHeight, context.fontSize, context.rasterScale};
    if (jniExceptionPendingAndClear(env) || !dimensions.get() || !font.get()) return {CustomElementStatus::Failed, {}};
    env->SetDoubleArrayRegion(dimensions.get(), 0, 6, values);
    if (jniExceptionPendingAndClear(env)) return {CustomElementStatus::Failed, {}};
    const auto foreground = std::dynamic_pointer_cast<Color_Android>(context.foreground);
    const auto background = std::dynamic_pointer_cast<Color_Android>(context.background);
    const auto& b = JNIRuntime::bindings().customView;
    JniScopedLocalRef<jobject> layout(env, env->NewObject(b.contextType, b.contextConstruct, dimensions.get(), font.get(), context.fontStyle,
        foreground ? foreground->argb : static_cast<jint>(0xff1f2937), background ? background->argb : static_cast<jint>(0xffffffff), handle));
    if (jniExceptionPendingAndClear(env) || !layout.get()) return {CustomElementStatus::Failed, {}};
    JniScopedLocalRef<jobject> product(env, env->CallObjectMethod(manager_, b.prepare, input.get(), layout.get()));
    if (jniExceptionPendingAndClear(env) || !product.get()) return {CustomElementStatus::Failed, {}};
    JniScopedLocalRef<jdoubleArray> geometry(env, static_cast<jdoubleArray>(env->GetObjectField(product.get(), b.dimensions)));
    if (jniExceptionPendingAndClear(env) || !geometry.get() || env->GetArrayLength(geometry.get()) != 8) return {CustomElementStatus::Failed, {}};
    jdouble size[8]; env->GetDoubleArrayRegion(geometry.get(), 0, 8, size);
    auto result = std::make_shared<PreparedCustomElement>();
    result->size = {size[0], size[1], size[2]}; result->markdownRect = {size[3], size[4], size[5], size[6]};
    JniScopedLocalRef<jobject> bitmap(env, env->GetObjectField(product.get(), b.bitmap));
    JniScopedLocalRef<jobject> view(env, env->GetObjectField(product.get(), b.view));
    JniScopedLocalRef<jstring> alt(env, static_cast<jstring>(env->GetObjectField(product.get(), b.accessibilityText)));
    result->accessibilityText = JNIValueBridge::toString(env, alt.get());
    if (bitmap.get()) {
        result->presentation = CustomElementPresentation::Drawable;
        result->drawable = std::make_shared<BitmapProduct>(env, bitmap.get());
    } else if (view.get()) {
        result->hostedView = retainView(env,view.get(),size[0],size[1],size[2]);
    }
    return {static_cast<CustomElementStatus>(static_cast<int>(size[7])), result};
}

std::shared_ptr<View> MLCustomViewGenerator::builtinImage(const std::map<std::string, std::string>& attributes, double width, double height) const {
    auto* env = JNIRuntime::environment();
    if (!env) return {};
    JniScopedLocalRef<jobject> info(env, JNIValueBridge::toJavaMap(attributes));
    JniScopedLocalRef<jobject> view(env, env->CallObjectMethod(manager_, JNIRuntime::bindings().customView.builtinImage, info.get(), width, height));
    if (jniExceptionPendingAndClear(env) || !view.get()) return {};
    return retainView(env,view.get(),width,height,0);
}
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_native_1_plugin_CustomElementProviderManager_nCreate(JNIEnv* env, jobject, jobject manager) {
    const auto retained = env->NewGlobalRef(manager);
    if (!retained || env->ExceptionCheck()) return 0;
    std::shared_ptr<md::MLCustomViewGenerator> owner;
    try { owner=std::make_shared<md::MLCustomViewGenerator>(retained); }
    catch (...) { env->DeleteGlobalRef(retained); return 0; }
    try { return md::AndroidCustomGeneratorHandleRegistry::insert(std::move(owner)); }
    catch (...) { return 0; }
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_native_1_plugin_CustomElementProviderManager_nFinalize(JNIEnv*, jobject, jlong handle) {
    md::AndroidCustomGeneratorHandleRegistry::remove(handle);
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_native_1_plugin_CustomElementProviderManager_nRegister(JNIEnv* env, jobject, jlong handle, jint kind, jstring tag, jint structure, jboolean concurrent, jboolean reuseFormula) {
    try {
        auto owner = md::AndroidCustomGeneratorHandleRegistry::acquire(handle);
        if (!owner) throw std::invalid_argument("CustomElement provider handle expired");
        md::CustomElementKey key{static_cast<md::CustomElementKind>(kind), md::JNIValueBridge::toString(env, tag)};
        owner->registerElement(std::move(key), static_cast<md::CustomElementStructure>(structure), concurrent, reuseFormula);
    } catch (const std::exception& error) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), error.what()); }
}
extern "C" JNIEXPORT jdouble JNICALL Java_com_tsuijunxi_markline_api_CustomElementContext_nMeasure(JNIEnv* env, jobject, jlong handle, jdouble width) {
    const auto access = md::layoutHandles.acquire(handle);
    if (!access || access->owner != std::this_thread::get_id()) {
        env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), "CustomElement measurement context expired"); return 0;
    }
    try { return access->context.measureMarkdown(width); }
    catch (const std::exception& error) { env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), error.what()); return 0; }
}
