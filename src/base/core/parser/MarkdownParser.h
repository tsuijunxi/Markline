//
//  MarkdownParser.h
//  Markline
//
//  Created by tsuijunxi on 16/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MarkdownParser_H
#define MarkdownParser_H

#include <string>
#include <memory>
#include <functional>
#include "md4c.h"
#include "SyntaxNode.h"
#include "MLBuildParam.h"
#include "CustomNodeFactory.h"
#include "CustomElementRegistry.h"
#include "MarkdownExtensionRegistry.h"
#include "ParserDiagnostic.h"

namespace md { class SpecNode; }

namespace md {

struct ParserLimits {
    size_t maxInputBytes = 4 * 1024 * 1024;
    size_t maxNodeCount = 100000;
    size_t maxNestingDepth = 256;
};

struct ParserUrlPolicy {
    std::vector<std::string> allowedLinkSchemes = {"http", "https", "mailto"};
    std::vector<std::string> allowedImageSchemes = {"http", "https"};
    bool allowRelativeUrls = true;
};

struct ParserHtmlAttributePolicy {
    std::vector<std::string> allowedAttributes = {
        "align", "alt", "checked", "class", "colspan", "height", "href", "id",
        "rowspan", "src", "start", "title", "type", "width"
    };
    bool allowDataAttributes = false;
};

class MarkdownParser final {
public:
    using ParseErrorCallback = std::function<void(const std::string&)>;
    using CustomHtmlTagPredicate = std::function<bool(const std::string&)>;

    MarkdownParser();
    MarkdownParser(const std::shared_ptr<MLBuildParam>& param);
    
    // parse the markdown
    void parse(const std::string& content);
    
    // Build the intermediate element tree from the parsed document.
    std::shared_ptr<SpecNode> buildSpecNode();

    // register custom  node generate function
    void setCustomNodeFactory(const CustomNodeFactory& factory);
    void setCustomElementRegistry(std::shared_ptr<const CustomElementRegistrySnapshot> registry);
    void setCustomHtmlTagPredicate(const CustomHtmlTagPredicate& predicate) { customHtmlTagPredicate_ = predicate; }

    // set the max width of rending area
    void setBuildParam(const std::shared_ptr<MLBuildParam>& param);

    void setParseErrorCallback(const ParseErrorCallback& callback) {
        mParseErrorCallback = callback;
    }

    // get raw content
    std::string getRawContent();
    const std::string& sourceContent() const { return *mSourceContent; }
    std::shared_ptr<const std::string> sourceSnapshot() const { return mSourceContent; }

    std::shared_ptr<SyntaxNode> rootNode() const { return mRootNode; }
    void adoptRootNode(std::shared_ptr<SyntaxNode> rootNode, std::string sourceContent);

    const std::vector<ParserDiagnostic>& diagnostics() const { return mDiagnostics; }
    void setLimits(const ParserLimits& limits) { mLimits = limits; }
    const ParserLimits& limits() const { return mLimits; }
    bool budgetExceeded() const { return mBudgetExceeded; }

    void setExtensionOptions(const MarkdownExtensionOptions& options);
    const ResolvedMarkdownExtensions& extensionRegistry() const { return mExtensionRegistry; }
    void setUrlPolicy(const ParserUrlPolicy& policy) { mUrlPolicy = policy; }
    const ParserUrlPolicy& urlPolicy() const { return mUrlPolicy; }
    void setHtmlAttributePolicy(const ParserHtmlAttributePolicy& policy) { mHtmlAttributePolicy = policy; }
    const ParserHtmlAttributePolicy& htmlAttributePolicy() const { return mHtmlAttributePolicy; }
    
    ~MarkdownParser() = default;
    
private:
    friend class RenderDocumentBuilder;
    void adoptSnapshot(std::shared_ptr<SyntaxNode> rootNode, std::shared_ptr<const std::string> source);
    static MD_OFFSET customBlock(MD_OFFSET beg, void* userdata);
    static int enterBlock(MD_BLOCKTYPE type, void* detail, void* userdata);
    static int leaveBlock(MD_BLOCKTYPE type, void* detail, void* userdata);
    static int enterSpan(MD_SPANTYPE type, void* detail, void* userdata);
    static int leaveSpan(MD_SPANTYPE type, void* detail, void* userdata);
    static int foundText(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata);
    static bool isValidUtf8(const std::string& text);
    static unsigned hexValue(char character);
    static std::string encodeUtf8(unsigned codepoint);
    static std::string decodeEntity(const MD_CHAR* text, MD_SIZE size);
    bool addChildNode(const std::shared_ptr<SyntaxNode>& node);
    bool pushNode(const std::shared_ptr<SyntaxNode>& node);
    void popNode(const std::string& name);
    
    // parse html embedded in markdown
    void parseHtmlTag(const std::string& html, SourceRange sourceRange);
    std::shared_ptr<SyntaxNode> createCustomNode(const std::string& name, const std::map<std::string, std::string>& attributes);
    void parseErrorProcess(int ret);
    void reportParseFailure(const std::string& reason);
    void recordDiagnostic(const ParserDiagnostic& diagnostic);
    bool isUrlAllowed(const std::string& url, bool image) const;
    bool isBuiltinHtmlTag(const std::string& tagName) const;
    bool isCustomHtmlTagAllowed(const std::string& tagName) const;
    std::map<std::string, std::string> sanitizeHtmlAttributes(const std::string& tagName, const std::map<std::string, std::string>& attributes,
                                                              SourceRange sourceRange);
    
    struct OpaqueBlock { std::shared_ptr<SyntaxNode> node; size_t bodyStart = 0; size_t bodyEnd = 0; };
    std::map<size_t, OpaqueBlock> opaqueBlocks_;
    bool readingOpaqueBlock_ = false;
    std::shared_ptr<SyntaxNode> mRootNode;
    std::shared_ptr<const std::string> mSourceContent = std::make_shared<const std::string>();
    std::shared_ptr<SyntaxNode> mCurrentNode;
    std::stack<std::shared_ptr<SyntaxNode>> mNodeStatck;
    CustomNodeFactory customNodeFactory_;
    std::shared_ptr<const CustomElementRegistrySnapshot> customElements_;
    CustomHtmlTagPredicate customHtmlTagPredicate_;
    std::shared_ptr<MLBuildParam> mBuildParam;
    ParseErrorCallback mParseErrorCallback;
    std::vector<ParserDiagnostic> mDiagnostics;
    const char *mInputBegin = nullptr;
    size_t mInputSize = 0;
    // MD4C may deliver a single multiline inline tag in several HTML callbacks.
    std::string mPendingHtmlTag;
    SourceRange mPendingHtmlRange;
    ParserLimits mLimits;
    ResolvedMarkdownExtensions mExtensionRegistry = MarkdownExtensionCatalog::resolve();
    ParserUrlPolicy mUrlPolicy;
    ParserHtmlAttributePolicy mHtmlAttributePolicy;
    size_t mCustomRegionDepth = 0;
    size_t mNodeCount = 0;
    bool mBudgetExceeded = false;
    bool mParseFailureReported = false;
};

}

#endif /* MarkdownParser_H */
