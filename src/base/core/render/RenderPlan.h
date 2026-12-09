//
//  RenderPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  RenderPlan.h
//  Markline
//

#ifndef RenderPlan_h
#define RenderPlan_h

#include "RenderTypes.h"
#include "GlyphRunPaint.h"
#include "ResourceSizing.h"
#include "TextPublicationOutcome.h"

#include <functional>
#include <string>
#include <memory>
#include <cstdint>
#include <vector>

namespace md {

class Color;
class RenderNode;
class RenderTree;
class RenderSnapshot;
class View;

enum class FrameRenderCommandType {
    DrawText,
    DrawRule,
    DrawCustomView,
    DrawTable,
    DrawTableCell,
    DrawContainer,
    Skip
};

struct FrameRenderPayload {
    FrameRect rect = {0, 0, 0, 0};
    FrameRect visibleRect = {0, 0, 0, 0};
    double baseline = 0;
    std::string text;
    RenderSemantic semantic = RenderSemantic::None;
    CodeTokenKind codeTokenKind = CodeTokenKind::Plain;
    std::string styleToken;
    std::string fontName;
    double fontSize = 0.0;
    int fontStyle = 0;
    bool inlineCodePaddingResolved = false;
    bool inlineCodeLeadingPadding = false;
    bool inlineCodeTrailingPadding = false;
    std::vector<FrameRenderTextRun> textRuns;
    // Resolved cross-platform paint color. Platform backends only materialize it.
    uint32_t foregroundRGBA = 0;
    bool hasForegroundColor = false;
    uint32_t backgroundRGBA = 0;
    bool hasBackgroundColor = false;
    std::shared_ptr<Color> foregroundColor;
    std::shared_ptr<Color> backgroundColor;
    ResourceSizingRequest resourceSizing;
    bool hasResourceSizing = false;
    bool clippedByViewport = false;
    // Resolved table geometry and paint values consumed by RenderPlanPainter.
    FrameRect contentRect = {0, 0, 0, 0};
    double borderWidth = 0.0;
    size_t tableRow = 0;
    size_t tableColumn = 0;
    bool hasTablePaintPayload = false;
    uint32_t tableBackgroundRGBA = 0;
    uint32_t tableBorderRGBA = 0;
    std::shared_ptr<Color> tableBorderColor;
    bool tableStickyRow = false;
    bool tableStickyColumn = false;
    // Offset from immutable retained glyph coordinates into this plan's space.
    double glyphOffsetX = 0.0;
    double glyphOffsetY = 0.0;
    uint32_t glyphSchemaVersion = 0;
    std::string stableFontId;
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    bool containsColorGlyphs = false;
    std::shared_ptr<const GlyphRunPaintContract> retainedGlyphRun;
    std::shared_ptr<View> platformView;

    bool hasTextPayload() const;
    bool hasResourcePayload() const;
    bool hasRetainedGlyphPayload() const;
};

struct FrameRenderCommand {
    FrameRenderCommandType type = FrameRenderCommandType::Skip;
    FrameType frameType = FrameTypeUnknown;
    int fragmentId = -1;
    FrameRenderPayload payload;
    std::string blockContainerId;

    bool canRenderDirectly() const;
    FrameRect paintBounds() const;
};

struct RenderPlanGlyphSummary {
    uint64_t fontGeneration = 0;
    uint64_t providerRolloverGeneration = 0;
    uint64_t providerRolloverSequence = 0;
    size_t commandCount = 0;
    size_t glyphCount = 0;
};

enum class RenderPlanViewportDecision {
    Ready,
    RelayoutRequired,
    InvalidConstraint
};

struct RenderPlanViewportResult {
    RenderPlanViewportDecision decision = RenderPlanViewportDecision::InvalidConstraint;
    double layoutWidth = 0.0;
    double viewportWidth = 0.0;
    std::string machineReason;

    bool ready() const;
};

enum class RenderPlanValidationStatus {
    Ready,
    MissingRenderTree,
    Empty,
    FallbackRequired,
    PublicationNotCommitted,
    PublicationReceiptMismatch,
    MissingDocumentGeneration,
    InvalidGeometry
};

struct RenderPlanValidationResult {
    RenderPlanValidationStatus status = RenderPlanValidationStatus::MissingRenderTree;
    std::string machineReason;

    bool ready() const { return status == RenderPlanValidationStatus::Ready; }
};

struct RenderPlan {
    std::vector<FrameRenderCommand> commands;
    std::vector<BlockContainerPlacement> blockContainerPlacements;
    double layoutWidth = 0;
    // Layout and platform paint must use the same text size.
    double fontSize = 14.0;
    std::string fontName = "Serif";
    uint64_t documentGeneration = 0;
    bool usesRenderTree = false;
    bool requiresFallback = false;
    RenderPlanValidationResult validate() const;
    // Immutable publications cache validation and bounds; mutable copies fall back to scanning.
    RenderPlanValidationResult validationForPaint() const;
    size_t visitVisibleCommands(const FrameRect& clip, const std::function<void(const FrameRenderCommand&)>& visitor) const;
    bool empty() const;
    size_t commandCount() const;
    RenderPlanGlyphSummary retainedGlyphSummary() const;
    RenderPlanViewportResult viewportResult(double viewportWidth, double tolerance = 0.5) const;
    FrameRect damageFrom(const RenderPlan& previous) const;
    size_t directCommandCount = 0;
    size_t skippedByViewport = 0;
    bool clippedToViewport = false;
    // Document-level publication gate propagated from paragraph transactions.
    TextPublicationOutcome publicationOutcome = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt;
    // Retained source identity for publishing paint and interaction data together.
    std::shared_ptr<const RenderSnapshot> sourceRenderSnapshot;
private:
    friend class RenderDocument;
    struct PaintIndex;
    mutable std::shared_ptr<const PaintIndex> paintIndex_;
    void prepareForPainting(const RenderPlanValidationResult& validation) const;

};

class RenderCommandFactory final {
public:
    static FrameRenderCommandType typeFor(const FrameRenderItem& item);
    static FrameRenderPayload payloadFor(const FrameRenderItem& item);
    static FrameRenderCommand commandFor(const FrameRenderItem& item);

private:
    static std::string resourceId(const FrameRenderItem& item);
    static ResourceSizingRequest resourceSizing(const FrameRenderItem& item);
};

class RenderPlanBuilder final {
public:
    static RenderPlan build(const RenderTree& tree);

private:
    static RenderPlan buildFromItems(const std::vector<FrameRenderItem>& items);
};

}

#endif
