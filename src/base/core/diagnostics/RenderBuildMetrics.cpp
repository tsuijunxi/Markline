//
//  RenderBuildMetrics.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderSnapshot.h"

namespace md {

std::unordered_map<std::string, uint64_t> RenderBuildMetrics::values() const {
#if defined(DEBUG) && DEBUG
    return {
        {"paragraphProjectionNanoseconds", paragraphProjectionNanoseconds}, {"headingResolutionNanoseconds", headingResolutionNanoseconds},
        {"nodeCollectionNanoseconds", nodeCollectionNanoseconds}, {"nodeLookupNanoseconds", nodeLookupNanoseconds}, {"interactionRegionNanoseconds", interactionRegionNanoseconds},
        {"commandBuildNanoseconds", commandBuildNanoseconds}, {"planValidationNanoseconds", planValidationNanoseconds}, {"planFreezeNanoseconds", planFreezeNanoseconds},
        {"blockContainerSplitNanoseconds", blockContainerSplitNanoseconds}, {"publicationSwapNanoseconds", publicationSwapNanoseconds}, {"sourceCopyNanoseconds", sourceCopyNanoseconds},
        {"reusedBlockProjectionCount", reusedBlockProjectionCount},
        {"paragraphCount", paragraphCount}, {"reusedParagraphCount", reusedParagraphCount}, {"reusedFragmentCount", reusedFragmentCount}, {"reusedGlyphCount", reusedGlyphCount},
        {"fragmentCount", fragmentCount}, {"glyphCount", glyphCount}, {"nodeCount", nodeCount},
        {"interactionRegionCount", interactionRegionCount}, {"commandCount", commandCount}, {"blockContainerCount", blockContainerCount}, {"copiedCommandCount", copiedCommandCount}, {"avoidedTextRunCount", avoidedTextRunCount}
    };
#else
    return {};
#endif
}

} // namespace md
