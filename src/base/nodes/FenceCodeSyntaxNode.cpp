//
//  FenceCodeSyntaxNode.cpp
//  Markline
//
//  Created by tsuijunxi on 20/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FenceCodeSyntaxNode.h"
#include "CodeBlockSpecNode.h"
#include <string>

namespace md {

std::shared_ptr<SpecNode> FenceCodeSyntaxNode::buildSpecNode() {
    const auto language = mAttributes.find("language");
    int sourceOffset = -1;
    size_t textBytes = 0;
    std::string source;
    bool linear = true;
    std::vector<SourceRange> textSourceRanges;
    for (const auto& child : mChildren) {
        if (!child) continue;
        const std::string text = child->getRawContent();
        if (text.empty()) continue;
        source.append(text);
        const SourceRange range = child->getSourceRange();
        if (sourceOffset < 0 && range.isValid()) sourceOffset = range.start;
        const bool childLinear = range.isValid() && !child->textSourceIsAtomic() && range.end - range.start == static_cast<int>(text.size());
        const bool contiguous = childLinear && sourceOffset >= 0 && range.start == sourceOffset + static_cast<int>(textBytes);
        if (linear && !contiguous) {
            // Materialize only when normalization or synthetic indentation needs a map.
            textSourceRanges.reserve(textBytes + text.size());
            for (size_t byte = 0; byte < textBytes; ++byte) textSourceRanges.push_back({sourceOffset + static_cast<int>(byte), sourceOffset + static_cast<int>(byte + 1)});
            linear = false;
        }
        if (!linear) for (size_t byte = 0; byte < text.size(); ++byte) textSourceRanges.push_back(childLinear ? SourceRange{range.start + static_cast<int>(byte), range.start + static_cast<int>(byte + 1)} : range);
        textBytes += text.size();
    }
    // Synthetic indentation without a source span has no independent bytes.
    // Anchor it at the next known source edge, not at a normalized-text offset.
    int edge = sourceOffset;
    for (auto range = textSourceRanges.rbegin(); range != textSourceRanges.rend(); ++range) {
        if (range->isValid()) edge = range->start;
        else if (edge >= 0) *range = {edge, edge};
    }
    std::shared_ptr<CodeBlockSpecNode> code = std::make_shared<CodeBlockSpecNode>(
        std::move(source),
        language == mAttributes.end() ? std::string() : language->second,
        sourceOffset,
        std::move(textSourceRanges));
    return bindSpecNode(code);
}

std::string FenceCodeSyntaxNode::getRawContent() {
    // md4c delivers code-block line endings as verbatim MD_TEXT_CODE text.
    // Preserve child text exactly; inserting separators here corrupts line structure.
    std::string result;
    for (const auto& child : mChildren) {
        if (child) result += child->getRawContent();
    }
    return result;
}

} // namespace md
