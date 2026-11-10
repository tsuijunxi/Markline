//
//  AndroidOwnedFontShaper.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidAssetFontProviderRuntime.h"
#include "TextShaper.h"

#include <memory>
#include <string>
#include <vector>

namespace md {

struct AndroidOwnedFontShapeResult {
    std::string stableFontId;
    unsigned int faceIndex = 0;
    std::shared_ptr<const std::vector<uint8_t>> storage;
    ShapedTextRun shapedRun;
    bool usedSharedStorage = false;
    bool usedRealShaper = false;
    std::string diagnostic;

    bool ready() const;
};

class AndroidOwnedFontShaper final {
public:
    static AndroidOwnedFontShapeResult shape(const AndroidOwnedFontBlob& font, const std::string& text, const TextShaperOptions& options,
        const std::string& script = std::string(), SourceRange sourceRange = SourceRange());
};

}
