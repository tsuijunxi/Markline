#pragma once

#include "TextBoundary.h"

#include <vector>

namespace md { namespace thirdparty {

std::vector<TextBoundaryStrength> breakOpportunities(const std::string& text, TextBoundaryKind kind, const char* language = nullptr);

}}
