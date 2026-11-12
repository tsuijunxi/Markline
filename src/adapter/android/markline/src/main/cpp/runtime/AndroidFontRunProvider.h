//
//  AndroidFontRunProvider.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidFontFallbackResolver.h"
#include "AndroidOwnedFontShaper.h"
#include "BidiResolver.h"
#include "ScriptLanguageResolver.h"

#include <memory>
#include <string>
#include <vector>

namespace md {

enum class AndroidFontRunFailureKind {
    None,
    InvalidText,
    InvalidUtf8,
    MissingScriptRun,
    AssetLoadFailed,
    StableIdentityMismatch,
    CoverageMissing,
    ShapingFailed,
    RangeDiscontinuity
};

struct AndroidFontShapingRun {
    size_t textStart = 0;
    size_t textEnd = 0;
    SourceRange sourceRange;
    UnicodeScript script = UnicodeScript::Unknown;
    TextDirection direction = TextDirection::LeftToRight;
    unsigned int embeddingLevel = 0;
    std::string language;
    AndroidOwnedFontBlob font;
    AndroidOwnedFontShapeResult shaping;
    bool usedNotdefFallback = false;
};

struct AndroidFontRunProviderResult {
    InlineItem item;
    std::vector<AndroidFontShapingRun> runs;
    std::vector<std::string> issues;
    AndroidFontRunFailureKind failureKind = AndroidFontRunFailureKind::None;
    bool rangesContinuous = false;
    bool allScalarsCovered = false;
    bool allScalarsMapped = false;
    size_t missingGlyphCount = 0;
    bool allRunsShaped = false;
    bool ready = false;
};

class AndroidFontRunProvider {
public:
    explicit AndroidFontRunProvider(std::shared_ptr<const AndroidFontFallbackResolver> resolver);

    AndroidFontRunProviderResult build(const InlineItem& item, const AndroidFontCatalogRequest& baseRequest, const TextShaperOptions& options,
                                       const ScriptLanguageResolveOptions& scriptOptions = ScriptLanguageResolveOptions(),
                                       const std::shared_ptr<const BidiParagraph>& paragraphBidi = {}, size_t paragraphTextOffset = 0) const;

private:
    std::shared_ptr<const AndroidFontFallbackResolver> resolver_;
};


}
