//
//  AndroidParagraphLayoutRuntimeFactory.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidParagraphLayoutRuntimeFactory.h"

#include "Font.h"
#include "FontFallbackRuntime.h"
#include "ParagraphLayoutRuntime.h"

#include <algorithm>
#include <utility>

namespace md {
namespace {

void applyRuntimeFontRequest(AndroidFontCatalogRequest& request, const FontFallbackRuntimeOptions& runtimeOptions, const InlineItem& item) {
    const std::string& family = runtimeOptions.shaperOptions.fontName;
    if (!family.empty()) {
        request.preferredFamilies.erase(std::remove(request.preferredFamilies.begin(), request.preferredFamilies.end(), family), request.preferredFamilies.end());
        request.preferredFamilies.insert(request.preferredFamilies.begin(), family);
    }
    request.weight = ((runtimeOptions.shaperOptions.fontStyle & Font::BOLD) != 0 || item.style.bold) ? 700 : 400;
    request.italic = (runtimeOptions.shaperOptions.fontStyle & Font::ITALIC) != 0 || item.style.italic;
}

}

AndroidParagraphLayoutRuntimeFactory::AndroidParagraphLayoutRuntimeFactory(AndroidFontCatalogRegistry& registry, AndroidAssetFontProviderRuntime& runtime, AndroidFontCatalogRequest catalogRequest, AndroidOwnedFontCoverage coverage)
    : registry_(registry), snapshot_(registry.snapshot()), catalogRequest_(std::move(catalogRequest)) {
    if (!snapshot_.ready()) return;
    resolver_ = std::make_shared<AndroidFontFallbackResolver>(snapshot_.catalog, snapshot_.ownedFonts, runtime, std::move(coverage));
    runProvider_ = std::make_shared<AndroidFontRunProvider>(resolver_);
}

bool AndroidParagraphLayoutRuntimeFactory::ready() const {
    return snapshot_.ready() && resolver_ && runProvider_;
}

uint64_t AndroidParagraphLayoutRuntimeFactory::fontGeneration() const {
    return snapshot_.generation;
}

std::shared_ptr<ParagraphLayoutRuntime> AndroidParagraphLayoutRuntimeFactory::create(int fontSize) const {
    if (!ready()) return {};

    auto executor = std::make_shared<ParagraphLayoutTransactionExecutor>(std::make_shared<FontFallbackRuntime>());
    ParagraphLayoutTransactionExecutionOptions execution;
    execution.textRuntimeOptions.platform = PlatformFontBridgeKind::AndroidTypeface;
    execution.textRuntimeOptions.allowFallbackShaper = true;
    execution.textRuntimeOptions.shaperOptions.fontSize = std::max(1, fontSize);

    const std::shared_ptr<AndroidFontRunProvider> runProvider = runProvider_;
    const AndroidFontCatalogRequest catalogRequest = catalogRequest_;
    execution.textRuntimeProvider = [runProvider, catalogRequest](const InlineItem& item, const FontFallbackRuntimeOptions& runtimeOptions) {
        AndroidFontCatalogRequest request = catalogRequest;
        applyRuntimeFontRequest(request, runtimeOptions, item);
        return AndroidParagraphTextRuntimeAdapter::adapt(item, runProvider->build(item, request, runtimeOptions.shaperOptions, ScriptLanguageResolveOptions(), runtimeOptions.paragraphBidi, runtimeOptions.paragraphTextOffset), runtimeOptions);
    };

    AndroidFontCatalogRegistry* registry = &registry_;
    execution.currentFontGeneration = [registry] { return registry->snapshot().generation; };
    execution.providerRolloverReceipt = registry_.lastGenerationNotification();
    executor->rolloverProviderGeneration(snapshot_.generation);
    return std::make_shared<ParagraphLayoutRuntime>(std::move(executor), std::move(execution), ParagraphLayoutRuntime::nextDocumentGeneration(), snapshot_.generation);
}

}
