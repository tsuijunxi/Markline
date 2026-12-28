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
#include <utility>

namespace md {

class Color;
class View;
struct GlyphRunPaintContract;

enum FrameType : uint8_t {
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
enum class RenderSemantic : uint8_t {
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
#if defined(DEBUG) && DEBUG
    std::string styleToken;
#endif
    uint32_t foregroundRGBA = 0;
    uint32_t backgroundRGBA = 0;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
    bool hasForegroundColor = false;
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

// Immutable text/font values shared by fragments, glyph runs and drawing commands.
struct FrameTextPaintData {
    std::string text;
    std::vector<FrameRenderTextRun> textRuns;
    std::string fontName;
    std::string stableFontId;
    double fontSize = 0.0;
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    int fontStyle = 0;
    uint32_t glyphSchemaVersion = 0;
    bool containsColorGlyphs = false;
};

class FrameTextPaintStorage {
public:
    const FrameTextPaintData& textData() const {
        static const FrameTextPaintData empty;
        return textData_ ? *textData_ : empty;
    }

    // Detach before editing so retained publications and copied plans stay immutable.
    FrameTextPaintData& editTextData() {
        auto owned = std::make_shared<FrameTextPaintData>(textData());
        textData_ = owned;
        return *owned;
    }

    void setTextData(std::shared_ptr<const FrameTextPaintData> data) { textData_ = std::move(data); }
    void shareTextData(const FrameTextPaintStorage& other) { textData_ = other.textData_; }

private:
    std::shared_ptr<const FrameTextPaintData> textData_;
};

// Activation and accessibility strings are sparse. Retained snapshots can
// share this immutable payload, including across a copy of one fragment.
struct FragmentInteractionData {
    std::string interactionOwnerId;
    std::string url;
    std::string taskMark;
    std::string accessibilityLabel;
    // Image resource identity is independent of the activation URL.
    std::string imageResourceId;
};

struct FrameRenderItem : FrameTextPaintStorage {
    // Group naturally aligned storage before 4-byte fields and byte flags.
    FrameRect rect;
    double baseline = 0.0;
    double borderWidth = 0.0;
    // UTF-8 start in the decoded paragraph text, independent of source ranges.
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();

    std::string stableNodeId;
    // One identifier per host. A detached item must outlive its snapshot.
    std::shared_ptr<const std::string> containerIdentity;
#if defined(DEBUG) && DEBUG
    std::string styleToken;
#endif
    std::shared_ptr<Color> foregroundColor;
    std::shared_ptr<Color> backgroundColor;
    std::shared_ptr<Color> borderColor;
    std::shared_ptr<View> platformView;
    std::shared_ptr<const GlyphRunPaintContract> retainedGlyphRun;
    std::shared_ptr<const MarkdownRegionSource> markdownRegion;

    int id = -1;
    int parentId = -1;
    int nodeId = -1;
    int interactionTargetId = -1;
    int lineIndex = -1;
    int paintOrder = 0;
    uint32_t foregroundRGBA = 0;
    uint32_t backgroundRGBA = 0;
    SourceRange sourceRange;

    FrameType type = FrameTypeUnknown;
    HitRegionRole role = HitRegionRoleNone;
    RenderSemantic semantic = RenderSemantic::None;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
    bool inlineCodePaddingResolved = false;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    bool hasForegroundColor = false;
    bool hasBackgroundColor = false;
    // Visual-only chrome; the body remains selectable child fragments.
    bool isContainerChrome = false;

    const std::string& blockContainerId() const {
        static const std::string empty;
        return containerIdentity ? *containerIdentity : empty;
    }

    const FragmentInteractionData& interactionData() const {
        static const FragmentInteractionData empty;
        return interactionData_ ? *interactionData_ : empty;
    }

    bool sameInteractionData(const FrameRenderItem& other) const {
        if (interactionData_ == other.interactionData_) return true;
        if (!interactionData_ || !other.interactionData_) return false;
        const auto& a = *interactionData_;
        const auto& b = *other.interactionData_;
        return a.interactionOwnerId == b.interactionOwnerId && a.url == b.url && a.taskMark == b.taskMark &&
               a.accessibilityLabel == b.accessibilityLabel && a.imageResourceId == b.imageResourceId;
    }

    void setInteractionData(const std::string& owner, const std::string& url, const std::string& task,
                            const std::string& label = {}, const std::string& resource = {}) {
        if (owner.empty() && url.empty() && task.empty() && label.empty() && resource.empty()) {
            interactionData_.reset();
            return;
        }
        interactionData_ = std::make_shared<const FragmentInteractionData>(
            FragmentInteractionData{owner, url, task, label, resource});
    }

    void setAccessibilityLabel(const std::string& value) {
        const auto& data = interactionData();
        if (value != data.accessibilityLabel)
            setInteractionData(data.interactionOwnerId, data.url, data.taskMark, value, data.imageResourceId);
    }

    bool hasPayload() const {
        return role != HitRegionRoleNone;
    }

private:
    std::shared_ptr<const FragmentInteractionData> interactionData_;
};

enum class BlockContainerKind : uint8_t {
    None = 0,
    CodeBlock = 1,
    Table = 2
};

struct BlockContainerPlacement {
    FrameRect viewport;
    FrameRect content;
    std::string identifier;
    double pinnedLeadingWidth = 0.0;
    double headerHeight = 0.0;
    std::string codeLanguage;
    std::shared_ptr<const std::string> codeTextStorage;
    BlockContainerKind kind = BlockContainerKind::None;
    bool rightToLeft = false;
    bool showsCodeLanguage = false;
    bool showsCodeCopyButton = false;
    const std::string& codeText() const {
        static const std::string empty;
        return codeTextStorage ? *codeTextStorage : empty;
    }
};

} // namespace md
