//
//  RenderDocument.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include "Constants.h"
#include "AccessibilitySnapshot.h"
#include "EventDispatcher.h"
#include "SelectionController.h"
#include "SelectionResolver.h"
#include "PlaybackPlan.h"
#include "RenderTree.h"
#include <memory>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>


namespace md { class HasForegroundColor; }
namespace md {
struct RenderPlan;
struct BlockContainerRenderPlanSplit;
enum class BlockPaintLayer;
class BlockContainerMountTarget;
}
namespace md {

/// A replaceable immutable publication plus document-local mutable interaction state.
/// Geometry/paint products may be shared; selection and dispatch state must not be shared
/// between copies. Platform Views, mounting state and animations belong to each host.
/// Capture one presentationSnapshot() for cross-field consistency and revision identity.
class RenderDocument final {
    friend class StreamDocumentBuildContext;
    friend class RenderDocumentBuilder;
public:
    struct PublishedRenderDocument {
    private:
        friend class RenderDocument;
        std::shared_ptr<const std::string> rawStorage_;
        std::shared_ptr<const std::string> sourceStorage_;
    public:
        PublishedRenderDocument(std::shared_ptr<const RenderTree> tree, std::shared_ptr<const RenderPlan> plan,
            std::shared_ptr<const BlockContainerRenderPlanSplit> containers, std::shared_ptr<const std::string> raw,
            std::shared_ptr<const std::string> source, size_t sourceEnd);
        /// Owns frozen geometry; a display-only tree has no reusable layout root.
        std::shared_ptr<const RenderTree> tree;
        uint64_t documentGeneration() const;
        /// May be null when blockContainers already contains all drawing commands.
        /// ensureCompletePublication() explicitly materializes the complete array.
        std::shared_ptr<const RenderPlan> plan;
        /// Optional main/overflow/pinned drawing split; null when no hosts are needed.
        std::shared_ptr<const BlockContainerRenderPlanSplit> blockContainers;
        /// Published visible text without Markdown delimiters; retain this snapshot while borrowing.
        const std::string& rawContent;
        /// Full original Markdown, including any suffix held back from display; owned by this snapshot.
        const std::string& sourceContent;
        /// Exclusive UTF-8 display boundary; npos means unrestricted source.
        size_t presentationSourceEnd = std::string::npos;
    };

private:
    void setSourceSnapshot(std::shared_ptr<const std::string> source, size_t presentationSourceEnd);
    std::shared_ptr<RenderDocument> withPendingSnapshot(const std::shared_ptr<const std::string>& source, size_t presentationSourceEnd) const;
    static bool directPlanGeometry(const std::shared_ptr<const RenderPlan>& plan, double& width, double& height);
    static bool renderTreeGeometry(const std::shared_ptr<const RenderTree>& tree, double& width, double& height);
    std::shared_ptr<const PublishedRenderDocument> publishedDocument;
    mutable std::shared_ptr<const PublishedRenderDocument> combinedPublication_;
    mutable std::mutex publicationMutex;
    mutable std::mutex accessibilityIdentityMutex;
    uint64_t accessibilityDocumentIdentityGeneration = 0;
    std::vector<AccessibilityDocumentIdentity> accessibilityDocumentIdentities;
    mutable std::weak_ptr<const PublishedRenderDocument> accessibilityPublication_;
    mutable AccessibilitySnapshot accessibilitySnapshot_;
    mutable std::mutex playbackMutex_;
    mutable std::weak_ptr<const RenderSnapshot> playbackSnapshot_;
    mutable std::shared_ptr<const PlaybackPlan> playbackPlan_;
    // Only the active block needs split paint layers; do not cache a second
    // command tree for every code block/table in a long document.
    mutable std::weak_ptr<const PublishedRenderDocument> playbackLayerPublication_;
    mutable size_t playbackLayerIndex_ = static_cast<size_t>(-1);
    mutable std::shared_ptr<const RenderPlan> playbackLayers_[2][2];
    mutable std::mutex selectionGeometryMutex_;
    mutable std::weak_ptr<const PublishedRenderDocument> selectionPublication_;
    mutable std::shared_ptr<const SelectionResolver> selectionResolver_;
    void preparePlaybackFrom(const RenderDocument& previous, size_t stableBlocks, textgeometry::PlaybackBuildScratch& scratch);
    std::shared_ptr<const PlaybackPlan> playbackPlanFor(const std::shared_ptr<const PublishedRenderDocument>& publication,
        textgeometry::PlaybackBuildScratch* scratch = nullptr) const;
    std::shared_ptr<const SelectionResolver> selectionResolverFor(const std::shared_ptr<const PublishedRenderDocument>& publication) const;
    bool publishRenderDocument(const std::shared_ptr<const RenderPlan>& plan, const std::shared_ptr<const RenderTree>& tree,
                               RenderBuildMetrics* metrics, std::string* rejectionReason,
                               std::shared_ptr<const BlockContainerRenderPlanSplit> split = {});
    std::shared_ptr<RenderDocument> copyPublication(const PublishedRenderDocument& publication,
        const std::shared_ptr<const RenderTree>& tree, const std::shared_ptr<const std::string>& source) const;
    std::shared_ptr<const std::string> pendingRawContent_;
    std::shared_ptr<const std::string> pendingSourceContent_;
    size_t pendingPresentationSourceEnd_ = std::string::npos;
    mutable EventDispatcher eventDispatcher_;
    mutable SelectionController selectionController_;

public:
    RenderDocument() = default;

    /// Full layout height in logical units, rounded upward; zero without a valid publication.
    int getDocumentHeight() const;

    /// Full layout width in logical units, rounded upward; zero without a valid publication.
    int getDocumentWidth() const;

    /// Visible rendered text, excluding Markdown delimiters and any waiting streaming suffix.
    std::string getRawContent() const;
    /// Original Markdown source, including any suffix not yet published as visible content.
    std::string getSourceContent() const;
    // Compares retained source snapshots without materializing either full string.
    bool sourceExtends(const RenderDocument& previous) const;
    // -1 means the full source is visible. Otherwise this is a UTF-8 byte boundary.
    int64_t getPresentationSourceEnd() const;
    /// Visible headings and anchors from the captured publication.
    std::vector<DocumentHeading> getHeadings() const;
    /// Literal visible-text matches with UTF-8 source ranges and logical geometry; does not change selection.
    std::vector<SelectionSnapshot> findText(const std::string& query, bool caseSensitive = true, size_t limit = 1000) const;
    /// Computes an attachment-aware preview; zero lineLimit leaves the document untruncated.
    TextSummary summarize(size_t lineLimit) const;
    // May be rebuilt on a later replay. The published snapshot remains readable.
    void discardPlaybackCaches() const;
    /// Queries immutable reveal geometry; resumeSource is a UTF-8 byte offset, includeText=false skips prefix copying.
    PlaybackFrame playbackFrame(double progress, int resumeSource = -1, bool includeText = true, int visualSourceStart = std::numeric_limits<int>::max()) const;
    /// Advances ready playback units against native horizontal viewport overrides; no parsing/layout.
    double advancePlaybackProgress(double progress, double budget, const std::vector<PlaybackViewport>& overrides = {}, double* remainingBudget = nullptr) const;

    // Stage text for the next commit; existing publications remain unchanged.
    // Temporary text transfers its storage; lvalue text remains independent.
    void setRawContent(std::string);
    /// Stages original source and an optional UTF-8 display boundary for the next commit.
    void setSourceContent(std::string, size_t presentationSourceEnd = std::string::npos);

    /// Cheap retained read. Never builds commands; plan may be null for split publications.
    /// Use this identity (not the materialized copy's address) for revision-bound caches.
    std::shared_ptr<const PublishedRenderDocument> presentationSnapshot() const;

    /// Explicitly ensures a complete plan for export/full-plan consumers. The first
    /// call may traverse the snapshot and allocate a command array under the publication
    /// lock; later calls share the cached result until recommit. Does not replace the
    /// presentation identity. Prefer presentationSnapshot() for metadata and interaction.
    std::shared_ptr<const PublishedRenderDocument> ensureCompletePublication() const;

    /// For a completed build only. Shares frozen paint and interaction data, with
    /// fresh interaction state and no layout root to use as a future build baseline.
    std::shared_ptr<RenderDocument> displayCopy() const;
    // Shares immutable visible geometry only when the visible source prefix is unchanged.
    // Returns null for a full publication or a changed prefix/boundary.
    std::shared_ptr<RenderDocument> withPendingSource(const std::string& source, size_t presentationSourceEnd) const;
    /// Returns the current read-only tree, or null if none was published.
    std::shared_ptr<const RenderTree> getRenderTree() const;
    // The plan must originate from the supplied (or currently published) tree.
    // Publication retains a value copy so mutable caller aliases cannot alter it.
    bool commitRenderDocument(const std::shared_ptr<const RenderPlan>& plan, const std::shared_ptr<const RenderTree>& tree = {}, RenderBuildMetrics* metrics = nullptr, std::string* rejectionReason = nullptr);
    // Transfers an exclusively owned plan; shared-pointer callers retain copy isolation.
    bool commitRenderDocument(RenderPlan&& plan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics = nullptr, std::string* rejectionReason = nullptr);
    /// Ensures the complete plan, including overflow hosts. May build/allocate on first call;
    /// painting hosts should use getMainRenderPlan()/getBlockContainerRenderPlan().
    std::shared_ptr<const RenderPlan> renderPlan() const;
    /// Whether the current publication references this image/attachment resource identifier.
    bool usesResource(const std::string& resourceId) const;
    /// Returns the main drawing plan with hosted overflow commands split out.
    std::shared_ptr<const RenderPlan> getMainRenderPlan() const;
    // Null when no block container placements exist; getMainRenderPlan then returns the isolated publication plan.
    std::shared_ptr<const BlockContainerRenderPlanSplit> getBlockContainerRenderPlanSplit() const;
    /// Returns a host subplan, or its pinned layer; null for a missing index/layer.
    std::shared_ptr<const RenderPlan> getBlockContainerRenderPlan(size_t index, bool pinned = false) const;
    /// One-shot recording borrows frozen commands without populating the interactive playback cache.
    std::shared_ptr<const RenderPlan> getBlockContainerRecordingPlan(size_t index, bool pinned, BlockPaintLayer layer) const;
    /// Lazily splits the active block for paint-only foreground masking.
    std::shared_ptr<const RenderPlan> getBlockContainerPlaybackPlan(size_t index, bool pinned, BlockPaintLayer layer) const;
    /// Describes overflow hosts to a platform mount target; invoke on that target's required UI thread.
    void mountBlockContainers(BlockContainerMountTarget& target) const;
    /// Resolves activation at a document-local logical point without executing a host action.
    std::shared_ptr<const ActivateEvent> createActivateEvent(double x, double y, EventOrigin origin = EventOrigin::Touch) const;
    /// Resolves an existing semantic identifier in the current publication.
    std::shared_ptr<const ActivateEvent> createActivateEventForTarget(int targetIdentifier, EventOrigin origin = EventOrigin::Programmatic) const;
    /// Updates selection from document-local logical anchor/focus points and gesture phase.
    std::shared_ptr<const SelectionEvent> createSelectionEvent(double anchorX, double anchorY, double focusX, double focusY, SelectionPhase phase, EventOrigin origin = EventOrigin::Touch) const;
    /// Returns current selection state; stale document generations are handled by the selection controller.
    SelectionUpdate selectionUpdate() const;
    /// Creates a selection event covering all published visible text.
    std::shared_ptr<const SelectionEvent> createSelectAllEvent(EventOrigin origin = EventOrigin::Programmatic) const;
    /// Resolves a range without driving the gesture controller; returns logical text and visual fragments.
    SelectionSnapshot resolveSelection(double anchorX, double anchorY, double focusX, double focusY, SelectionGranularity granularity = SelectionGranularity::Word, bool clampToContent = false) const;
    /// Checks generation/disposition and proposes an action; the caller performs any permitted side effect.
    DefaultActionDecision completeActivateEvent(const ActivateEvent& event, EventDisposition disposition) const;
    /// Queries the current publication at document-local logical coordinates.
    HitTestResult hitTest(double x, double y) const;

    /// Returns semantic reading nodes and geometry from one captured publication.
    AccessibilitySnapshot getAccessibilitySnapshot() const;
    /// Sets host identity for one node only when generation matches the current publication.
    void setAccessibilityDocumentIdentity(uint64_t generation, int nodeId, uint64_t hostId, const std::string& stableId);
    /// Replaces host identities atomically for a matching generation; false for a stale publication.
    bool replaceAccessibilityDocumentIdentities(uint64_t generation, const std::vector<AccessibilityDocumentIdentity>& identities);
    /// Clears identities for the supplied generation without changing unrelated publications.
    void clearAccessibilityDocumentIdentities(uint64_t generation);

};
}
