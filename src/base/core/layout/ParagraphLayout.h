//
//  ParagraphLayout.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  ParagraphLayout.h
//  Markline
//

#ifndef ParagraphLayout_h
#define ParagraphLayout_h

#include "InlineItem.h"
#include "TextShaper.h"
#include "BidiResolver.h"
#include "VerticalMetrics.h"
#include <limits>
#include <vector>

namespace md {

struct InlineFrame {
    InlineItem item;
    ShapedTextRun shapedText;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;
    double baseline = 0.0;
    SourceRange sourceRange;
    TextVerticalMetrics verticalMetrics;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    // Exact retained font run; source ranges need not uniquely identify a run.
    size_t runtimeIndex = std::numeric_limits<size_t>::max();
    size_t runIndex = std::numeric_limits<size_t>::max();
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();

    bool hasShapedText() const { return !shapedText.empty(); }
};

struct LineFrame {
    std::vector<InlineFrame> children;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
    double baseline = 0.0;
    double hangingEnd = 0.0;
    TextVerticalMetrics verticalMetrics;
};

struct ParagraphFrame {
    std::vector<LineFrame> lines;
    double width = 0.0;
    double height = 0.0;
    BidiParagraph bidiParagraph;
};

}

#endif
