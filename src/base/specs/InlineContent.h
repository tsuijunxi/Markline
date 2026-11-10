//
//  InlineContent.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InlineItem.h"

#include <vector>

namespace md {

class SyntaxNode;

// Flatten syntax into paragraph input, preserving inherited semantics and source mappings.
std::vector<InlineItem> buildInlineItems(SyntaxNode& node);
// Exclude nested blocks when collecting the inline content owned by a list item.
std::vector<InlineItem> buildDirectInlineItems(SyntaxNode& node);

} // namespace md
