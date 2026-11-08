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
class BlockContainerMountTarget;
}
namespace md {

class RenderDocument final {
public:
    struct PublishedRenderDocument {
        std::shared_ptr<const RenderTree> tree;
        std::shared_ptr<const RenderPlan> plan;
        std::shared_ptr<const BlockContainerRenderPlanSplit> blockContainers;
        std::string rawContent;
        std::string sourceContent;
        size_t presentationSourceEnd = std::string::npos;
    };

private:
    static bool directPlanGeometry(const std::shared_ptr<const RenderPlan>& plan, double& width, double& height);
    static bool renderTreeGeometry(const std::shared_ptr<const RenderTree>& tree, double& width, double& height);
    std::shared_ptr<const PublishedRenderDocument> publishedDocument;
    mutable std::mutex publicationMutex;
    mutable std::mutex accessibilityIdentityMutex;
    uint64_t accessibilityDocumentIdentityGeneration = 0;
    std::vector<AccessibilityDocumentIdentity> accessibilityDocumentIdentities;
    mutable std::weak_ptr<const PublishedRenderDocument> accessibilityPublication_;
    mutable AccessibilitySnapshot accessibilitySnapshot_;
    mutable std::mutex playbackMutex_;
    mutable std::weak_ptr<const PublishedRenderDocument> playbackPublication_;
    mutable PlaybackPlan playbackPlan_;
    mutable std::mutex selectionGeometryMutex_;
    mutable std::weak_ptr<const PublishedRenderDocument> selectionPublication_;
    mutable std::shared_ptr<const SelectionResolver> selectionResolver_;
    std::shared_ptr<const SelectionResolver> selectionResolverFor(const std::shared_ptr<const PublishedRenderDocument>& publication) const;
    bool publishRenderDocument(const std::shared_ptr<const RenderPlan>& plan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics, std::string* rejectionReason);
    std::string pendingRawContent_;
    std::string pendingSourceContent_;
    size_t pendingPresentationSourceEnd_ = std::string::npos;
    mutable EventDispatcher eventDispatcher_;
    mutable SelectionController selectionController_;
    
public:
    RenderDocument() = default;
    
    int getDocumentHeight() const;
    
    int getDocumentWidth() const;
    
    std::string getRawContent() const;
    std::string getSourceContent() const;
    // -1 means the full source is visible. Otherwise this is a UTF-8 byte boundary.
    int64_t getPresentationSourceEnd() const;
    std::vector<DocumentHeading> getHeadings() const;
    std::vector<SelectionSnapshot> findText(const std::string& query, bool caseSensitive = true, size_t limit = 1000) const;
    TextSummary summarize(size_t lineLimit) const;
    PlaybackFrame playbackFrame(double progress, int resumeSource = -1) const;
    
    // Stage text for the next commit; existing publications remain unchanged.
    void setRawContent(const std::string&);
    void setSourceContent(const std::string&, size_t presentationSourceEnd = std::string::npos);

    // Retains one publication so tree, plan and blockContainers can be read together.
    std::shared_ptr<const PublishedRenderDocument> publicationSnapshot() const;
    // Shares immutable visible geometry only when the visible source prefix is unchanged.
    // Returns null for a full publication or a changed prefix/boundary.
    std::shared_ptr<RenderDocument> withPendingSource(const std::string& source, size_t presentationSourceEnd) const;
    std::shared_ptr<const RenderTree> getRenderTree() const;
    // The plan must originate from the supplied (or currently published) tree.
    // Publication retains a value copy so mutable caller aliases cannot alter it.
    bool commitRenderDocument(const std::shared_ptr<const RenderPlan>& plan, const std::shared_ptr<const RenderTree>& tree = {}, RenderBuildMetrics* metrics = nullptr, std::string* rejectionReason = nullptr);
    // Transfers an exclusively owned plan; shared-pointer callers retain copy isolation.
    bool commitRenderDocument(RenderPlan&& plan, const std::shared_ptr<const RenderTree>& tree, RenderBuildMetrics* metrics = nullptr, std::string* rejectionReason = nullptr);
    std::shared_ptr<const RenderPlan> renderPlan() const;
    bool usesResource(const std::string& resourceId) const;
    std::shared_ptr<const RenderPlan> getMainRenderPlan() const;
    // Null when no block container placements exist; getMainRenderPlan then returns the isolated publication plan.
    std::shared_ptr<const BlockContainerRenderPlanSplit> getBlockContainerRenderPlanSplit() const;
    std::shared_ptr<const RenderPlan> getBlockContainerRenderPlan(size_t index, bool pinned = false) const;
    void mountBlockContainers(BlockContainerMountTarget& target) const;
    std::shared_ptr<const ActivateEvent> createActivateEvent(double x, double y, EventOrigin origin = EventOrigin::Touch) const;
    std::shared_ptr<const ActivateEvent> createActivateEventForTarget(int targetIdentifier, EventOrigin origin = EventOrigin::Programmatic) const;
    std::shared_ptr<const SelectionEvent> createSelectionEvent(double anchorX, double anchorY, double focusX, double focusY, SelectionPhase phase, EventOrigin origin = EventOrigin::Touch) const;
    SelectionUpdate selectionUpdate() const;
    std::shared_ptr<const SelectionEvent> createSelectAllEvent(EventOrigin origin = EventOrigin::Programmatic) const;
    SelectionSnapshot resolveSelection(double anchorX, double anchorY, double focusX, double focusY, SelectionGranularity granularity = SelectionGranularity::Word) const;
    DefaultActionDecision completeActivateEvent(const ActivateEvent& event, EventDisposition disposition) const;
    HitTestResult hitTest(double x, double y) const;
    
    AccessibilitySnapshot getAccessibilitySnapshot() const;
    void setAccessibilityDocumentIdentity(uint64_t generation, int nodeId, uint64_t hostId, const std::string& stableId);
    bool replaceAccessibilityDocumentIdentities(uint64_t generation, const std::vector<AccessibilityDocumentIdentity>& identities);
    void clearAccessibilityDocumentIdentities(uint64_t generation);
    
};
}
