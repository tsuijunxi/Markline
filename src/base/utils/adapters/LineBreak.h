//
//  LineBreak.h
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "TextBoundary.h"

#include <vector>

namespace md { namespace adapters {

std::vector<TextBoundaryStrength> breakOpportunities(const std::string& text, TextBoundaryKind kind, const char* language = nullptr);

}}
