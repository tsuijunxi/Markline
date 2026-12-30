#include "PortableCustomElementProvider.h"

#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>

#include "CustomElementRasterDrawable.h"
#include "PortablePlatform.h"
#include "PortableImageElement.h"
#include "RenderDocumentBuilder.h"
#include "ImageSyntaxNode.h"

struct MarklineCustomElementHandler {
    std::atomic<size_t> references{1};
    const MarklineCustomElementDispatch dispatch;
    void* const userData;
    MarklineCustomElementHandler(MarklineCustomElementDispatch callback, void* data)
        : dispatch(callback), userData(data) {}
    ~MarklineCustomElementHandler() {
        dispatch(userData, nullptr);
    }
};

namespace md {
namespace {
struct OwnedResult {
    CustomElementDeclaration declaration;
    CustomElementStatus status = CustomElementStatus::Failed;
    ResourceSize size;
    FrameRect markdownRect;
    int presentation = 1;
    std::string accessibilityText;
    uint64_t token = 0, revision = 0;
    std::vector<uint8_t> png;
    std::shared_ptr<const PortableCustomElementLease> lease;
};
struct MeasureTask {
    uint64_t id;
    double width;
};
std::shared_ptr<PortableCustomElementLease> makeLease(std::shared_ptr<MarklineCustomElementHandler> handler);
struct PendingElement {
    const std::shared_ptr<MarklineCustomElementHandler> handler;
    const CustomElementRequest request;
    const CustomElementLayoutContext context;
    const std::shared_ptr<PortableCustomElementLease> lease;
    std::vector<MarklineAttributeView> attributes;
    std::mutex mutex;
    std::condition_variable ready;
    bool completed = false;
    MarklineStatus transport = MARKLINE_INTERNAL_ERROR;
    OwnedResult result;
    std::deque<MeasureTask> measures;
    std::set<uint64_t> measureIds;
    PendingElement(std::shared_ptr<MarklineCustomElementHandler> owner, const CustomElementRequest& input,
                   const CustomElementLayoutContext& layout)
        : handler(std::move(owner)), request(input), context(layout), lease(makeLease(handler)) {
        attributes.reserve(request.attributes.size());
        for (const auto& value : request.attributes)
            attributes.push_back({value.first.data(), value.first.size(), value.second.data(), value.second.size()});
    }
};
MarklineCustomElementUtf8 utf8(const std::string& text) {
    return {text.data(), text.size()};
}
std::string copyText(MarklineCustomElementUtf8 value, size_t limit = 16 * 1024 * 1024) {
    if (value.length > limit || (value.length && !value.data))
        throw std::invalid_argument("Invalid CustomElement string span");
    return value.length ? std::string(value.data, value.length) : std::string();
}
}  // namespace
}  // namespace md

struct MarklineCustomElementEvent {
    const std::shared_ptr<MarklineCustomElementHandler> handler;
    const std::shared_ptr<md::PendingElement> state;
    const int operation;
    uint64_t measureId = 0, token = 0;
    MarklineStatus measureStatus = MARKLINE_OK;
    double measureWidth = 0, measureHeight = 0;
    MarklineCustomElementEvent(std::shared_ptr<md::PendingElement> state, int operation)
        : handler(state->handler), state(std::move(state)), operation(operation) {}
    MarklineCustomElementEvent(std::shared_ptr<MarklineCustomElementHandler> handler, uint64_t token)
        : handler(std::move(handler)), operation(MARKLINE_CUSTOM_ELEMENT_RELEASE_PRODUCT), token(token) {}
    ~MarklineCustomElementEvent() {
        if (operation == MARKLINE_CUSTOM_ELEMENT_MARKDOWN_MEASURED && state) {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->measureIds.erase(measureId);
        }
    }
};

namespace md {
class PortableCustomElementLease final {
   public:
    explicit PortableCustomElementLease(std::shared_ptr<MarklineCustomElementHandler> handler)
        : release_(new MarklineCustomElementEvent(std::move(handler), 0)) {}
    void accept(uint64_t token) {
        if (release_->token && release_->token != token)
            throw std::invalid_argument("CustomElement token already assigned");
        release_->token = token;
    }
    ~PortableCustomElementLease() {
        if (!release_->token)
            return;
        // Preallocated before invoking host code: destruction never allocates.
        auto* event = release_.release();
        const auto owner = event->handler;
        owner->dispatch(owner->userData, event);
    }

   private:
    std::unique_ptr<MarklineCustomElementEvent> release_;
};

PortablePreparedElementView::PortablePreparedElementView(CustomElementRequest request, ResourceSize size,
                                                         FrameRect markdownRect, CustomElementStatus status,
                                                         uint64_t token, uint64_t revision,
                                                         std::shared_ptr<const PortableCustomElementLease> lease)
    : request(std::move(request)),
      size(size),
      markdownRect(markdownRect),
      status(status),
      token(token),
      revision(revision),
      lease_(std::move(lease)) {}

namespace {
std::shared_ptr<PortableCustomElementLease> makeLease(std::shared_ptr<MarklineCustomElementHandler> handler) {
    return std::make_shared<PortableCustomElementLease>(std::move(handler));
}
class LeasedDrawing final : public CustomElementDrawable {
   public:
    LeasedDrawing(std::shared_ptr<const CustomElementDrawable> drawing,
                  std::shared_ptr<const PortableCustomElementLease> lease)
        : drawing_(std::move(drawing)), lease_(std::move(lease)) {}
    bool paint(Graphics2D& graphics, double x, double y, double width, double height) const override {
        return drawing_->paint(graphics, x, y, width, height);
    }
    size_t memoryCost() const override {
        return sizeof(*this) + drawing_->memoryCost();
    }

   private:
    const std::shared_ptr<const CustomElementDrawable> drawing_;
    const std::shared_ptr<const PortableCustomElementLease> lease_;
};

OwnedResult copyResult(const MarklineCustomElementResult& input, int operation,
                       const std::shared_ptr<PendingElement>& state) {
    OwnedResult result;
    result.token = input.product_token;
    result.revision = input.revision;
    if (operation == MARKLINE_CUSTOM_ELEMENT_DECLARE) {
        result.declaration = {input.handled != 0, copyText(input.markdown_identifier, 4096),
                              copyText(input.markdown_source)};
        return result;
    }
    if (input.product_token) {
        state->lease->accept(input.product_token);
        result.lease = state->lease;
    }
    if (input.status < MARKLINE_CUSTOM_ELEMENT_READY || input.status > MARKLINE_CUSTOM_ELEMENT_CANCELLED)
        throw std::invalid_argument("Invalid CustomElement status");
    result.status = static_cast<CustomElementStatus>(input.status);
    result.size = {input.size.width, input.size.height, input.size.depth};
    result.markdownRect = {input.markdown_rect.x, input.markdown_rect.y, input.markdown_rect.width,
                           input.markdown_rect.height};
    result.accessibilityText = copyText(input.accessibility_text, 1024 * 1024);
    result.presentation = input.presentation;
    if (result.status != CustomElementStatus::Ready && result.status != CustomElementStatus::Pending)
        return result;
    if (input.presentation == 0) {
        if (!input.png_size || input.png_size > 16 * 1024 * 1024 || !input.png)
            throw std::invalid_argument("Invalid CustomElement drawable");
        result.png.assign(input.png, input.png + input.png_size);
    } else if (input.presentation != 1 || !input.product_token)
        throw std::invalid_argument("Invalid CustomElement hosted product");
    return result;
}

OwnedResult invoke(const std::shared_ptr<MarklineCustomElementHandler>& handler, int operation,
                   const CustomElementRequest& request, const CustomElementLayoutContext& context) {
    auto state = std::make_shared<PendingElement>(handler, request, context);
    handler->dispatch(handler->userData, new MarklineCustomElementEvent(state, operation));
    std::unique_lock<std::mutex> lock(state->mutex);
    while (!state->completed || !state->measures.empty()) {
        state->ready.wait(lock, [&] { return state->completed || !state->measures.empty(); });
        if (state->measures.empty())
            break;
        const auto measure = state->measures.front();
        state->measures.pop_front();
        lock.unlock();
        auto* event = new MarklineCustomElementEvent(state, MARKLINE_CUSTOM_ELEMENT_MARKDOWN_MEASURED);
        event->measureId = measure.id;
        event->measureWidth = measure.width;
        try {
            event->measureHeight = state->context.measureMarkdown(measure.width);
        } catch (const std::invalid_argument&) {
            event->measureStatus = MARKLINE_INVALID_ARGUMENT;
        } catch (...) {
            event->measureStatus = MARKLINE_INTERNAL_ERROR;
        }
        handler->dispatch(handler->userData, event);
        lock.lock();
    }
    if (state->transport != MARKLINE_OK)
        throw std::runtime_error("CustomElement host callback failed");
    return std::move(state->result);
}

class PortableImageSizing final : public ImageSyntaxNode {
public:
    using ImageSyntaxNode::ImageSyntaxNode;
    using ImageSyntaxNode::resolvedImageData;
};
class PortableImageProvider final : public CustomElementProvider {
public:
    explicit PortableImageProvider(std::shared_ptr<MLBuildParam> param) : param_(std::move(param)) {}
    CustomElementThreading threading() const override { return CustomElementThreading::Concurrent; }
    CustomElementPreparation prepare(const CustomElementRequest& request, const CustomElementLayoutContext& context) const override {
        const auto src = request.attributes.find("src");
        if (src == request.attributes.end() || src->second.empty()) return {CustomElementStatus::Unsupported, {}};
        auto param = std::make_shared<MLBuildParam>(*param_);
        if (context.constraints.maxWidth > 0) param->maxWidth = context.constraints.maxWidth;
        const auto data = PortableImageSizing("img", request.attributes, param).resolvedImageData(request.body);
        auto product = std::make_shared<PreparedCustomElement>();
        product->size = {data->width, data->height, 0}; product->accessibilityText = data->alt;
        product->hostedView = std::make_shared<PortableImageElement>(product->size);
        return {CustomElementStatus::Pending, product};
    }
private:
    const std::shared_ptr<MLBuildParam> param_;
};

// Owned by a single provider registration. Never cache a mounted View or a
// layout callback. Previously published documents retain their own token lease.
struct PreparedHost {
    CustomElementRequest request;
    CustomElementLayoutContext layout;
    OwnedResult result;

    bool matches(const CustomElementRequest& input, const CustomElementLayoutContext& context) const {
        return request.sourceRange.start == input.sourceRange.start && request.sourceRange.end == input.sourceRange.end &&
               request.key == input.key && request.structure == input.structure &&
               request.stableNodeId == input.stableNodeId && request.displayMath == input.displayMath &&
               request.body == input.body && request.attributes == input.attributes && layout.sameLayoutInputs(context);
    }
};

// A document owns the token. The index keeps no strong reference to its
// factory, so an edit or document release can reclaim old formula drawings.
struct LiveFormula {
    PreparedHost host;
    std::weak_ptr<const PortableCustomElementLease> lease;
};

class HostProvider final : public CustomElementProvider {
   public:
    HostProvider(std::shared_ptr<MarklineCustomElementHandler> handler, uint32_t flags)
        : handler_(std::move(handler)), flags_(flags) {}
    CustomElementThreading threading() const override {
        return flags_ & MARKLINE_CUSTOM_ELEMENT_CONCURRENT ? CustomElementThreading::Concurrent
                                                           : CustomElementThreading::Serialized;
    }
    CustomElementDeclaration declare(const CustomElementRequest& request) const override {
        return flags_ & MARKLINE_CUSTOM_ELEMENT_HAS_DECLARATION
                   ? invoke(handler_, MARKLINE_CUSTOM_ELEMENT_DECLARE, request, {}).declaration
                   : CustomElementDeclaration{};
    }
    CustomElementPreparation prepare(const CustomElementRequest& request,
                                     const CustomElementLayoutContext& context) const override {
        // CustomElementBinding serializes these calls. Concurrent providers
        // cannot opt in. Do not hold an iterator across a host callback.
        if ((flags_ & MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX) && request.key.kind == CustomElementKind::LaTeX &&
            request.sourceRange.isValid() && !context.measureMarkdown)
            return prepareFormula(request, context);
        const bool cache = (flags_ & MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE) &&
                           request.key.kind == CustomElementKind::Image &&
                           request.structure == CustomElementStructure::Inline && !context.measureMarkdown;
        if (cache) {
            for (auto it = images_.begin(); it != images_.end(); ++it) {
                if (!it->matches(request, context)) continue;
                images_.splice(images_.begin(), images_, it);
                return materialize(request, images_.front().result);
            }
        }
        auto result = invoke(handler_, MARKLINE_CUSTOM_ELEMENT_PREPARE, request, context);
        if (cache && result.status == CustomElementStatus::Ready && result.presentation == 1) {
            auto prepared = materialize(request, result);
            const auto& rect = result.markdownRect;
            if (prepared.ready() && rect.x == 0 && rect.y == 0 && rect.width == 0 && rect.height == 0) {
                images_.push_front({request, context, std::move(result)});
                if (images_.size() > 32) images_.pop_back();
            }
            return prepared;
        }
        return materialize(request, std::move(result));
    }

   private:
    static CustomElementPreparation materialize(const CustomElementRequest& request, OwnedResult result) {
        if (result.status != CustomElementStatus::Ready && result.status != CustomElementStatus::Pending)
            return {result.status, {}};
        auto product = std::make_shared<PreparedCustomElement>();
        product->size = result.size;
        product->markdownRect = result.markdownRect;
        product->accessibilityText = std::move(result.accessibilityText);
        if (result.presentation == 0) {
            product->presentation = CustomElementPresentation::Drawable;
            auto drawing = CustomElementRasterDrawable::create(std::move(result.png));
            if (!drawing)
                return {CustomElementStatus::Failed, {}};
            product->drawable = result.lease ? std::make_shared<const LeasedDrawing>(drawing, result.lease)
                                             : std::shared_ptr<const CustomElementDrawable>(drawing);
        } else
            product->hostedView =
                std::make_shared<PortablePreparedElementView>(request, result.size, result.markdownRect, result.status,
                                                              result.token, result.revision, std::move(result.lease));
        return {result.status, product};
    }

    CustomElementPreparation prepareFormula(const CustomElementRequest& request,
                                             const CustomElementLayoutContext& context) const {
        const int offset = request.sourceRange.start;
        {
            const auto it = formulas_.find(offset);
            if (it != formulas_.end() && it->second.host.matches(request, context)) {
                if (auto lease = it->second.lease.lock()) {
                    auto result = it->second.host.result;
                    result.lease = std::move(lease);
                    return materialize(request, std::move(result));
                }
            }
        }
        auto result = invoke(handler_, MARKLINE_CUSTOM_ELEMENT_PREPARE, request, context);
        if (result.status != CustomElementStatus::Ready || result.presentation != 1 || !result.lease)
            return materialize(request, std::move(result));
        auto prepared = materialize(request, result);
        const auto& rect = result.markdownRect;
        if (prepared.ready() && rect.x == 0 && rect.y == 0 && rect.width == 0 && rect.height == 0) {
            // Sweep stale keys amortized over insertions, never on the hit path.
            if (++insertions_ >= formulas_.size() / 2 + 32) {
                for (auto it = formulas_.begin(); it != formulas_.end();) {
                    if (it->second.lease.expired()) it = formulas_.erase(it);
                    else ++it;
                }
                insertions_ = 0;
            }
            std::weak_ptr<const PortableCustomElementLease> lease = result.lease;
            result.lease.reset();
            formulas_[offset] = {{request, context, std::move(result)}, std::move(lease)};
        }
        return prepared;
    }

    mutable size_t insertions_ = 0;
    mutable std::map<int, LiveFormula> formulas_;
    mutable std::list<PreparedHost> images_;
    const std::shared_ptr<MarklineCustomElementHandler> handler_;
    const uint32_t flags_;
};
}  // namespace

void configurePortableCustomElements(RenderDocumentBuilder& builder,PortableCustomElementDefinitions elements) {
    CustomElementRegistry registry;
    registry.registerBuiltin(CustomElementKey::image(),std::make_shared<PortableImageProvider>(builder.buildParam()));
    MarkdownExtensionOptions options;
    options.overrides.push_back({MarkdownExtensionId::LatexMathSpans,builder.buildParam()->enableMath});
    if(elements) for(const auto& definition:*elements) {
        registry.registerProvider(definition.key,definition.provider,definition.structure);
        if(definition.key.kind==CustomElementKind::Tag) options.allowedCustomHtmlTags.push_back(definition.key.tag);
    }
    builder.setExtensionOptions(options);
    builder.setCustomElementRegistry(registry.snapshot());
}

bool validPortableCustomElements(const MarklineCustomElementDefinition* definitions, size_t count) {
    if (count > 4096 || (count && !definitions))
        return false;
    try {
        for (size_t i = 0; i < count; ++i) {
            const auto& value = definitions[i];
            constexpr uint32_t known = MARKLINE_CUSTOM_ELEMENT_HAS_DECLARATION | MARKLINE_CUSTOM_ELEMENT_CONCURRENT |
                                       MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE | MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX;
            if ((value.flags & MARKLINE_CUSTOM_ELEMENT_CACHE_LATEX) &&
                (value.kind != MARKLINE_CUSTOM_ELEMENT_LATEX || (value.flags & MARKLINE_CUSTOM_ELEMENT_CONCURRENT)))
                return false;
            if ((value.flags & MARKLINE_CUSTOM_ELEMENT_CACHE_IMAGE) &&
                (value.kind != MARKLINE_CUSTOM_ELEMENT_IMAGE || (value.flags & MARKLINE_CUSTOM_ELEMENT_CONCURRENT)))
                return false;
            if (!value.handler || (value.flags & ~known) || value.kind < 0 || value.kind > 2 ||
                value.structure < 0 || value.structure > 2)
                return false;
            const auto tag = copyText(value.tag, 128);
            if (value.kind == MARKLINE_CUSTOM_ELEMENT_TAG) {
                const auto key = CustomElementKey::customTag(tag);
                if (key.kind != CustomElementKind::Tag && value.structure != MARKLINE_CUSTOM_ELEMENT_INLINE)
                    return false;
            } else if (!tag.empty() || value.structure != MARKLINE_CUSTOM_ELEMENT_INLINE)
                return false;
        }
    } catch (...) {
        return false;
    }
    return true;
}

PortableCustomElementDefinitions copyPortableCustomElements(const MarklineCustomElementDefinition* definitions,
                                                            size_t count) {
    if (!validPortableCustomElements(definitions, count))
        throw std::invalid_argument("Invalid CustomElement definitions");
    auto result = std::make_shared<std::vector<PortableCustomElementDefinition>>();
    result->reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& value = definitions[i];
        value.handler->references.fetch_add(1);
        auto owner =
            std::shared_ptr<MarklineCustomElementHandler>(value.handler, markline_custom_element_handler_release);
        CustomElementKey key = value.kind == 0   ? CustomElementKey::customTag(copyText(value.tag, 128))
                               : value.kind == 1 ? CustomElementKey::image()
                                                 : CustomElementKey::latex();
        result->push_back({std::move(key), static_cast<CustomElementStructure>(value.structure),
                           std::make_shared<const HostProvider>(std::move(owner), value.flags)});
    }
    return result;
}
}  // namespace md

extern "C" {
MarklineStatus markline_custom_element_handler_create(MarklineCustomElementDispatch dispatch, void* data,
                                                      MarklineCustomElementHandler** output) {
    if (!output)
        return MARKLINE_INVALID_ARGUMENT;
    *output = nullptr;
    if (!dispatch)
        return MARKLINE_INVALID_ARGUMENT;
    try {
        *output = new MarklineCustomElementHandler(dispatch, data);
        return MARKLINE_OK;
    } catch (const std::bad_alloc&) {
        return MARKLINE_OUT_OF_MEMORY;
    } catch (...) {
        return MARKLINE_INTERNAL_ERROR;
    }
}
void markline_custom_element_handler_release(MarklineCustomElementHandler* handler) {
    if (handler && handler->references.fetch_sub(1) == 1)
        delete handler;
}
MarklineStatus markline_custom_element_event_view(const MarklineCustomElementEvent* event,
                                                  MarklineCustomElementEventView* output) {
    if (!event || !output)
        return MARKLINE_INVALID_ARGUMENT;
    *output = {};
    output->operation = event->operation;
    output->measure_id = event->measureId;
    output->measure_status = event->measureStatus;
    output->measure_width = event->measureWidth;
    output->measure_height = event->measureHeight;
    output->product_token = event->token;
    if (!event->state)
        return MARKLINE_OK;
    const auto& state = *event->state;
    const auto& input = state.request;
    output->input = {static_cast<int32_t>(input.key.kind),
                     static_cast<int32_t>(input.structure),
                     md::utf8(input.key.tag),
                     md::utf8(input.body),
                     md::utf8(input.stableNodeId),
                     state.attributes.data(),
                     state.attributes.size(),
                     input.sourceRange.start,
                     input.sourceRange.end,
                     input.displayMath ? 1 : 0};
    const auto& c = state.context;
    const auto foreground = std::dynamic_pointer_cast<md::PortableColor>(c.foreground);
    const auto background = std::dynamic_pointer_cast<md::PortableColor>(c.background);
    output->context = {c.constraints.minWidth,
                       c.constraints.maxWidth,
                       c.constraints.minHeight,
                       c.constraints.maxHeight,
                       md::utf8(c.fontName),
                       c.fontSize,
                       c.rasterScale,
                       c.fontStyle,
                       foreground ? foreground->argb : 0xff1f2937,
                       background ? background->argb : 0,
                       c.measureMarkdown ? 1 : 0};
    return MARKLINE_OK;
}
MarklineStatus markline_custom_element_complete(MarklineCustomElementEvent* event, MarklineStatus status,
                                                const MarklineCustomElementResult* input) {
    if (!event || !event->state ||
        (event->operation != MARKLINE_CUSTOM_ELEMENT_DECLARE && event->operation != MARKLINE_CUSTOM_ELEMENT_PREPARE))
        return MARKLINE_INVALID_ARGUMENT;
    md::OwnedResult result;
    MarklineStatus accepted = MARKLINE_OK;
    try {
        if (status == MARKLINE_OK) {
            if (!input)
                accepted = status = MARKLINE_INVALID_ARGUMENT;
            else
                result = md::copyResult(*input, event->operation, event->state);
        }
    } catch (const std::bad_alloc&) {
        accepted = status = MARKLINE_OUT_OF_MEMORY;
    } catch (...) {
        accepted = status = MARKLINE_INVALID_ARGUMENT;
    }
    const auto state = event->state;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->completed)
            return MARKLINE_INVALID_ARGUMENT;
        state->transport = status;
        state->result = std::move(result);
        state->completed = true;
        state->ready.notify_one();
    }
    delete event;
    return accepted;
}
void markline_custom_element_event_release(MarklineCustomElementEvent* event) {
    if (!event)
        return;
    if (event->operation == MARKLINE_CUSTOM_ELEMENT_DECLARE || event->operation == MARKLINE_CUSTOM_ELEMENT_PREPARE) {
        markline_custom_element_complete(event, MARKLINE_INTERNAL_ERROR, nullptr);
        return;
    }
    delete event;
}
MarklineStatus markline_custom_element_measure_markdown(MarklineCustomElementEvent* event, uint64_t id, double width) {
    if (!event || !event->state || event->operation != MARKLINE_CUSTOM_ELEMENT_PREPARE || !id ||
        !std::isfinite(width) || width <= 0)
        return MARKLINE_INVALID_ARGUMENT;
    const auto& state = event->state;
    std::lock_guard<std::mutex> lock(state->mutex);
    if (state->completed || !state->context.measureMarkdown || state->measureIds.size() >= 64 ||
        state->measureIds.count(id) ||
        (state->context.constraints.maxWidth > 0 && width > state->context.constraints.maxWidth))
        return MARKLINE_INVALID_ARGUMENT;
    state->measureIds.insert(id);
    state->measures.push_back({id, width});
    state->ready.notify_one();
    return MARKLINE_OK;
}
}
