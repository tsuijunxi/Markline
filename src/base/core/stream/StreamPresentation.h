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
#include <vector>

namespace md {

class SyntaxNode;
struct MLBuildParam;

enum class StreamPresentationWait {
    None,
    Line,
    TableHeader,
    Inline
};

struct StreamPresentationBoundary final {
    size_t sourceEnd = 0;
    StreamPresentationWait wait = StreamPresentationWait::None;

    bool pending() const { return wait != StreamPresentationWait::None; }
};

// Publishes the current parse, including growing paragraphs and unresolved references.
// Incomplete link destinations, EOF reference definitions and table rows wait for their boundary.
class StreamPresentation final {
public:
    static StreamPresentationBoundary analyze(const std::string& source, const std::shared_ptr<SyntaxNode>& root,
        const std::vector<std::string>& customHtmlTags = {});

    // Null means an extension or source mapping needs the ordinary parser as a fallback.
    static std::shared_ptr<SyntaxNode> prefixRoot(const std::shared_ptr<SyntaxNode>& root, size_t end, const std::shared_ptr<MLBuildParam>& param, const std::string& source);
};

} // namespace md
