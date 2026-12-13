//
//  RenderTypes.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"
#include "CodeSyntax.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <string>
#include <vector>

namespace md {

class Color;
class View;
struct GlyphRunPaintContract;

enum FrameType {
    FrameTypeUnknown = 0,
    FrameTypeHorizontal,
    FrameTypeVertical,
    FrameTypeText,
    FrameTypeRule,
    FrameTypeGlue,
    FrameTypeStrut,
    FrameTypeTable,
    FrameTypeList,
    FrameTypeQuote,
    FrameTypeScale,
    FrameTypeCode,
    FrameTypeCustomView,
    FrameTypeParagraph,
    FrameTypeLine,
    FrameTypeInline,
    FrameTypeTableCell
};

struct FrameRect {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
};

// Behavioral identity travels with fragments; styleToken is only a diagnostic label.
enum class RenderSemantic {
    None,
    InlineCode,
    InlineCodeBackground,
    CodeBlock,
    CodeLineNumber,
    ListMarker,
    LineBreak,
    TableHeader,
    TableCell,
    QuoteRule,
    HorizontalRule,
    Underline,
    Strikethrough
};

inline bool isCodeSemantic(RenderSemantic semantic) {
    return semantic == RenderSemantic::InlineCode || semantic == RenderSemantic::CodeBlock || semantic == RenderSemantic::CodeLineNumber;
}

struct FrameRenderTextRun {
    // UTF-8 byte offsets into the owning text item.
    size_t startByte = 0;
    size_t endByte = 0;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
#if defined(DEBUG) && DEBUG
    std::string styleToken;
#endif
    uint32_t foregroundRGBA = 0;
    bool hasForegroundColor = false;
    uint32_t backgroundRGBA = 0;
    bool hasBackgroundColor = false;
    std::shared_ptr<Color> foregroundColor;
    std::shared_ptr<Color> backgroundColor;
};

constexpr uint32_t kGlyphPaintSchemaVersion = 1;

struct MarkdownRegionSource {
    std::string identifier;
    std::string source;
    SourceRange ownerRange;
};

struct FrameRenderItem {
    int id = -1;
    int parentId = -1;
    int nodeId = -1;
    std::string stableNodeId;
    int interactionTargetId = -1;
    std::string interactionOwnerId;
    FrameType type = FrameTypeUnknown;
    FrameRect rect;
    double baseline = 0.0;
    int lineIndex = -1;
    int paintOrder = 0;
    HitRegionRole role = HitRegionRoleNone;
    std::string url;
    // Image resource identity is independent of the activation URL.
    std::string imageResourceId;
    std::string taskMark;
    std::string text;
    std::vector<FrameRenderTextRun> textRuns;
    std::string accessibilityLabel;
    RenderSemantic semantic = RenderSemantic::None;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
#if defined(DEBUG) && DEBUG
    std::string styleToken;
#endif
    std::string fontName;
    double fontSize = 0.0;
    int fontStyle = 0;
    bool inlineCodePaddingResolved = false;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    uint32_t foregroundRGBA = 0;
    bool hasForegroundColor = false;
    uint32_t backgroundRGBA = 0;
    bool hasBackgroundColor = false;
    std::shared_ptr<Color> foregroundColor;
    std::shared_ptr<Color> backgroundColor;
    double borderWidth = 0.0;
    std::shared_ptr<Color> borderColor;
    SourceRange sourceRange;
    std::shared_ptr<View> platformView;
    uint32_t glyphSchemaVersion = 0;
    std::string stableFontId;
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    bool containsColorGlyphs = false;
    // Visual-only chrome; the body remains selectable child fragments.
    bool isContainerChrome = false;
    std::shared_ptr<const GlyphRunPaintContract> retainedGlyphRun;
    std::shared_ptr<const MarkdownRegionSource> markdownRegion;
    std::string blockContainerId;
    // UTF-8 start in the decoded paragraph text, independent of source ranges.
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();

    bool hasPayload() const {
        return role != HitRegionRoleNone;
    }
};

enum class BlockContainerKind {
    None = 0,
    CodeBlock = 1,
    Table = 2
};

struct BlockContainerPlacement {
    BlockContainerKind kind = BlockContainerKind::None;
    FrameRect viewport;
    FrameRect content;
    std::string identifier;
    bool rightToLeft = false;
    double pinnedLeadingWidth = 0.0;
    double headerHeight = 0.0;
    bool showsCodeLanguage = false;
    bool showsCodeCopyButton = false;
    std::string codeLanguage;
    std::shared_ptr<const std::string> codeTextStorage;
    const std::string& codeText() const {
        static const std::string empty;
        return codeTextStorage ? *codeTextStorage : empty;
    }
};

} // namespace md
