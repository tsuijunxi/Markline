//
//  SelectionResolver.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "EventTarget.h"
#include "InteractionTypes.h"
#include "RenderTypes.h"

#include <string>
#include <memory>
#include <vector>

namespace md {

class RenderSnapshot;

enum class SelectionGranularity {
    Grapheme,
    Word
};

enum class TextAffinity {
    Upstream = 0,
    Downstream = 1
};

struct SelectionPosition {
    int sourceOffset = -1;
    TextAffinity affinity = TextAffinity::Downstream;
    FrameRect caretRect;
    std::string blockContainerId;
    bool rightToLeft = false;

    // Empty for outer source. Otherwise region-local UTF-8 offset disambiguates the owner anchor.
    std::string sourceRegionIdentifier;
    int sourceRegionOffset = -1;

    bool valid() const {
        return sourceOffset >= 0 && caretRect.height > 0.0;
    }
};

struct SelectionFragment {
    FrameRect rect;
    SourceRange sourceRange;
    std::string blockContainerId;
    double baseline = 0.0;
    int lineIndex = -1;
};

struct SelectionSnapshot {
    SourceRange sourceRange;
    std::vector<SelectionFragment> fragments;
    std::string selectedText;
    SelectionPosition startPosition;
    SelectionPosition endPosition;
    bool backward = false;

    bool valid() const {
        return sourceRange.isValid() && !fragments.empty();
    }
};

struct TextSummary {
    std::string text;
    double contentHeight = 0.0;
    size_t lineCount = 0;
    bool truncated = false;
};

class SelectionResolver final {
public:
    // Owns immutable geometry and word boundaries for one publication.
    SelectionResolver(const RenderSnapshot& layout, const std::string& documentText);
    SelectionSnapshot selectAll() const;
    // Active drags clamp to the nearest content boundary; initial hits remain bounded.
    SelectionSnapshot resolve(const EventPoint& anchorPoint, const EventPoint& focusPoint, SelectionGranularity granularity = SelectionGranularity::Word, bool clampToContent = false) const;
    std::vector<SelectionSnapshot> findText(const std::string& query, bool caseSensitive = true, size_t limit = 1000) const;
    static SelectionSnapshot selectAll(const RenderSnapshot& layout, const std::string& documentText);
    // Search reuses text/geometry mapping without changing the active selection.
    static std::vector<SelectionSnapshot> findText(const RenderSnapshot& layout, const std::string& documentText, const std::string& query, bool caseSensitive = true, size_t limit = 1000);
    static TextSummary summarize(const RenderSnapshot& layout, const std::string& documentText, size_t lineLimit);
    static SelectionSnapshot resolve(const RenderSnapshot& layout, const std::string& documentText, const EventPoint& anchorPoint, const EventPoint& focusPoint, SelectionGranularity granularity = SelectionGranularity::Word);

private:
    struct Data;
    std::shared_ptr<const Data> data_;
};

} // namespace md
