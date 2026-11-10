//
//  FriBidiResolver.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BidiResolver.h"
#include <string>
#include <vector>
#include <memory>

namespace md {

class FriBidiResolver : public BidiResolver {
public:
    struct PreparedParagraph {
        BidiParagraph paragraph;
        bool reorderLine(size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets) const;
    private:
        friend class FriBidiResolver;
        struct Analysis;
        std::shared_ptr<const Analysis> analysis;
    };

    static bool available();
    PreparedParagraph prepare(const std::string& text, SourceRange sourceRange = SourceRange()) const;
    BidiParagraph resolve(const std::string& text, SourceRange sourceRange = SourceRange()) const override;
    bool reorderLine(const std::string& paragraphText, size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets) const;
};

}
