#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>

#include "CustomElement.h"

namespace md {

/// A selected provider is pinned before layout. Preparation errors never trigger
/// a second provider, because a container may already have a declared child tree.
class CustomElementBinding final {
   public:
    uint64_t identity() const {
        return identity_;
    }
    CustomElementStructure structure() const {
        return structure_;
    }

    CustomElementDeclaration declare(const CustomElementRequest& request) const;
    CustomElementPreparation prepare(const CustomElementRequest& request,
                                     const CustomElementLayoutContext& context) const;

   private:
    friend class CustomElementRegistry;
    CustomElementBinding(std::shared_ptr<const CustomElementProvider> provider, CustomElementStructure structure);

    const std::shared_ptr<const CustomElementProvider> provider_;
    const CustomElementStructure structure_;
    const uint64_t identity_;
    const CustomElementThreading threading_;
};

struct ResolvedCustomElement {
    std::shared_ptr<const CustomElementBinding> binding;
    CustomElementDeclaration declaration;
};

/// An immutable build/session snapshot. The same binding (including its serial
/// execution gate) is shared across snapshots and independent document builds.
class CustomElementRegistrySnapshot final {
   public:
    ResolvedCustomElement resolve(const CustomElementRequest& request) const;
    bool contains(const CustomElementKey& key) const;
    CustomElementStructure structure(const CustomElementKey& key) const;

   private:
    friend class CustomElementRegistry;
    struct Entry {
        std::shared_ptr<const CustomElementBinding> builtin;
        std::shared_ptr<const CustomElementBinding> business;
    };
    std::map<CustomElementKey, Entry> entries_;
};

/// Mutable only while configuring a new build/session. Provider configuration
/// itself must be immutable; a registry snapshot cannot freeze captured globals.
class CustomElementRegistry final {
   public:
    void registerBuiltin(CustomElementKey key, std::shared_ptr<const CustomElementProvider> provider,
                         CustomElementStructure structure = CustomElementStructure::Inline);

    void registerProvider(CustomElementKey key, std::shared_ptr<const CustomElementProvider> provider,
                          CustomElementStructure structure = CustomElementStructure::Inline);

    std::shared_ptr<const CustomElementRegistrySnapshot> snapshot() const;

   private:
    void install(CustomElementKey key, std::shared_ptr<const CustomElementProvider> provider,
                 CustomElementStructure structure, bool builtin);

    mutable std::mutex mutex_;
    CustomElementRegistrySnapshot state_;
};

}  // namespace md
