//
//  RenderSnapshot.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "EventPath.h"
#include "EventTarget.h"
#include "InteractionSpec.h"
#include "RenderTypes.h"
#include "TextPublicationOutcome.h"

#include <memory>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace md {

class RenderNode;
struct BlockProjectionIndex;

// Debug-only nanoseconds and work counts for one build, not lifetime totals.
// Release omits the fields and values() returns an empty map.
struct RenderBuildMetrics {
#if defined(DEBUG) && DEBUG
    uint64_t paragraphProjectionNanoseconds = 0;
    uint64_t headingResolutionNanoseconds = 0;
    uint64_t nodeCollectionNanoseconds = 0;
    uint64_t nodeLookupNanoseconds = 0;
    uint64_t interactionRegionNanoseconds = 0;
    uint64_t commandBuildNanoseconds = 0;
    uint64_t planValidationNanoseconds = 0;
    uint64_t planFreezeNanoseconds = 0;
    uint64_t blockContainerSplitNanoseconds = 0;
    uint64_t publicationSwapNanoseconds = 0;
    uint64_t sourceCopyNanoseconds = 0;
    uint64_t paragraphCount = 0;
    uint64_t reusedBlockProjectionCount = 0;
    uint64_t reusedParagraphCount = 0;
    uint64_t reusedFragmentCount = 0;
    uint64_t reusedGlyphCount = 0;
    uint64_t fragmentCount = 0;
    uint64_t glyphCount = 0;
    uint64_t nodeCount = 0;
    uint64_t interactionRegionCount = 0;
    uint64_t commandCount = 0;
    uint64_t blockContainerCount = 0;
    uint64_t copiedCommandCount = 0;
    uint64_t avoidedTextRunCount = 0;
#endif
    std::unordered_map<std::string, uint64_t> values() const;
};

struct DocumentHeading {
    std::string identifier;
    std::string title;
    int level = 0;
    SourceRange sourceRange;
    FrameRect rect;
};

struct LayoutNodeRecord {
    int nodeId = -1;
    int parentNodeId = -1;
    std::string stableNodeId;
    SourceRange sourceRange;
    InteractionSpec interaction;
    // Retain the two accessibility attributes that otherwise require the layout tree.
    int headingLevel = 0;
    bool paragraph = false;
};

struct InteractionRegion {
    int targetNodeId = -1;
    FrameRect rect;
    SourceRange sourceRange;
    int paintOrder = 0;
    size_t fragmentIndex = 0;
};

struct HitTestResult {
    bool hit = false;
    FrameRenderItem raw;
    bool hasTarget = false;
    EventTarget target;
    EventPath path;
};

// Structural facts shared by selection and playback. Indexed with fragments().
struct FragmentTextScope {
    int tableCellId = -1;
    bool selectableContainer = false;
};

class RenderSnapshot final {
public:
    struct BuildProfile final {
#if defined(DEBUG) && DEBUG
        uint64_t fragmentProjectionNanoseconds = 0;
        uint64_t interactionIndexNanoseconds = 0;
#endif
        RenderBuildMetrics metrics;
    };

    static std::shared_ptr<const RenderSnapshot> build(const RenderNode& root, BuildProfile* profile = nullptr, const RenderSnapshot* previous = nullptr, size_t nodeCount = 0);

    const std::vector<FrameRenderItem>& fragments() const { return fragments_; }
    const std::vector<FragmentTextScope>& fragmentTextScopes() const { return fragmentTextScopes_; }
    const std::vector<BlockContainerPlacement>& blockContainerPlacements() const { return blockContainerPlacements_; }
    const std::vector<InteractionRegion>& interactionRegions() const { return interactionRegions_; }
    const std::vector<LayoutNodeRecord>& nodes() const { return nodes_; }
    const std::vector<DocumentHeading>& headings() const { return headings_; }
    double layoutWidth() const { return layoutWidth_; }
    double layoutHeight() const { return layoutHeight_; }
    uint64_t documentGeneration() const { return documentGeneration_; }
    TextPublicationOutcome publicationOutcome() const { return publicationOutcome_; }
    const FramePublicationReceipt& publicationReceipt() const { return publicationReceipt_; }
    HitTestResult hitTest(double x, double y) const;
    // Resolve an owned event target/path without copying an unrelated paint fragment.
    bool targetAt(double x, double y, EventTarget& target, EventPath& path) const;
    bool targetForIdentifier(int targetIdentifier, EventTarget& target, EventPath& path) const;
    SourceRange sourceRangeAt(double x, double y) const;
    std::vector<FrameRenderItem> fragmentsInSourceRange(SourceRange sourceRange) const;

private:
    RenderSnapshot() = default;

    static bool containsPoint(const FrameRect& rect, double x, double y);
    static bool rangesOverlap(SourceRange left, SourceRange right);
    const LayoutNodeRecord* findNode(int id) const;
    int nearestInteractionAncestor(int nodeId) const;
    int matchingInteractionTarget(const FrameRenderItem& fragment) const;
    EventTarget eventTarget(int nodeId, const FrameRenderItem* fragment = nullptr) const;
    EventPath eventPath(int nodeId) const;
    void buildInteractionIndex();
    const FrameRenderItem* fragmentAt(double x, double y) const;

    std::shared_ptr<const BlockProjectionIndex> blockProjectionIndex_;
    std::vector<FrameRenderItem> fragments_;
    std::vector<FragmentTextScope> fragmentTextScopes_;
    void buildTextScopes();
    std::vector<BlockContainerPlacement> blockContainerPlacements_;
    std::vector<InteractionRegion> interactionRegions_;
    std::vector<LayoutNodeRecord> nodes_;
    std::vector<DocumentHeading> headings_;
    std::unordered_map<int, size_t> nodeIndex_;
    std::unordered_map<std::string, int> interactionOwnerIndex_;
    std::unordered_map<int, std::string> targetLabels_;
    double layoutWidth_ = 0.0;
    double layoutHeight_ = 0.0;
    uint64_t documentGeneration_ = 0;
    TextPublicationOutcome publicationOutcome_ = TextPublicationOutcome::Committed;
    FramePublicationReceipt publicationReceipt_;
};

} // namespace md
