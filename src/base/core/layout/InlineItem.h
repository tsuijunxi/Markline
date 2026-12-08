//
//  InlineItem.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  InlineItem.h
//  Markline
//

#ifndef InlineItem_h
#define InlineItem_h

#include "InteractionTypes.h"
#include "BreakOpportunity.h"

#include <memory>
#include <map>
#include <string>
#include <vector>

namespace md {

constexpr double kInlineCodeHorizontalPadding = 4.0;
constexpr double kInlineCodeOuterSpacing = 2.0;
constexpr double kInlineCodeVerticalPadding = 2.0;

struct ShapedTextRun;

enum class InlineScriptPosition {
    Normal,
    Subscript,
    Superscript
};

struct InlineStyle {
    bool bold = false;
    bool italic = false;
    bool strikethrough = false;
    bool underline = false;
    bool code = false;
    InlineScriptPosition scriptPosition = InlineScriptPosition::Normal;

    bool operator==(const InlineStyle& other) const;
    double fontScale() const;
    double baselineOffset(double lineHeight) const;
};

enum class InlineItemType {
    TextRun,
    Glue,
    Penalty,
    InlineImage,
    InlineCustomView,
    SoftBreak,
    HardBreak
};

struct InlineItem {
    InlineItemType type = InlineItemType::TextRun;
    std::string text;
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;
    SourceRange sourceRange;
    // Empty means a byte-for-byte source mapping. Otherwise one range per UTF-8 byte.
    std::vector<SourceRange> textSourceRanges;
    BreakOpportunity breakOpportunity;
    HitRegionRole role = HitRegionRoleNone;
    std::string url;
    std::string taskMark;
    std::shared_ptr<const ShapedTextRun> shapedText;
    InlineStyle style;
    std::string stableNodeId;
    std::string interactionOwnerId;
    std::map<std::string, std::string> metadata;

    bool isAttachment() const { return type == InlineItemType::InlineImage || type == InlineItemType::InlineCustomView; }

    SourceRange sourceRangeForTextRange(size_t start, size_t end) const;
    InlineItem sliceText(size_t start, size_t end) const;

    static InlineItem textRun(const std::string& text, SourceRange sourceRange = SourceRange());
    static InlineItem glue(double width, SourceRange sourceRange = SourceRange());
    static InlineItem penalty(const BreakOpportunity& opportunity, SourceRange sourceRange = SourceRange());
    static InlineItem softBreak(SourceRange sourceRange = SourceRange());
    static InlineItem hardBreak(SourceRange sourceRange = SourceRange());
};

class InlineItemBuilder final {
public:
    static std::vector<InlineItem> fromText(const std::string& text, int sourceOffset = 0);
};

}

#endif
