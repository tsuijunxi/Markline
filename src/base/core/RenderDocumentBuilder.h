//
//  RenderDocumentBuilder.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//

#ifndef RenderDocumentBuilder_H
#define RenderDocumentBuilder_H

#include "CustomNodeFactory.h"
#include "MarkdownParser.h"
#include "RenderNode.h"
#include "RenderSnapshot.h"

#include <memory>
#include <cstdint>
#include <atomic>

namespace md { class RenderDocument; class ParagraphLayoutRuntime; class RenderTree; }

namespace md {
// One mutable builder per serialized build sequence; independent builders may run in parallel.
// Configuration, callbacks, external build parameters and borrowed state must not change during use.
// Debug guards reject overlapping mutations, but do not protect returned references or AST aliases.
class RenderDocumentBuilder {
public:
    struct BuildProfile final {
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
        RenderBuildMetrics metrics;
    };

    RenderDocumentBuilder();
    RenderDocumentBuilder(const std::shared_ptr<MLBuildParam>& param);
    
    // set the build param
    void setBuildParam(const std::shared_ptr<MLBuildParam>& param);
    const std::shared_ptr<MLBuildParam>& buildParam() const { return mBuildParam; }
    void setParagraphLayoutRuntime(const std::shared_ptr<ParagraphLayoutRuntime>& runtime);
    void setLayoutStyle(const MarkdownLayoutStyle& style);
    void resetLayoutStyle();
    std::shared_ptr<ParagraphLayoutRuntime> paragraphLayoutRuntime() const { return paragraphLayoutRuntime_; }
    void setReusableSourcePrefixEnd(int sourceOffset);
    
    // parse the markdown to markdown document
    std::shared_ptr<RenderDocument> build(const std::string& MD, size_t presentationSourceEnd = std::string::npos);
    void parse(const std::string& MD);

    // Restricts only the display tree; original source and parser configuration survive.
    // Also used by native width/resource rebuilds to retain a streaming boundary.
    bool preparePresentation(size_t sourceEnd);

    // Full and streaming builds share this pipeline; reuse inputs are consumed once.
    std::shared_ptr<RenderDocument> buildParsed();
    bool parsedDocumentReady() const;
    std::shared_ptr<SyntaxNode> parsedRootNode() const;
    void adoptParsedRootNode(std::shared_ptr<SyntaxNode> rootNode, std::string sourceContent);
    const ParserLimits& parserLimits() const { return parser->limits(); }
    uint64_t parserGeneration() const { return parserGeneration_; }
    void setReusableRenderRoot(std::shared_ptr<const RenderNode> root, size_t reusableBlockCount);
    size_t reusedBlockRenderObjectCount() const { return reusedBlockRenderObjectCount_; }
    const BuildProfile& buildProfile() const { return buildProfile_; }
    // Validates measurement and paint inputs before sharing an unchanged presentation.
    bool canReusePresentation(const RenderDocument& document) const;
    
    // register custom node parse logic
    void setCustomNodeFactory(const CustomNodeFactory& factory);
    void setCustomHtmlTagPredicate(const MarkdownParser::CustomHtmlTagPredicate& predicate);
    void setExtensionOptions(const MarkdownExtensionOptions& options);

    // callback
    std::function<void(const std::string& error)> callback;
private:
    std::atomic_flag activeOperation_ = ATOMIC_FLAG_INIT;
    std::unique_ptr<MarkdownParser> parser;
    std::shared_ptr<MLBuildParam> mBuildParam;
    std::shared_ptr<ParagraphLayoutRuntime> paragraphLayoutRuntime_;
    std::shared_ptr<const MarkdownLayoutStyle> layoutStyle_;
    int reusableSourcePrefixEnd_ = -1;
    size_t presentationSourceEnd_ = std::string::npos;
    std::shared_ptr<const RenderNode> reusableRenderRoot_;
    size_t reusableBlockCount_ = 0;
    size_t reusedBlockRenderObjectCount_ = 0;
    BuildProfile buildProfile_;
    uint64_t parserGeneration_ = 0;

    void parseInternal(const std::string& source);
    bool preparePresentationInternal(size_t sourceEnd);
    std::shared_ptr<RenderDocument> buildParsedInternal();
    std::unique_ptr<RenderNode> createRenderRoot();
    MeasureContext layoutEnvironment(int reusableSourcePrefixEnd) const;
    std::shared_ptr<const RenderTree> layout(std::unique_ptr<RenderNode> root, const MeasureContext& context);
    std::shared_ptr<RenderDocument> publish(const std::shared_ptr<const RenderTree>& tree);
    std::shared_ptr<RenderDocument> rejectBuild(const std::string& stage, const std::string& reason) const;
};

}
#endif /* RenderDocumentBuilder_H */
