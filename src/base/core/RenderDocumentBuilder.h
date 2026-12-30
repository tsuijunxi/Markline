//
//  RenderDocumentBuilder.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef RenderDocumentBuilder_H
#define RenderDocumentBuilder_H

#include "CustomNodeFactory.h"
#include "MarkdownParser.h"
#include "RenderNode.h"
#include "RenderSnapshot.h"

#include <memory>
#include <vector>
#include <cstdint>
#include <atomic>

namespace md { struct DocumentDelta; struct RenderPlan; struct BlockContainerRenderPlanSplit; class RenderDocument; class ParagraphLayoutRuntime; class RenderTree; }

namespace md {
// First incompatible environment input; source/provider/resource eligibility is checked
// separately by StreamDocumentBuildContext. No string keys or retained diagnostic payload.
enum class RenderReuseFailure {
    None, MissingLayout, ConstraintsChanged, TypographyChanged,
    LayoutStyleChanged, TextRuntimeChanged, PaintChanged
};

// Per-build reuse inputs. Passing these by value keeps their lifetime inside one build;
// no pending root or prefix survives success, rejection, or an exception.
struct RenderBuildInputs final {
    std::shared_ptr<const RenderNode> previousRoot;
    size_t reusableBlockCount = 0;
    int reusableSourcePrefixEnd = -1;
    // Optional runtime override; retained as the builder's current configured runtime.
    std::shared_ptr<ParagraphLayoutRuntime> paragraphRuntime;
    // Source-stable blocks whose host callbacks must run again. Empty for plain text.
    std::vector<bool> rebuildBlocks;
    // Optional immutable publication paired with previousRoot for this build only.
    std::shared_ptr<const RenderTree> previousTree;
    std::shared_ptr<const BlockContainerRenderPlanSplit> previousSplit;
    std::shared_ptr<const RenderPlan> previousPlan;
    // Build-only borrow. Never attach an old syntax node to a mutable tree.
    std::shared_ptr<const SyntaxNode> previousSyntax;
    // Optional in/out for this synchronous build only. Never retained.
    DocumentDelta* delta = nullptr;
};

// One mutable builder per serialized build sequence; independent builders may run in parallel.
// Configuration, callbacks, external build parameters and borrowed state must not change during use.
// Debug guards reject overlapping mutations, but do not protect returned references or AST aliases.
class RenderDocumentBuilder {
public:
    struct BuildProfile final {
#if defined(DEBUG) && DEBUG
        RenderReuseFailure reuseFailure = RenderReuseFailure::None;
        uint64_t reuseCheckNanoseconds = 0;
        uint64_t cloneNanoseconds = 0;
        uint64_t renderObjectBuildNanoseconds = 0;
        uint64_t measureLayoutNanoseconds = 0;
        uint64_t layoutSetupNanoseconds = 0;
        uint64_t measureNanoseconds = 0;
        uint64_t placementNanoseconds = 0;
        uint64_t nodeIdentityNanoseconds = 0;
        uint64_t fragmentProjectionNanoseconds = 0;
        uint64_t interactionIndexNanoseconds = 0;
        uint64_t publicationNanoseconds = 0;
#endif
        RenderBuildMetrics metrics;
    };

    /// Creates a builder with default parameters; configure it before use.
    RenderDocumentBuilder();
    /// Creates a builder retaining these shared parameters; callers must not mutate them during a build.
    RenderDocumentBuilder(const std::shared_ptr<MLBuildParam>& param);

    /// Replaces shared build parameters; do not mutate them during a build.
    void setBuildParam(const std::shared_ptr<MLBuildParam>& param);
    /// Borrows the current shared-parameter slot; valid only while this builder remains unchanged.
    const std::shared_ptr<MLBuildParam>& buildParam() const { return mBuildParam; }
    /// Sets the synchronous paragraph executor/cache used by later builds.
    void setParagraphLayoutRuntime(const std::shared_ptr<ParagraphLayoutRuntime>& runtime);
    /// Captures a request-local block style rather than reading mutable global defaults during layout.
    void setLayoutStyle(const MarkdownLayoutStyle& style);
    /// Clears the request-local override so a subsequent build can capture defaults.
    void resetLayoutStyle();
    /// Returns a shared reference to the current paragraph runtime.
    std::shared_ptr<ParagraphLayoutRuntime> paragraphLayoutRuntime() const { return paragraphLayoutRuntime_; }

    /// Parses and lays out synchronously; returns null on failure. The optional display end uses UTF-8 bytes.
    std::shared_ptr<RenderDocument> build(const std::string& MD, size_t presentationSourceEnd = std::string::npos);
    /// Replaces the parsed source/tree synchronously without creating a render publication.
    void parse(const std::string& MD);

    // Restricts only the display tree; original source and parser configuration survive.
    // Also used by native width/resource rebuilds to retain a streaming boundary.
    bool preparePresentation(size_t sourceEnd);

    // Full and streaming builds share this pipeline; reuse inputs apply only to this call.
    std::shared_ptr<RenderDocument> buildParsed(RenderBuildInputs inputs = {});
    /// Whether a parsed root exists and the parser's resource budget has not been exceeded.
    bool parsedDocumentReady() const;
    /// Returns a mutable AST alias; do not modify it concurrently with builder operations.
    std::shared_ptr<SyntaxNode> parsedRootNode() const;
    /// Adopts an externally prepared root and matching original source; ownership isolation is the caller's responsibility.
    std::shared_ptr<const std::string> parsedSourceSnapshot() const;
    void adoptParsedRootNode(std::shared_ptr<SyntaxNode> rootNode, std::string sourceContent);
    /// Borrows this parser's input/resource limits; do not retain across builder destruction.
    const ParserLimits& parserLimits() const { return parser->limits(); }
    /// Identity of the parser configuration used to validate compatible reuse inputs.
    uint64_t parserGeneration() const { return parserGeneration_; }
    /// Borrows the resolved parser policy; valid until the next configuration change.
    const ResolvedMarkdownExtensions& parserExtensions() const { return parser->extensionRegistry(); }
    /// Number of stable layout blocks actually reused in the last build.
    size_t reusedBlockRenderObjectCount() const { return reusedBlockRenderObjectCount_; }
    /// Borrows last-build timings in nanoseconds; overwritten by the next build.
    const BuildProfile& buildProfile() const { return buildProfile_; }
    // Validates measurement and paint inputs before sharing an unchanged presentation.
    bool canReusePresentation(const RenderDocument& document) const;

    /// Installs build-thread custom-node creation; finish registration before starting a stream.
    void setCustomNodeFactory(const CustomNodeFactory& factory);
    /// Pins provider bindings for this build/session and all derived AST nodes.
    void setCustomElementRegistry(std::shared_ptr<const CustomElementRegistrySnapshot> registry);

    /// Native hosts draw main and overflow plans independently. Keep the
    /// combined plan available on demand for export and other full readers.
    void setPrefersSplitPlan(bool enabled);
    /// Resolved root appearance, inherited by text and prepared custom elements.
    void setRootColors(std::shared_ptr<Color> foreground, std::shared_ptr<Color> background);
    /// Sets which custom HTML names may reach the custom-node factory.
    void setCustomHtmlTagPredicate(const MarkdownParser::CustomHtmlTagPredicate& predicate);
    /// Sets parser extension policy; do not change while building or using an incompatible stream baseline.
    void setExtensionOptions(const MarkdownExtensionOptions& options);

    /// Optional synchronous diagnostic callback on the build thread; shared callback state needs synchronization.
    std::function<void(const std::string& error)> callback;
private:
    std::atomic_flag activeOperation_ = ATOMIC_FLAG_INIT;
    bool prefersSplitPlan_ = false;
    std::unique_ptr<MarkdownParser> parser;
    std::shared_ptr<MLBuildParam> mBuildParam;
    std::shared_ptr<ParagraphLayoutRuntime> paragraphLayoutRuntime_;
    std::shared_ptr<const MarkdownLayoutStyle> layoutStyle_;
    std::shared_ptr<Color> foreground_, background_;
    size_t presentationSourceEnd_ = std::string::npos;
    size_t reusedBlockRenderObjectCount_ = 0;
    BuildProfile buildProfile_;
    uint64_t parserGeneration_ = 0;

    void parseInternal(const std::string& source);
    bool preparePresentationInternal(size_t sourceEnd);
    std::shared_ptr<RenderDocument> buildParsedInternal(RenderBuildInputs inputs = {});
    std::unique_ptr<RenderNode> createRenderRoot(const RenderBuildInputs& inputs);
    MeasureContext layoutEnvironment(int reusableSourcePrefixEnd) const;
    std::shared_ptr<const RenderTree> layout(std::unique_ptr<RenderNode> root, const MeasureContext& context, const RenderTree* previous);
    std::shared_ptr<RenderDocument> publish(const std::shared_ptr<const RenderTree>& tree, const BlockContainerRenderPlanSplit* previous, const RenderPlan* previousPlan);
    std::shared_ptr<RenderDocument> rejectBuild(const std::string& stage, const std::string& reason) const;
};

}
#endif /* RenderDocumentBuilder_H */
