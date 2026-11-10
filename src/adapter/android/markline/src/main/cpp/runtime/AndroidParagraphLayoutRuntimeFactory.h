//
//  AndroidParagraphLayoutRuntimeFactory.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidFontCatalogRegistry.h"
#include "AndroidParagraphTextRuntimeAdapter.h"

#include <cstdint>
#include <memory>

namespace md {

class ParagraphLayoutRuntime;

class AndroidParagraphLayoutRuntimeFactory final {
public:
    AndroidParagraphLayoutRuntimeFactory(AndroidFontCatalogRegistry& registry, AndroidAssetFontProviderRuntime& runtime, AndroidFontCatalogRequest catalogRequest = AndroidFontCatalogRequest(), AndroidOwnedFontCoverage coverage = AndroidOwnedFontCoverage());

    bool ready() const;
    uint64_t fontGeneration() const;
    std::shared_ptr<ParagraphLayoutRuntime> create(int fontSize) const;

private:
    AndroidFontCatalogRegistry& registry_;
    AndroidFontCatalogSnapshot snapshot_;
    AndroidFontCatalogRequest catalogRequest_;
    std::shared_ptr<AndroidFontFallbackResolver> resolver_;
    std::shared_ptr<AndroidFontRunProvider> runProvider_;
};

}
