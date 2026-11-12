//
//  AndroidParagraphTextRuntimeAdapter.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidParagraphTextRuntimeAdapter.h"

#include "FriBidiResolver.h"

#include <algorithm>

namespace md {

FontFallbackRuntimeResult AndroidParagraphTextRuntimeAdapter::adapt(const AndroidFontRunProviderResult& input, const FontFallbackRuntimeOptions& options) {
    FontFallbackRuntimeResult result;
    result.item = input.item;
    FriBidiResolver bidi;
    result.bidiParagraph = options.paragraphBidi ? sliceBidiParagraph(*options.paragraphBidi, options.paragraphTextOffset,
                             options.paragraphTextOffset + input.item.text.size(), input.item.sourceRange)
        : bidi.resolve(input.item.text, input.item.sourceRange);
    result.usedFriBidi = FriBidiResolver::available();
    result.usedRealShaping = true;
    result.completeTextCoverage = input.rangesContinuous && input.allScalarsMapped;
    result.missingGlyphCount = input.missingGlyphCount;

    auto validBidiRun = [&input](const BidiRun& run) {
        return run.textStart < run.textEnd && run.textEnd <= input.item.text.size() && (!input.item.sourceRange.isValid() || run.sourceRange.isValid());
    };
    std::vector<std::pair<size_t, size_t>> logicalRanges;
    std::vector<std::pair<size_t, size_t>> visualRanges;
    for (const BidiRun& run : result.bidiParagraph.logicalRuns) {
        if (validBidiRun(run)) logicalRanges.emplace_back(run.textStart, run.textEnd);
    }
    for (const BidiRun& run : result.bidiParagraph.visualRuns) {
        if (validBidiRun(run)) visualRanges.emplace_back(run.textStart, run.textEnd);
    }
    std::sort(logicalRanges.begin(), logicalRanges.end());
    std::sort(visualRanges.begin(), visualRanges.end());
    result.bidiSourceMapReady = !logicalRanges.empty() && logicalRanges == visualRanges &&
        result.bidiParagraph.logicalRuns.size() == result.bidiParagraph.visualRuns.size();
    if (!result.bidiSourceMapReady) {
        result.issues.push_back("bidi logical-to-visual source map is incomplete");
    }

    if (!input.ready) {
        result.issues = input.issues;
        if (result.issues.empty()) result.issues.push_back("Android font runs are not ready");
        return result;
    }

    for (const AndroidFontShapingRun& source : input.runs) {
        FontFallbackRuntimeRun run;
        run.textStart = source.textStart;
        run.textEnd = source.textEnd;
        run.text = input.item.text.substr(source.textStart, source.textEnd - source.textStart);
        run.sourceRange = source.sourceRange;
        run.font.familyName = source.font.request.familyName;
        run.font.fontStyle = source.font.request.fontStyle;
        run.font.fontSize = source.font.request.fontSize;
        run.stableFontId = source.font.stableFontId;
        run.font.role = source.script == UnicodeScript::Emoji ? FontFallbackRole::Emoji : FontFallbackRole::Fallback;
        run.script = source.script;
        run.direction = source.direction;
        run.embeddingLevel = source.embeddingLevel;
        run.shaping.shapedRun = source.shaping.shapedRun;
        run.shaping.backend = HarfBuzzAdapterBackend::RealHarfBuzz;
        run.shaping.attemptedRealShaper = true;
        run.shaping.usedRealShaper = source.shaping.usedRealShaper;
        run.shaping.usedFallback = false;
        run.shaping.productionTransactionCommitted = source.shaping.ready();
        run.shaping.diagnostic = source.shaping.diagnostic;
        result.usedRealShaping = result.usedRealShaping && source.shaping.usedRealShaper;
        if (run.shaping.productionTransactionCommitted) {
            ++result.committedShapingTransactionCount;
        } else {
            ++result.abortedShapingTransactionCount;
        }
        result.runs.push_back(std::move(run));
    }
    result.fontIdentityReady = !result.runs.empty() && std::all_of(result.runs.begin(), result.runs.end(), [](const FontFallbackRuntimeRun& run) {
            return !run.stableFontId.empty() && run.sourceRange.isValid() && !run.font.familyName.empty();
        });
    result.fontFallbackCommitReady = result.completeTextCoverage && result.fontIdentityReady;
    if (!result.completeTextCoverage) {
        result.issues.push_back("runtime runs do not cover the complete UTF-8 input");
    }
    if (!result.fontIdentityReady) {
        result.issues.push_back("font fallback runs do not expose stable provider identity");
    }
    result.ready = !result.runs.empty() && result.completeTextCoverage && result.bidiSourceMapReady && result.fontFallbackCommitReady &&
        result.committedShapingTransactionCount > 0 && result.abortedShapingTransactionCount == 0 && result.usedRealShaping && result.issues.empty();
    return result;
}

}
