#include "CustomElementRegistry.h"

#include <atomic>
#include <stdexcept>
#include <utility>

namespace md {
namespace {
std::atomic<uint64_t> nextBinding{1};
// One gate also prevents lock-order inversions between nested providers in two
// parallel builds. Pure, thread-safe providers explicitly opt out with Concurrent.
std::recursive_mutex providerGate;
}  // namespace

CustomElementBinding::CustomElementBinding(std::shared_ptr<const CustomElementProvider> provider,
                                           CustomElementStructure structure)
    : provider_(std::move(provider)),
      structure_(structure),
      identity_(nextBinding.fetch_add(1, std::memory_order_relaxed)),
      threading_(provider_->threading()) {
    if (threading_ != CustomElementThreading::Serialized && threading_ != CustomElementThreading::Concurrent)
        throw std::invalid_argument("Invalid custom element threading policy");
}

CustomElementDeclaration CustomElementBinding::declare(const CustomElementRequest& request) const {
    std::unique_lock<std::recursive_mutex> lock(providerGate, std::defer_lock);
    if (threading_ == CustomElementThreading::Serialized)
        lock.lock();
    return provider_->declare(request);
}

CustomElementPreparation CustomElementBinding::prepare(const CustomElementRequest& request,
                                                       const CustomElementLayoutContext& context) const {
    std::unique_lock<std::recursive_mutex> lock(providerGate, std::defer_lock);
    if (threading_ == CustomElementThreading::Serialized)
        lock.lock();
    auto result = provider_->prepare(request, context);
    if ((result.status == CustomElementStatus::Ready || result.status == CustomElementStatus::Pending) &&
        !result.ready())
        throw std::invalid_argument("Custom element returned invalid preparation data");
    if (result.ready() && request.structure != CustomElementStructure::MarkdownContainer) {
        const auto& body = result.element->markdownRect;
        if (body.x != 0 || body.y != 0 || body.width != 0 || body.height != 0)
            throw std::invalid_argument("Only a Markdown container can reserve a child region");
    }
    return result;
}

ResolvedCustomElement CustomElementRegistrySnapshot::resolve(const CustomElementRequest& request) const {
    const auto found = entries_.find(request.key);
    if (found == entries_.end())
        return {};
    const auto& entry = found->second;
    for (const auto& binding : {entry.business, entry.builtin}) {
        if (!binding)
            continue;
        auto declaration = binding->declare(request);
        if (!declaration.handled)
            continue;
        if (binding->structure() == CustomElementStructure::MarkdownContainer && declaration.markdownIdentifier.empty())
            throw std::invalid_argument("Custom element container must declare its Markdown identity");
        return {binding, std::move(declaration)};
    }
    return {};
}

bool CustomElementRegistrySnapshot::contains(const CustomElementKey& key) const {
    return entries_.find(key) != entries_.end();
}

CustomElementStructure CustomElementRegistrySnapshot::structure(const CustomElementKey& key) const {
    const auto found = entries_.find(key);
    if (found == entries_.end())
        return CustomElementStructure::Inline;
    const auto& entry = found->second;
    return (entry.business ? entry.business : entry.builtin)->structure();
}

void CustomElementRegistry::install(CustomElementKey key, std::shared_ptr<const CustomElementProvider> provider,
                                    CustomElementStructure structure, bool builtin) {
    if (!provider)
        throw std::invalid_argument("Missing custom element provider");
    if (key.kind != CustomElementKind::Tag && key.kind != CustomElementKind::Image &&
        key.kind != CustomElementKind::LaTeX)
        throw std::invalid_argument("Invalid custom element kind");
    if (structure != CustomElementStructure::Inline && structure != CustomElementStructure::Block &&
        structure != CustomElementStructure::MarkdownContainer)
        throw std::invalid_argument("Invalid custom element structure");
    if (key.kind == CustomElementKind::Tag)
        key = CustomElementKey::customTag(key.tag);
    else if (!key.tag.empty())
        throw std::invalid_argument("Built-in custom element keys cannot have tag names");
    if (key.kind != CustomElementKind::Tag && structure != CustomElementStructure::Inline)
        throw std::invalid_argument("Image and LaTeX registrations use their intrinsic syntax structure");
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = state_.entries_.find(key);
    const auto other =
        found == state_.entries_.end() ? nullptr : (builtin ? found->second.business : found->second.builtin);
    if (other && other->structure() != structure)
        throw std::invalid_argument("A custom element override cannot change its declared structure");
    auto binding =
        std::shared_ptr<const CustomElementBinding>(new CustomElementBinding(std::move(provider), structure));
    auto& entry = state_.entries_[key];
    (builtin ? entry.builtin : entry.business) = std::move(binding);
}

void CustomElementRegistry::registerBuiltin(CustomElementKey key, std::shared_ptr<const CustomElementProvider> provider,
                                            CustomElementStructure structure) {
    install(std::move(key), std::move(provider), structure, true);
}

void CustomElementRegistry::registerProvider(CustomElementKey key,
                                             std::shared_ptr<const CustomElementProvider> provider,
                                             CustomElementStructure structure) {
    install(std::move(key), std::move(provider), structure, false);
}

std::shared_ptr<const CustomElementRegistrySnapshot> CustomElementRegistry::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::make_shared<const CustomElementRegistrySnapshot>(state_);
}

}  // namespace md
