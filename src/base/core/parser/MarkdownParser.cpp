//
//  MarkdownParser.cpp
//  Markline
//
//  Created by tsuijunxi on 16/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MarkdownParser.h"
#include "CustomElementSyntaxNode.h"
#include "DiagnosticTrace.h"
#include "md4c.h"
extern "C" {
#include "entity.h"
}
#include <cstdint>
#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>

#include "HxxSyntaxNode.h"
#include "DocSyntaxNode.h"
#include "TextSyntaxNode.h"
#include "ParagraphSyntaxNode.h"
#include "UlSyntaxNode.h"
#include "OlSyntaxNode.h"
#include "LiSyntaxNode.h"
#include "BrSyntaxNode.h"
#include "ItalicSyntaxNode.h"
#include "BoldSyntaxNode.h"
#include "QuoteSyntaxNode.h"
#include "CodeSyntaxNode.h"
#include "FenceCodeSyntaxNode.h"
#include "HrSyntaxNode.h"
#include "ULineSyntaxNode.h"
#include "HrefSyntaxNode.h"
#include "ImageSyntaxNode.h"
#include "DelSyntaxNode.h"
#include "ExtensionSyntaxNode.h"
#include "MarkdownSyntaxCandidates.h"
#include "TableSyntaxNode.h"
#include "TheadSyntaxNode.h"
#include "TbodySyntaxNode.h"
#include "ThSyntaxNode.h"
#include "TrSyntaxNode.h"
#include "TdSyntaxNode.h"
#include "MarkdownExtensionRegistry.h"

#include "HtmlTagParser.h"
#include "HtmlTagNodeAlias.h"

namespace md {
namespace {

bool isHorizontalRuleLine(const std::string& content, size_t lineStart, size_t lineEnd) {
    size_t cursor = lineStart;
    size_t indentation = 0;
    while (cursor < lineEnd && content[cursor] == ' ' && indentation < 4) {
        ++cursor;
        ++indentation;
    }
    if (indentation > 3 || cursor >= lineEnd) return false;
    const char marker = content[cursor];
    if (marker != '-' && marker != '*' && marker != '_') return false;
    size_t markerCount = 0;
    while (cursor < lineEnd) {
        const char character = content[cursor++];
        if (character == marker) {
            ++markerCount;
            continue;
        }
        if (character != ' ' && character != '\t' && character != '\r') return false;
    }
    return markerCount >= 3;
}

bool repairHorizontalRuleRanges(const std::string& content, const std::shared_ptr<SyntaxNode>& root) {
    if (root && root->isCustomContainer()) return false;
    if (!root) return false;
    bool repaired = false;
    for (size_t index = 0; index < root->mChildren.size(); ++index) {
        const auto& child = root->mChildren[index];
        if (!child || child->getName() != "hr" || child->getSourceRange().isValid()) continue;
        size_t searchStart = 0;
        if (index > 0 && root->mChildren[index - 1]) {
            const SourceRange previous = root->mChildren[index - 1]->getSourceRange();
            if (previous.isValid()) searchStart = std::min(content.size(), static_cast<size_t>(previous.end));
        }
        size_t searchEnd = content.size();
        for (size_t next = index + 1; next < root->mChildren.size(); ++next) {
            if (!root->mChildren[next]) continue;
            const SourceRange range = root->mChildren[next]->getSourceRange();
            if (!range.isValid()) continue;
            searchEnd = std::min(content.size(), static_cast<size_t>(range.start));
            break;
        }
        size_t lineStart = searchStart;
        if (lineStart > 0 && content[lineStart - 1] != '\n') {
            const size_t newline = content.find('\n', lineStart);
            lineStart = newline == std::string::npos ? content.size() : newline + 1;
        }
        while (lineStart < searchEnd) {
            const size_t newline = content.find('\n', lineStart);
            const size_t lineEnd = std::min(searchEnd, newline == std::string::npos ? content.size() : newline);
            if (isHorizontalRuleLine(content, lineStart, lineEnd)) {
                child->setSourceRange({static_cast<int>(lineStart), static_cast<int>(lineEnd)});
                repaired = true;
                break;
            }
            if (newline == std::string::npos || newline >= searchEnd) break;
            lineStart = newline + 1;
        }
    }
    return repaired;
}

} // namespace

unsigned MarkdownParser::hexValue(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'A' && character <= 'Z') return character - 'A' + 10;
    return character - 'a' + 10;
}

std::string MarkdownParser::encodeUtf8(unsigned codepoint) {
    static const char replacement[] = {static_cast<char>(0xef), static_cast<char>(0xbf), static_cast<char>(0xbd)};

    unsigned char utf8[4];
    size_t n;

    if(codepoint <= 0x7f) {
        n = 1;
        utf8[0] = codepoint;
    } else if(codepoint <= 0x7ff) {
        n = 2;
        utf8[0] = 0xc0 | ((codepoint >>  6) & 0x1f);
        utf8[1] = 0x80 + ((codepoint >>  0) & 0x3f);
    } else if(codepoint <= 0xffff) {
        n = 3;
        utf8[0] = 0xe0 | ((codepoint >> 12) & 0xf);
        utf8[1] = 0x80 + ((codepoint >>  6) & 0x3f);
        utf8[2] = 0x80 + ((codepoint >>  0) & 0x3f);
    } else {
        n = 4;
        utf8[0] = 0xf0 | ((codepoint >> 18) & 0x7);
        utf8[1] = 0x80 + ((codepoint >> 12) & 0x3f);
        utf8[2] = 0x80 + ((codepoint >>  6) & 0x3f);
        utf8[3] = 0x80 + ((codepoint >>  0) & 0x3f);
    }

    if (codepoint > 0 && codepoint <= 0x10ffff && (codepoint < 0xd800 || codepoint > 0xdfff)) {
        return std::string(reinterpret_cast<char*>(utf8), n);
    }
    return std::string(replacement, sizeof(replacement));
}

bool MarkdownParser::isValidUtf8(const std::string& text) {
    size_t offset = 0;
    while (offset < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[offset]);
        size_t width = 0;
        unsigned int value = 0;
        if (lead <= 0x7f) { width = 1; value = lead; }
        else if ((lead & 0xe0) == 0xc0) { width = 2; value = lead & 0x1f; }
        else if ((lead & 0xf0) == 0xe0) { width = 3; value = lead & 0x0f; }
        else if ((lead & 0xf8) == 0xf0) { width = 4; value = lead & 0x07; }
        else return false;
        if (offset + width > text.size()) return false;
        for (size_t index = 1; index < width; ++index) {
            const unsigned char continuation = static_cast<unsigned char>(text[offset + index]);
            if ((continuation & 0xc0) != 0x80) return false;
            value = (value << 6) | (continuation & 0x3f);
        }
        if ((width == 2 && value < 0x80) || (width == 3 && value < 0x800) || (width == 4 && value < 0x10000) || value > 0x10ffff ||
            (value >= 0xd800 && value <= 0xdfff)) return false;
        offset += width;
    }
    return true;
}

std::string MarkdownParser::decodeEntity(const MD_CHAR* text, MD_SIZE size) {
    if (size > 3 && text[1] == '#') {
        const bool hexadecimal = text[2] == 'x' || text[2] == 'X';
        const MD_SIZE firstDigit = hexadecimal ? 3 : 2;
        const unsigned base = hexadecimal ? 16 : 10;
        uint64_t codepoint = 0;
        for (MD_SIZE index = firstDigit; index < size - 1; ++index) {
            const unsigned char byte = static_cast<unsigned char>(text[index]);
            const bool validDigit = hexadecimal ? std::isxdigit(byte) : std::isdigit(byte);
            if (!validDigit) return std::string(text, size);
            const unsigned digit = hexadecimal ? hexValue(text[index]) : text[index] - '0';
            if (codepoint > (0x10ffffu - digit) / base) return encodeUtf8(0);
            codepoint = codepoint * base + digit;
        }
        return encodeUtf8(static_cast<unsigned>(codepoint));
    }

    if (const auto* value = entity_lookup(text, size)) {
        std::string decoded = encodeUtf8(value->codepoints[0]);
        if (value->codepoints[1]) {
            decoded += encodeUtf8(value->codepoints[1]);
        }
        return decoded;
    }

    return std::string(text, size);
}

MarkdownParser::MarkdownParser() {
    
}

MarkdownParser::MarkdownParser(const std::shared_ptr<MLBuildParam>& param) {
    setBuildParam(param);
}

void MarkdownParser::parse(const std::string& inputContent) {
    if (&inputContent != mSourceContent.get()) mSourceContent = std::make_shared<const std::string>(inputContent);
    const auto& content = *mSourceContent;
    opaqueBlocks_.clear(); readingOpaqueBlock_ = false;
    mPendingHtmlTag.clear(); mPendingHtmlRange = {};
    const char *input = content.c_str();
    const size_t contentSize = content.size();
    mDiagnostics.clear();
    mRootNode.reset();
    mCurrentNode.reset();
    while (!mNodeStatck.empty()) mNodeStatck.pop();
    mNodeCount = 0;
    mBudgetExceeded = false;
    mParseFailureReported = false;
    if (contentSize > mLimits.maxInputBytes || contentSize > std::numeric_limits<MD_SIZE>::max()) {
        mBudgetExceeded = true;
        const std::string reason = "parser input exceeds configured byte budget";
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Error, ParserDiagnosticKind::BudgetExceeded, reason));
        reportParseFailure(reason);
        return;
    }
    if (!isValidUtf8(content)) {
        const std::string reason = "parser input contains invalid UTF-8";
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Error, ParserDiagnosticKind::InvalidUtf8, reason));
        reportParseFailure(reason);
        return;
    }

    // md4c does not expose footnotes or definition lists as callbacks. Detect
    // them before parsing so unsupported syntax remains observable with ranges.
    const auto reportUnsupported = [&](ParserDiagnosticKind kind, MarkdownSyntaxAstKind syntaxKind, const char* message, size_t start, size_t end) {
        SourceRange range;
        range.start = static_cast<int>(start);
        range.end = static_cast<int>(end);
        auto diagnostic = ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, kind, message, MarkdownSyntaxCandidateCollector::kindName(syntaxKind), range);
        diagnostic.syntaxKind = syntaxKind;
        recordDiagnostic(diagnostic);
    };
    // Footnote detection is deliberately a linear scan. This is a small
    // unsupported-syntax probe that runs for every document, so constructing
    // a regex and its iterator here adds avoidable parser overhead.
    size_t footnoteSearch = 0;
    while (footnoteSearch < content.size()) {
        const size_t start = content.find("[^", footnoteSearch);
        if (start == std::string::npos) break;
        const size_t close = content.find(']', start + 2);
        const size_t lineEnd = content.find('\n', start + 2);
        if (close == std::string::npos || (lineEnd != std::string::npos && close > lineEnd) || close == start + 2) {
            footnoteSearch = start + 2;
            continue;
        }
        const size_t finish = close + 1;
        const bool definition = finish < content.size() && content[finish] == ':';
        size_t rangeEnd = finish;
        if (definition) {
            const size_t definitionLineEnd = content.find('\n', finish);
            rangeEnd = definitionLineEnd == std::string::npos ? content.size() : definitionLineEnd;
        }
        reportUnsupported(definition ? ParserDiagnosticKind::UnsupportedBlock : ParserDiagnosticKind::UnsupportedSpan,
                          definition ? MarkdownSyntaxAstKind::FootnoteDefinition : MarkdownSyntaxAstKind::FootnoteReference,
                          definition ? "footnote definition is preserved as text; AST support is pending"
                                      : "footnote reference is preserved as text; AST support is pending",
                          start, rangeEnd);
        footnoteSearch = finish;
    }
    // Avoid a second full line scan for the common case where no definition
    // list marker exists. The marker probe is linear and lets ordinary prose
    // go directly to md4c.
    if (content.find(": ") != std::string::npos) {
        size_t lineStart = 0;
        while (lineStart < content.size()) {
            const size_t lineEnd = content.find('\n', lineStart);
            const size_t next = lineEnd == std::string::npos ? content.size() : lineEnd + 1;
            if (content.compare(lineStart, 2, ": ") == 0 && lineStart > 0) {
                const size_t previousEnd = lineStart - 1;
                const size_t previousStart = content.rfind('\n', previousEnd == 0 ? 0 : previousEnd - 1);
                const size_t candidateStart = previousStart == std::string::npos ? 0 : previousStart + 1;
                if (candidateStart < lineStart && candidateStart != lineStart) {
                    reportUnsupported(ParserDiagnosticKind::UnsupportedBlock, MarkdownSyntaxAstKind::DefinitionList, "definition list is preserved as text; AST support is pending",
                                      candidateStart, lineEnd == std::string::npos ? content.size() : lineEnd);
                }
            }
            lineStart = next;
        }
    }
    MD_SIZE input_size = static_cast<MD_SIZE>(contentSize);
    mInputBegin = input;
    mInputSize = input_size;
    const unsigned parser_flags = MarkdownExtensionCatalog::md4cFlags(mExtensionRegistry.registry);
    MD_PARSER parser = {0,       parser_flags, &MarkdownParser::enterBlock, &MarkdownParser::leaveBlock, &MarkdownParser::enterSpan, &MarkdownParser::leaveSpan, &MarkdownParser::foundText,
        nullptr, NULL};
    parser.custom_block = &MarkdownParser::customBlock;

    int ret;
    {
#if MARKLINE_STREAM_PROFILING_ENABLED
        const diagnostics::StreamWorkScope work(diagnostics::StreamWorkStage::Parse);
#endif
        ret = md_parse(input, input_size, &parser, this);
    }
    opaqueBlocks_.clear();
    if (mRootNode) {
        for (const auto& candidate : MarkdownSyntaxCandidateCollector::collect(mDiagnostics, content)) {
            const char* nodeName = MarkdownSyntaxCandidateCollector::kindName(candidate.kind);
            std::string astName = candidate.kind == MarkdownSyntaxAstKind::FootnoteReference    ? "footnote_reference"
                                      : candidate.kind == MarkdownSyntaxAstKind::FootnoteDefinition ? "footnote_definition"
                                            : "definition_list";
            auto node = std::make_shared<ExtensionSyntaxNode>(astName, std::map<std::string, std::string>{{"syntaxKind", nodeName},
                {"stableId", candidate.stableId},
                {"preserveSourceText", candidate.preserveSourceText ? "true" : "false"},
                {"sourceText", candidate.sourceText},
                {"label", candidate.label},
                {"semanticText", candidate.semanticText}});
            node->setSourceRange(candidate.sourceRange);
            mRootNode->addChild(node);
        }
        mRootNode->finalizeSubtreeIdentity();
        if (repairHorizontalRuleRanges(content, mRootNode)) mRootNode->finalizeSubtreeIdentity();

    }
    mInputBegin = nullptr;
    mInputSize = 0;
    this->parseErrorProcess(ret);
}

MD_OFFSET MarkdownParser::customBlock(MD_OFFSET beg, void* userdata) {
    auto* parser = static_cast<MarkdownParser*>(userdata);
    const auto& input = parser->sourceContent();
    if ((!parser->customNodeFactory_ && !parser->customElements_) || beg >= input.size()) return 0;
    size_t end = beg; char quote = 0;
    for (; end < input.size(); ++end) {
        const char ch = input[end];
        if (quote) { if (ch == quote) quote = 0; }
        else if (ch == '\'' || ch == '"') quote = ch;
        else if (ch == '>') { ++end; break; }
        else if (ch == '\n' || ch == '\r') return 0;
    }
    if (end == beg || end > input.size() || input[end - 1] != '>') return 0;
    HtmlTagParser tag(input.substr(beg, end - beg));
    if (tag.isEndTag() || !parser->isCustomHtmlTagAllowed(tag.tagName())) return 0;
    auto node = parser->createCustomNode(tag.tagName(), parser->sanitizeHtmlAttributes(tag.tagName(), tag.attributes(), {static_cast<int>(beg), static_cast<int>(end)}));
    if (!node || !node->isCustomContainer()) return 0;
    size_t bodyEnd = end, closeEnd = end;
    if (!tag.isSelfClosing()) {
        const std::string close = "</" + tag.tagName() + ">";
        // The business block is opaque to Markdown. Its explicit closing tag terminates ownership.
        bodyEnd = input.find(close, end);
        if (bodyEnd == std::string::npos) bodyEnd = closeEnd = input.size();
        else closeEnd = bodyEnd + close.size();
    }
    parser->opaqueBlocks_[beg] = {std::move(node), end, bodyEnd};
    return static_cast<MD_OFFSET>(closeEnd);
}

int MarkdownParser::enterBlock(MD_BLOCKTYPE type, void* detail, void* userdata) {
    
    std::shared_ptr<SyntaxNode> node = nullptr;
    
    static const MD_CHAR* head[6] = { "h1", "h2", "h3", "h4", "h5", "h6" };
    MarkdownParser* parser = static_cast<MarkdownParser*>(userdata);

    switch(type) {
        case MD_BLOCK_DOC: {
            node = std::make_shared<DocSyntaxNode>("doc", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_QUOTE: {
            node = std::make_shared<QuoteSyntaxNode>("ref", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_UL: {
            MD_BLOCK_UL_DETAIL *info = (MD_BLOCK_UL_DETAIL *)detail;
            bool isTight = info->is_tight;
            std::string mark(1, info->mark);
            node = std::make_shared<UlSyntaxNode>("ul", std::map<std::string, std::string>{{"is_tight", std::to_string(isTight)}, {"mark", mark}});
            break;
        }
        case MD_BLOCK_OL: {
            MD_BLOCK_OL_DETAIL *info = (MD_BLOCK_OL_DETAIL *)detail;
            std::string delimiter(1, info->mark_delimiter);
            int index = info->start;
            bool isTight = info->is_tight;
            node = std::make_shared<OlSyntaxNode>("ol", std::map<std::string, std::string>{
                {"delimiter", delimiter},
                {"index", std::to_string(index)},
                {"is_tight", std::to_string(isTight)}
            });
            break;
        }
        case MD_BLOCK_LI: {
            MD_BLOCK_LI_DETAIL *info = (MD_BLOCK_LI_DETAIL *)detail;
            int isTask = info->is_task;
            std::string mark(1, info->task_mark);
            MD_OFFSET offset = info->task_mark_offset;
            node = std::make_shared<LiSyntaxNode>("li", std::map<std::string, std::string>{
                {"is_task", std::to_string(isTask)},
                {"mark", mark},
                {"offset", std::to_string(offset)}
            });
            if (isTask && offset >= 0) {
                SourceRange sourceRange;
                sourceRange.start = static_cast<int>(offset);
                sourceRange.end = sourceRange.start + 1;
                node->setSourceRange(sourceRange);
            }
            break;
        }
        case MD_BLOCK_HR: {
            node = std::make_shared<HrSyntaxNode>("hr");
            break;
        }
        case MD_BLOCK_H: {
            int level = ((MD_BLOCK_H_DETAIL*)detail)->level;
            const MD_CHAR *name = head[level - 1];
            node = std::make_shared<HxxSyntaxNode>(name, std::map<std::string, std::string>{ {"level", std::to_string(level)} });
            break;
        }
        case MD_BLOCK_CODE: {
            const MD_BLOCK_CODE_DETAIL *info = static_cast<const MD_BLOCK_CODE_DETAIL *>(detail);
            std::map<std::string, std::string> attributes;
            if (info && info->lang.text && info->lang.size > 0) {
                attributes["language"] = std::string(info->lang.text, info->lang.size);
            }
            if (info && info->info.text && info->info.size > 0) {
                attributes["info"] = std::string(info->info.text, info->info.size);
            }
            if (info && info->fence_char != 0) {
                attributes["fence-char"] = std::string(1, info->fence_char);
            }
            auto code = std::make_shared<FenceCodeSyntaxNode>("fence_code", attributes);
            if (info && info->fence_char != 0) code->setOpeningFenceStart(static_cast<int>(info->source_beg));
            node = std::move(code);
            break;
        }
        case MD_BLOCK_LATEXMATH: {
            if (parser->customElements_ && parser->customElements_->contains(CustomElementKey::latex())) {
                CustomElementRequest request; request.key = CustomElementKey::latex();
                request.structure = CustomElementStructure::Block; request.displayMath = true;
                node = std::make_shared<CustomElementSyntaxNode>(parser->customElements_, std::move(request));
                const auto* info = static_cast<const MD_BLOCK_LATEXMATH_DETAIL*>(detail);
                node->setSourceRange({static_cast<int>(info->source_beg), static_cast<int>(info->source_end)});
                break;
            }

            const auto* info = static_cast<const MD_BLOCK_LATEXMATH_DETAIL*>(detail);
            node = std::make_shared<ParagraphSyntaxNode>("latex-math-display", std::map<std::string, std::string>{
                {"extension", "latex-math-display"}, {"fallback", "parse-as-text"}
            });
            node->setSourceRange({static_cast<int>(info->source_beg), static_cast<int>(info->source_end)});
            parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning,
                ParserDiagnosticKind::UnsupportedBlock, "math block preserved with text fallback", "latex-math-display"));
            break;
        }
        case MD_BLOCK_HTML: {
            const auto* html = static_cast<const MD_BLOCK_HTML_DETAIL*>(detail);
            if (html && html->custom) {
                const auto found = parser->opaqueBlocks_.find(html->source_beg);
                if (found == parser->opaqueBlocks_.end()) return 1;
                const auto& block = found->second;
                node = block.node;
                node->setSourceRange({static_cast<int>(html->source_beg), static_cast<int>(html->source_end)});
                node->prepareCustomContent(parser->sourceContent().substr(block.bodyStart, block.bodyEnd - block.bodyStart),
                    [parser](const std::string& source) {
                        if (parser->mCustomRegionDepth >= parser->mLimits.maxNestingDepth) throw std::runtime_error("Custom Markdown region nesting limit exceeded");
                        MarkdownParser nested(parser->mBuildParam);
                        nested.mCustomRegionDepth = parser->mCustomRegionDepth + 1;
                        nested.setLimits(parser->mLimits);
                        nested.setUrlPolicy(parser->mUrlPolicy);
                        nested.setHtmlAttributePolicy(parser->mHtmlAttributePolicy);
                        MarkdownExtensionOptions options;
                        options.preset = parser->mExtensionRegistry.preset;
                        options.overrides = parser->mExtensionRegistry.registry.states;
                        options.platformFeatureMask = parser->mExtensionRegistry.platformFeatureMask;
                        // Keep the same extension snapshot inside the single engine-owned body.
                        options.allowedCustomHtmlTags = parser->mExtensionRegistry.allowedCustomHtmlTags;
                        nested.setExtensionOptions(options);
                        nested.setCustomNodeFactory(parser->customNodeFactory_);
                        nested.setCustomElementRegistry(parser->customElements_);
                        nested.parse(source);
                        if (!nested.rootNode() || nested.budgetExceeded()) throw std::runtime_error("custom Markdown region parse failed");
                        const size_t count = nested.rootNode()->subtreeNodeCount();
                        if (count > parser->mLimits.maxNodeCount - std::min(parser->mNodeCount, parser->mLimits.maxNodeCount))
                            throw std::runtime_error("custom Markdown region node budget exceeded");
                        parser->mNodeCount += count;
                        return nested.rootNode();
                    });
                parser->readingOpaqueBlock_ = true;
                break;
            }
            parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsupportedBlock, "raw HTML block skipped", "html"));
            break;
        }
        case MD_BLOCK_P: {
            node = std::make_shared<ParagraphSyntaxNode>("p", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_TABLE: {
            MD_BLOCK_TABLE_DETAIL *info = (MD_BLOCK_TABLE_DETAIL *)detail;
            node = std::make_shared<TableSyntaxNode>("table", std::map<std::string, std::string>{{"col_count", std::to_string(info->col_count)},
                {"head_row_count", std::to_string(info->head_row_count)},
                {"body_row_count", std::to_string(info->body_row_count)}});
            break;
        }
        case MD_BLOCK_THEAD: {
            node = std::make_shared<TheadSyntaxNode>("thead", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_TBODY: {
            node = std::make_shared<TbodySyntaxNode>("tbody", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_TR: {
            node = std::make_shared<TrSyntaxNode>("tr", std::map<std::string, std::string>{});
            break;
        }
        case MD_BLOCK_TH: {
            MD_BLOCK_TD_DETAIL *info = (MD_BLOCK_TD_DETAIL *)detail;
            const Align align = info->align == MD_ALIGN_CENTER ? Align::Center : info->align == MD_ALIGN_RIGHT ? Align::Right : Align::Left;
            node = std::make_shared<ThSyntaxNode>(align);
            break;
        }
        case MD_BLOCK_TD: {
            // Body cells use the column alignment already stored by their header.
            node = std::make_shared<TdSyntaxNode>("td");
            break;
        }
        default:
            // New upstream extensions need an explicit Markline AST adapter.
            return 1;
    }
    
    if (!node) return 0;
    
    return parser->pushNode(node) ? 0 : 1;
}

int MarkdownParser::leaveBlock(MD_BLOCKTYPE type, void* detail, void* userdata) {
    auto* owner = static_cast<MarkdownParser*>(userdata);
    if ((type == MD_BLOCK_H || type == MD_BLOCK_CODE) && owner->mCurrentNode) {
        const auto& children = owner->mCurrentNode->mChildren;
        const bool missingBodyRange = children.empty() || (type == MD_BLOCK_CODE &&
            std::none_of(children.begin(), children.end(),
                [](const std::shared_ptr<SyntaxNode>& child) { return child && child->getSourceRange().isValid(); }));
        if (missingBodyRange) {
            // Empty blocks (and synthesized blank code lines) have no mapped text.
            // Preserve body ranges for nonempty blocks; seed only the missing anchor.
            SourceRange syntax;
            if (type == MD_BLOCK_H) {
                const auto* info = static_cast<const MD_BLOCK_H_DETAIL*>(detail);
                syntax = {static_cast<int>(info->source_beg), static_cast<int>(info->source_end)};
            } else {
                const auto* info = static_cast<const MD_BLOCK_CODE_DETAIL*>(detail);
                syntax = {static_cast<int>(info->source_beg), static_cast<int>(info->source_end)};
            }
            owner->mCurrentNode->setSourceRange(syntax);
        }
    }
    if (type == MD_BLOCK_HTML && owner->readingOpaqueBlock_) {
        owner->readingOpaqueBlock_ = false;
        owner->popNode(owner->mCurrentNode->getName());
        return 0;
    }
    if (type == MD_BLOCK_HTML) return 0;
    std::string name = "";
    
    static const MD_CHAR* head[6] = { "h1", "h2", "h3", "h4", "h5", "h6" };
    switch(type) {
        case MD_BLOCK_DOC: name = "doc"; break;
        case MD_BLOCK_QUOTE: name = "ref"; break;
        case MD_BLOCK_UL: name = "ul"; break;
        case MD_BLOCK_OL: name = "ol"; break;
        case MD_BLOCK_LI: name = "li"; break;
        case MD_BLOCK_HR: name = "hr"; break;
        case MD_BLOCK_H: {
            int level = ((MD_BLOCK_H_DETAIL*)detail)->level;
            name = head[level - 1];
            break;
        }
        case MD_BLOCK_CODE: name = "fence_code"; break;
        case MD_BLOCK_LATEXMATH: name = "latex-math-display"; break;
        case MD_BLOCK_HTML: /* not support */ break;
        case MD_BLOCK_P: name = "p"; break;
        case MD_BLOCK_TABLE: name = "table"; break;
        case MD_BLOCK_THEAD:name = "thead"; break;
        case MD_BLOCK_TBODY:name = "tbody"; break;
        case MD_BLOCK_TR:name = "tr"; break;
        case MD_BLOCK_TH:name = "th"; break;
        case MD_BLOCK_TD:name = "td"; break;
        default: return 1;
    }
    std::shared_ptr<SyntaxNode> node = nullptr;
    MarkdownParser* parser = static_cast<MarkdownParser*>(userdata);
    parser->popNode(name);
    return 0;
}

int MarkdownParser::enterSpan(MD_SPANTYPE type, void* detail, void* userdata) {
    std::shared_ptr<SyntaxNode> node = nullptr;
    MarkdownParser* parser = static_cast<MarkdownParser*>(userdata);

    switch(type) {
        case MD_SPAN_EM: {
            node = std::make_shared<ItalicSyntaxNode>("italic");
            break;
        }
        case MD_SPAN_STRONG: {
            node = std::make_shared<BoldSyntaxNode>("bold");
            break;
        }
        case MD_SPAN_U: {
            node = std::make_shared<ULineSyntaxNode>("u");
            break;
        }
        case MD_SPAN_A: {
            MD_SPAN_A_DETAIL *info = (MD_SPAN_A_DETAIL *)detail;
            std::string title = std::string(info->title.text, info->title.size);
            std::string href = std::string(info->href.text, info->href.size);
            const bool allowed = parser->isUrlAllowed(href, false);
            SourceRange sourceRange;
            sourceRange.start = static_cast<int>(info->start);
            sourceRange.end = static_cast<int>(info->end);
            if (!allowed) {
                parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsafeUrl,
                                                              "link URL scheme blocked by parser policy", "a", sourceRange));
                href.clear();
            }
            std::map<std::string, std::string> attribute =  {{"title", title}, {"href", href}, {"blocked_url", allowed ? "false" : "true"}};
            node = std::make_shared<HrefSyntaxNode>("a", attribute);
            node->setSourceRange(sourceRange);
            break;
        }
        case MD_SPAN_IMG: {
            MD_SPAN_IMG_DETAIL *info = (MD_SPAN_IMG_DETAIL *)detail;
            std::string title = std::string(info->title.text, info->title.size);
            std::string src = std::string(info->src.text, info->src.size);
            const bool allowed = parser->isUrlAllowed(src, true);
            SourceRange sourceRange;
            sourceRange.start = static_cast<int>(info->start);
            sourceRange.end = static_cast<int>(info->end);
            if (!allowed) {
                parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsafeUrl,
                                                              "image URL scheme blocked by parser policy", "img", sourceRange));
                src.clear();
            }
            std::map<std::string, std::string> attribute = {{"title", title}, {"src", src}, {"blocked_url", allowed ? "false" : "true"}};
            node = parser->createCustomNode("img", attribute);
            if (!node) node = std::make_shared<ImageSyntaxNode>("img", attribute, parser->mBuildParam);
            if (node) {
                node->setSourceRange(sourceRange);
            }
            break;
        }
        case MD_SPAN_CODE: {
            node = std::make_shared<CodeSyntaxNode>("code");
            if (detail) {
                MD_SPAN_CODE_DETAIL *info = (MD_SPAN_CODE_DETAIL *)detail;
                SourceRange sourceRange;
                sourceRange.start = static_cast<int>(info->start);
                sourceRange.end = static_cast<int>(info->end);
                node->setSourceRange(sourceRange);
            }
            break;
        }
        case MD_SPAN_DEL: {
            node = std::make_shared<DelSyntaxNode>("del");
            break;
        }
        case MD_SPAN_LATEXMATH: {
            if (parser->customElements_ && parser->customElements_->contains(CustomElementKey::latex())) {
                CustomElementRequest request; request.key = CustomElementKey::latex();
                request.structure = CustomElementStructure::Inline; request.displayMath = false;
                node = std::make_shared<CustomElementSyntaxNode>(parser->customElements_, std::move(request));
                break;
            }

            node = std::make_shared<SyntaxNode>("latex-math", std::map<std::string, std::string>{{"extension", "latex-math"}, {"fallback", "parse-as-text"}});
            parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsupportedSpan, "extension preserved with text fallback", "latex-math"));
            break;
        }
        case MD_SPAN_LATEXMATH_DISPLAY: {
            if (parser->customElements_ && parser->customElements_->contains(CustomElementKey::latex())) {
                CustomElementRequest request; request.key = CustomElementKey::latex();
                request.structure = CustomElementStructure::Inline; request.displayMath = true;
                node = std::make_shared<CustomElementSyntaxNode>(parser->customElements_, std::move(request));
                break;
            }

            node = std::make_shared<SyntaxNode>("latex-math-display", std::map<std::string, std::string>{
                {"extension", "latex-math-display"}, {"fallback", "parse-as-text"}
            });
            parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsupportedSpan, "extension preserved with text fallback", "latex-math-display"));
            break;
        }
        case MD_SPAN_WIKILINK: {
            node = std::make_shared<SyntaxNode>("wiki-link", std::map<std::string, std::string>{{"extension", "wiki-link"}, {"fallback", "parse-as-text"}});
            parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsupportedSpan, "extension preserved with text fallback", "wiki-link"));
            break;
        }
        default:
            // Kept disabled until both parsing and presentation are supported.
            return 1;
    }
    
    if (node) {
        if (!parser->pushNode(node)) return 1;
    }
    return 0;
}

int MarkdownParser::leaveSpan(MD_SPANTYPE type, void* detail, void* userdata) {
    std::string name = "";
    switch(type) {
        case MD_SPAN_EM: name = "italic"; break;
        case MD_SPAN_STRONG: name = "bold"; break;
        case MD_SPAN_U:name = "u"; break;
        case MD_SPAN_A:name = "a"; break;
        case MD_SPAN_IMG: name = "img"; break;
        case MD_SPAN_CODE: name = "code"; break;
        case MD_SPAN_DEL: name = "del"; break;
        case MD_SPAN_LATEXMATH: name = "latex-math"; break;
        case MD_SPAN_LATEXMATH_DISPLAY: name = "latex-math-display"; break;
        case MD_SPAN_WIKILINK: name = "wiki-link"; break;
        default: break;
    }
    
    MarkdownParser* parser = static_cast<MarkdownParser*>(userdata);
    parser->popNode(name);

    return 0;
}

int MarkdownParser::foundText(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
    MarkdownParser* parser = static_cast<MarkdownParser*>(userdata);
    std::shared_ptr<SyntaxNode> node = nullptr;
    SourceRange callbackRange;
    const uintptr_t inputBegin = reinterpret_cast<uintptr_t>(parser->mInputBegin);
    const uintptr_t textBegin = reinterpret_cast<uintptr_t>(text);
    if (parser->mInputBegin && textBegin >= inputBegin && textBegin + size <= inputBegin + parser->mInputSize) {
        callbackRange.start = static_cast<int>(textBegin - inputBegin);
        callbackRange.end = callbackRange.start + static_cast<int>(size);
    }
    
    if (parser->readingOpaqueBlock_) return 0;
    if (type == MD_TEXT_HTML) {
        std::string html = std::string(text, text+size);
#if defined(DEBUG) && DEBUG
        parser->recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Info, ParserDiagnosticKind::RawHtml, "raw inline HTML encountered", "html", callbackRange));
#endif
        parser->parseHtmlTag(html, callbackRange);
        return 0;
    }

    switch(type) {
        case MD_TEXT_NULLCHAR: {
            std::string content = std::string(" ");
            node = std::make_shared<TextSyntaxNode>(content, std::map<std::string, std::string>{});
            break;
        }
        case MD_TEXT_SOFTBR:
        case MD_TEXT_BR: {
            node = std::make_shared<BrSyntaxNode>("br", std::map<std::string, std::string>{{"break-kind", type == MD_TEXT_BR ? "hard" : "soft"}});
            break;
        }
        case MD_TEXT_ENTITY: {
            std::string entity = decodeEntity(text, size);
            node = std::make_shared<TextSyntaxNode>(entity, std::map<std::string, std::string>{});
            node->setTextSourceIsAtomic(true);
            break;
        }
        default: {
            std::string content = std::string(text, text+size);
            // Verbatim code callbacks can contain NUL without a separate NULLCHAR callback.
            std::replace(content.begin(), content.end(), '\0', ' ');
            node = std::make_shared<TextSyntaxNode>(content, std::map<std::string, std::string>{});
            break;
        }
    }
    if (!node) return 0;
    const bool blockCode = type == MD_TEXT_CODE && parser->mCurrentNode && parser->mCurrentNode->getName() == "fence_code";
    if (blockCode && !callbackRange.isValid() && size > 0 && std::all_of(text, text + size, [](char byte) { return byte == ' '; })) node->setTextSourceIsAtomic(true);
    if (blockCode && callbackRange.isValid()) {
        auto& children = parser->mCurrentNode->mChildren;
        size_t first = children.size(), spaces = 0;
        while (first > 0 && children[first - 1]->textSourceIsAtomic()) {
            spaces += children[--first]->getRawContent().size();
        }
        if (spaces > 0) {
            size_t lineStart = callbackRange.start;
            while (lineStart > 0 && parser->mInputBegin[lineStart - 1] != '\n' && parser->mInputBegin[lineStart - 1] != '\r') --lineStart;
            size_t column = 0;
            std::vector<std::pair<size_t, size_t>> columns;
            for (size_t byte = lineStart; byte < static_cast<size_t>(callbackRange.start); ++byte) {
                const char ch = parser->mInputBegin[byte];
                const size_t next = ch == '\t' ? column + 4 - column % 4 : column + 1;
                if (ch == ' ' || ch == '\t') columns.push_back({byte, next});
                else columns.clear();
                column = next;
            }
            const size_t target = column > spaces ? column - spaces : 0;
            auto start = std::find_if(columns.begin(), columns.end(), [&](const std::pair<size_t, size_t>& value) { return value.second > target; });
            if (start != columns.end()) {
                const SourceRange indentation = {static_cast<int>(start->first), callbackRange.start};
                for (size_t index = first; index < children.size(); ++index) children[index]->setSourceRange(indentation);
            }
        }
    }
    if (callbackRange.isValid()) {
        node->setSourceRange(callbackRange);
    } else if (parser->mCurrentNode && !parser->mCurrentNode->mChildren.empty()) {
        // md4c synthesizes verbatim indentation and line endings from static
        // buffers. Anchor those bytes at the preceding source fragment edge.
        const SourceRange previous = parser->mCurrentNode->mChildren.back()->getSourceRange();
        if (previous.isValid()) {
            int end = previous.end;
            if (type == MD_TEXT_CODE && (parser->mCurrentNode->getNodeCode() == NodeCode::Code || (blockCode && size == 1 && text[0] == '\n')) &&
                static_cast<size_t>(end) < parser->mInputSize) {
                if (parser->mInputBegin[end] == '\r') ++end;
                if (static_cast<size_t>(end) < parser->mInputSize && parser->mInputBegin[end] == '\n') ++end;
            }
            node->setSourceRange({previous.end, end});
        }
    }
    return parser->addChildNode(node) ? 0 : 1;
}

void MarkdownParser::parseHtmlTag(const std::string& fragment, SourceRange sourceRange) {
    std::string html = std::move(mPendingHtmlTag);
    mPendingHtmlTag.clear();
    if (!html.empty()) {
        const int end = sourceRange.isValid() ? sourceRange.end : mPendingHtmlRange.end;
        sourceRange = {mPendingHtmlRange.start, end};
    }
    html += fragment;
    // Inline tag callbacks may be split at a newline, including inside src.
    // Preserve the original bytes/range and parse attributes only once complete.
    if (html.size() > 1 && html.front() == '<' &&
        (std::isalpha(static_cast<unsigned char>(html[1])) || html[1] == '/')) {
        char quote = 0; bool complete = false;
        for (size_t index = 1; index < html.size(); ++index) {
            const char ch = html[index];
            if (quote) { if (ch == quote) quote = 0; }
            else if (ch == '\'' || ch == '"') quote = ch;
            else if (ch == '>') { complete = true; break; }
        }
        if (!complete) { mPendingHtmlTag = std::move(html); mPendingHtmlRange = sourceRange; return; }
    }
    std::shared_ptr<HtmlTagBaseNode> node = nullptr;
    if (html == "\n") {
        node = std::make_shared<BrSyntaxNode>("br");
        addChildNode(node);
        return;
    }
    
    HtmlTagParser tagParser(html);
    if (!isBuiltinHtmlTag(tagParser.tagName()) && !isCustomHtmlTagAllowed(tagParser.tagName())) {
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::DisallowedHtmlTag,
                                              "custom inline HTML tag blocked by parser policy", tagParser.tagName(), sourceRange));
        return;
    }
    tagParser.setAttributes(sanitizeHtmlAttributes(tagParser.tagName(), tagParser.attributes(), sourceRange));
#if defined(DEBUG) && DEBUG
    recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Info, ParserDiagnosticKind::HtmlInline, "inline HTML tag parsed", tagParser.tagName(), sourceRange));
#endif
    if (tagParser.tagName() == "img" || isCustomHtmlTagAllowed(tagParser.tagName())) {
        tagParser.setCustomNodeFactory([this](const std::string& name, const std::map<std::string, std::string>& attributes) { return createCustomNode(name, attributes); });
    }
    if (tagParser.isSelfClosing()) {
        node = tagParser.getNode();
        if (node != nullptr) {
            node->setSourceRange(sourceRange);
            pushNode(node);
            popNode(node->getName());
        }
    } else {
        if (tagParser.isEndTag()) {
            popNode(tagParser.tagName());
        } else {
            node = tagParser.getNode();
            if (node != nullptr) {
                node->setSourceRange(sourceRange);
                pushNode(node);
            }
        }
    }
}

void MarkdownParser::setExtensionOptions(const MarkdownExtensionOptions& options) {
    mExtensionRegistry = MarkdownExtensionCatalog::resolve(options);
}

bool MarkdownParser::isUrlAllowed(const std::string& url, bool image) const {
    size_t begin = 0;
    while (begin < url.size() && static_cast<unsigned char>(url[begin]) <= 0x20) ++begin;
    size_t end = url.size();
    while (end > begin && static_cast<unsigned char>(url[end - 1]) <= 0x20) --end;
    if (begin == end) return true;

    const size_t colon = url.find(':', begin);
    const size_t delimiter = url.find_first_of("/?#", begin);
    if (colon == std::string::npos || (delimiter != std::string::npos && delimiter < colon)) {
        return mUrlPolicy.allowRelativeUrls;
    }
    if (colon == begin) return false;
    std::string scheme = url.substr(begin, colon - begin);
    if (!std::isalpha(static_cast<unsigned char>(scheme.front()))) return false;
    for (char& ch : scheme) {
        const unsigned char byte = static_cast<unsigned char>(ch);
        if (!std::isalnum(byte) && ch != '+' && ch != '-' && ch != '.') return false;
        ch = static_cast<char>(std::tolower(byte));
    }
    const auto& allowed = image ? mUrlPolicy.allowedImageSchemes : mUrlPolicy.allowedLinkSchemes;
    return std::find(allowed.begin(), allowed.end(), scheme) != allowed.end();
}

bool MarkdownParser::isBuiltinHtmlTag(const std::string& tagName) const {
    static const char* tags[] = {
        "h1", "h2", "h3", "h4", "h5", "h6", "br", "hr", "b", "em", "i", "u",
        "del", "sout", "sub", "sup", "a", "img", "div", "span", "p", "ul", "ol", "li",
        "table", "thead", "tbody", "tr", "th", "td"
    };
    std::string normalized = tagName;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return std::find(std::begin(tags), std::end(tags), normalized) != std::end(tags);
}

bool MarkdownParser::isCustomHtmlTagAllowed(const std::string& tagName) const {
    if (!mExtensionRegistry.htmlSpansAllowed) return false;
    std::string normalized = tagName;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    if (isBuiltinHtmlTag(normalized)) return false;
    for (const auto& allowed : mExtensionRegistry.allowedCustomHtmlTags) {
        std::string candidate = allowed;
        std::transform(candidate.begin(), candidate.end(), candidate.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        if (candidate == normalized) return true;
    }
    return customHtmlTagPredicate_ && customHtmlTagPredicate_(normalized);
}

std::map<std::string, std::string> MarkdownParser::sanitizeHtmlAttributes(const std::string& tagName, const std::map<std::string, std::string>& attributes,
    SourceRange sourceRange) {
    std::map<std::string, std::string> sanitized;
    for (const auto& attribute : attributes) {
        std::string key = attribute.first;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        const bool dataAttribute = key.size() > 5 && key.compare(0, 5, "data-") == 0;
        const bool explicitlyAllowed = std::find(mHtmlAttributePolicy.allowedAttributes.begin(), mHtmlAttributePolicy.allowedAttributes.end(), key) !=
                                       mHtmlAttributePolicy.allowedAttributes.end();
        if ((!explicitlyAllowed && !(dataAttribute && mHtmlAttributePolicy.allowDataAttributes)) ||
            key == "style" || (key.size() > 2 && key.compare(0, 2, "on") == 0)) {
            recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::StrippedHtmlAttribute,
                                                  "inline HTML attribute stripped by parser policy", tagName, sourceRange));
            continue;
        }
        if ((key == "href" || key == "src") && !isUrlAllowed(attribute.second, key == "src")) {
            sanitized[key] = std::string();
            sanitized["blocked_url"] = "true";
            recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::UnsafeUrl,
                                                  "inline HTML URL scheme blocked by parser policy", tagName, sourceRange));
            continue;
        }
        sanitized[key] = attribute.second;
    }
    return sanitized;
}

std::shared_ptr<SpecNode> MarkdownParser::buildSpecNode() {
    return !mBudgetExceeded && mRootNode ? mRootNode->buildSpecNode() : nullptr;
}

void MarkdownParser::adoptRootNode(std::shared_ptr<SyntaxNode> rootNode, std::string sourceContent) {
    adoptSnapshot(std::move(rootNode), std::make_shared<const std::string>(std::move(sourceContent)));
}

void MarkdownParser::adoptSnapshot(std::shared_ptr<SyntaxNode> rootNode, std::shared_ptr<const std::string> source) {
    mRootNode = std::move(rootNode);
    mSourceContent = std::move(source);
    mCurrentNode.reset();
    while (!mNodeStatck.empty()) mNodeStatck.pop();
    mNodeCount = mRootNode ? mRootNode->subtreeNodeCount() : 0;
    mBudgetExceeded = mNodeCount > mLimits.maxNodeCount;
}

void MarkdownParser::setBuildParam(const std::shared_ptr<MLBuildParam>& param) {
    mBuildParam = param;
    if (mBuildParam) mBuildParam->normalize();
    mExtensionRegistry.registry.setEnabled(MarkdownExtensionId::LatexMathSpans, param && param->enableMath);
}

std::string MarkdownParser::getRawContent() {
    return mRootNode ? mRootNode->getRawContent() : std::string();
}

bool MarkdownParser::pushNode(const std::shared_ptr<SyntaxNode> &node) {
    if (!node || mNodeCount >= mLimits.maxNodeCount || mNodeStatck.size() >= mLimits.maxNestingDepth) {
        mBudgetExceeded = true;
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Error, ParserDiagnosticKind::BudgetExceeded,
                                              "parser AST exceeds configured node or nesting budget"));
        return false;
    }
    ++mNodeCount;
    if (mCurrentNode) {
        mCurrentNode->addChild(node);
        node->setParent(mCurrentNode);
        mCurrentNode = node;
    } else {
        mRootNode = node;
        mCurrentNode = node;
    }
    mNodeStatck.push(mCurrentNode);
    return true;
}

void MarkdownParser::popNode(const std::string& name) {
    if (mNodeStatck.empty()) {
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning,
                                              ParserDiagnosticKind::ParseError,
                                              "closing tag has no matching open node", name));
        return;
    }

    std::stack<std::shared_ptr<SyntaxNode>> search = mNodeStatck;
    bool found = false;
    while (!search.empty()) {
        if (search.top() && search.top()->getName() == name) {
            found = true;
            break;
        }
        search.pop();
    }
    if (!found) {
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning,
                                              ParserDiagnosticKind::ParseError,
                                              "closing tag has no matching open node", name));
        return;
    }

    if (!mNodeStatck.top() || mNodeStatck.top()->getName() != name) {
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Warning, ParserDiagnosticKind::ParseError,
                                              "misnested tag recovered by closing intervening nodes", name));
    }
    while (!mNodeStatck.empty()) {
        const bool matched = mNodeStatck.top() && mNodeStatck.top()->getName() == name;
        mNodeStatck.pop();
        if (matched) break;
    }
    mCurrentNode = mNodeStatck.empty() ? nullptr : mNodeStatck.top();
}

bool MarkdownParser::addChildNode(const std::shared_ptr<SyntaxNode>& node) {
    if (!node || !mCurrentNode || mNodeCount >= mLimits.maxNodeCount) {
        mBudgetExceeded = true;
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Error,
                                              ParserDiagnosticKind::BudgetExceeded,
                                              "parser AST exceeds configured node budget"));
        return false;
    }
    ++mNodeCount;
    mCurrentNode->addChild(node);
    node->setParent(mCurrentNode);
    return true;
}

void MarkdownParser::setCustomNodeFactory(const CustomNodeFactory& factory) {
    customNodeFactory_ = factory;
}

void MarkdownParser::recordDiagnostic(const ParserDiagnostic& diagnostic) {
    mDiagnostics.push_back(diagnostic);
}

void MarkdownParser::parseErrorProcess(int ret) {
    if (ret == 0) return;
    const std::string reason = mBudgetExceeded ? "parser AST exceeds configured node or nesting budget" : "[Markline ParseError]: parser rejected the document";
    if (!mBudgetExceeded) {
        recordDiagnostic(ParserDiagnostic::create(ParserDiagnosticSeverity::Error, ParserDiagnosticKind::ParseError, reason));
    }
    reportParseFailure(reason);
}

void MarkdownParser::reportParseFailure(const std::string& reason) {
    if (mParseFailureReported) return;
    mParseFailureReported = true;
    if (mParseErrorCallback) mParseErrorCallback(reason);
}


void MarkdownParser::setCustomElementRegistry(std::shared_ptr<const CustomElementRegistrySnapshot> registry) {
    customElements_ = std::move(registry);
}

std::shared_ptr<SyntaxNode> MarkdownParser::createCustomNode(const std::string& name,
    const std::map<std::string, std::string>& attributes) {
    if (customElements_) {
        const auto key = CustomElementKey::customTag(name);
        if (customElements_->contains(key)) {
            CustomElementRequest request; request.key = key;
            request.attributes = attributes; request.structure = customElements_->structure(key);
            return std::make_shared<CustomElementSyntaxNode>(customElements_, std::move(request));
        }
    }
    return customNodeFactory_ ? customNodeFactory_(name, attributes) : nullptr;
}

} // namespace md
