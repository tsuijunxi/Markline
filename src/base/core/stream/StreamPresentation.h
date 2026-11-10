//
//  StreamPresentation.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace md {

class SyntaxNode;
struct MLBuildParam;

enum class StreamPresentationWait {
    None,
    Line,
    Paragraph,
    TableHeader,
    Reference
};

struct StreamPresentationBoundary final {
    size_t sourceEnd = 0;
    StreamPresentationWait wait = StreamPresentationWait::None;

    bool pending() const { return wait != StreamPresentationWait::None; }
};

// Publishes parser-confirmed semantic units, never repaired or synthetic Markdown.
// Paragraphs wait for a block boundary; headings, table rows and code advance by line.
class StreamPresentation final {
public:
    static StreamPresentationBoundary analyze(const std::string& source, const std::shared_ptr<SyntaxNode>& root);

    // Null means an extension or source mapping needs the ordinary parser as a fallback.
    static std::shared_ptr<SyntaxNode> prefixRoot(const std::shared_ptr<SyntaxNode>& root, size_t end, const std::shared_ptr<MLBuildParam>& param);
};

} // namespace md
