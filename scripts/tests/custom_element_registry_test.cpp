#include <atomic>
#include <cassert>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

#include "CustomElementRegistry.h"

using namespace md;

namespace {
class Drawing final : public CustomElementDrawable {
   public:
    bool paint(Graphics2D&, double, double, double, double) const override {
        return true;
    }
    size_t memoryCost() const override {
        return 0;
    }
};

class Provider final : public CustomElementProvider {
   public:
    explicit Provider(double width, bool handles = true) : width(width), handles(handles) {}
    double width;
    bool handles;
    bool fail = false;
    mutable std::atomic<int> active{0}, overlap{0}, calls{0};

    CustomElementDeclaration declare(const CustomElementRequest&) const override {
        return {handles, {}, {}};
    }

    CustomElementPreparation prepare(const CustomElementRequest&, const CustomElementLayoutContext&) const override {
        if (active.fetch_add(1) != 0)
            ++overlap;
        ++calls;
        std::this_thread::yield();
        auto element = std::make_shared<PreparedCustomElement>();
        element->size = {width, 12, 3};
        element->presentation = CustomElementPresentation::Drawable;
        element->drawable = std::make_shared<Drawing>();
        --active;
        return {fail ? CustomElementStatus::Failed : CustomElementStatus::Ready, element};
    }
};

template <class F>
void rejects(F action) {
    bool rejected = false;
    try {
        action();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
}
}  // namespace

int main() {
    const auto image = CustomElementKey::image();
    assert(CustomElementKey::customTag("IMG") == image);
    assert(CustomElementKey::customTag("Badge") == CustomElementKey::customTag("badge"));
    assert(!(CustomElementKey::customTag("latex") == CustomElementKey::latex()));
    for (const auto* tag : {"", " leading", "trailing ", "1badge", "b/", "a.b"})
        rejects([&] { CustomElementKey::customTag(tag); });

    CustomElementRegistry registry;
    auto builtin = std::make_shared<Provider>(10);
    auto business = std::make_shared<Provider>(20);
    registry.registerBuiltin(image, builtin);
    const auto original = registry.snapshot();
    registry.registerProvider(image, business);
    const auto overridden = registry.snapshot();
    CustomElementRequest request;
    request.key = image;
    CustomElementLayoutContext context;
    assert(original->resolve(request).binding->prepare(request, context).element->size.width == 10);
    auto selected = overridden->resolve(request);
    assert(selected.binding->prepare(request, context).element->size.width == 20);
    assert(builtin->calls == 1 && business->calls == 1);
    const auto pinnedIdentity = selected.binding->identity();

    auto replacement = std::make_shared<Provider>(30);
    registry.registerProvider(image, replacement);
    assert(registry.snapshot()->resolve(request).binding->identity() != pinnedIdentity);
    assert(overridden->resolve(request).binding->identity() == pinnedIdentity);

    auto declines = std::make_shared<Provider>(40, false);
    registry.registerProvider(image, declines);
    assert(registry.snapshot()->resolve(request).binding->prepare(request, context).element->size.width == 10);
    assert(declines->calls == 0);

    auto failure = std::make_shared<Provider>(50);
    failure->fail = true;
    registry.registerProvider(image, failure);
    const int beforeFailure = builtin->calls;
    assert(registry.snapshot()->resolve(request).binding->prepare(request, context).status ==
           CustomElementStatus::Failed);
    assert(builtin->calls == beforeFailure);

    auto invalid = std::make_shared<Provider>(std::numeric_limits<double>::quiet_NaN());
    registry.registerProvider(image, invalid);
    rejects([&] { registry.snapshot()->resolve(request).binding->prepare(request, context); });
    rejects([&] { registry.registerProvider(image, business, CustomElementStructure::MarkdownContainer); });

    // The same provider registered under different keys and in another registry
    // must share one execution gate, not one mutex per binding/snapshot.
    auto serial = std::make_shared<Provider>(8);
    registry.registerProvider(image, serial);
    registry.registerProvider(CustomElementKey::latex(), serial);
    CustomElementRegistry other;
    other.registerProvider(image, serial);
    auto first = registry.snapshot()->resolve(request).binding;
    CustomElementRequest math;
    math.key = CustomElementKey::latex();
    auto second = registry.snapshot()->resolve(math).binding;
    auto third = other.snapshot()->resolve(request).binding;
    std::vector<std::thread> threads;
    for (int i = 0; i != 6; ++i)
        threads.emplace_back([&, i] {
            const auto binding = i % 3 == 0 ? first : i % 3 == 1 ? second : third;
            for (int n = 0; n != 100; ++n)
                assert(binding->prepare(request, context).ready());
        });
    for (auto& thread : threads)
        thread.join();
    assert(serial->overlap == 0 && serial->calls == 600);

    std::weak_ptr<Provider> lifetime;
    {
        CustomElementRegistry owner;
        auto provider = std::make_shared<Provider>(1);
        lifetime = provider;
        owner.registerProvider(image, provider);
        provider.reset();
        assert(!lifetime.expired());
    }
    assert(lifetime.expired());
    std::cout << "CustomElement registry: priority, explicit decline, failure isolation, snapshots, validation, shared "
                 "execution gates and ownership passed\n";
}
