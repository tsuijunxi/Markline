//
//  HarfBuzzGlyphRunProduction.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzGlyphRunProduction.h"

#include <cmath>
#include <utility>

namespace md {

bool HarfBuzzGlyphRunProductionContract::readyForProduction() const {
    return usedRealShaper() && blockingIssueCount() == 0;
}

bool HarfBuzzGlyphRunProductionContract::usedRealShaper() const {
    return adapterResult.usedRealShaper && adapterResult.backend == HarfBuzzAdapterBackend::RealHarfBuzz;
}

size_t HarfBuzzGlyphRunProductionContract::blockingIssueCount() const {
    size_t count = 0;
    for (const auto& issue : issues) {
        if (issue.severity == IssueSeverity::Blocking) ++count;
    }
    return count;
}

size_t HarfBuzzGlyphRunProductionContract::warningIssueCount() const {
    size_t count = 0;
    for (const auto& issue : issues) {
        if (issue.severity == IssueSeverity::Warning) ++count;
    }
    return count;
}

HarfBuzzGlyphRunIssue HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind kind, IssueSeverity severity, std::string message,
                                                    SourceRange sourceRange) {
    return {kind, severity, std::move(message), sourceRange};
}

static bool clusterRangeValid(const ShapedTextRun& run, const TextCluster& cluster) {
    return cluster.textStart <= cluster.textEnd
        && cluster.textEnd <= run.text.size()
        && cluster.glyphStart <= cluster.glyphEnd
        && cluster.glyphEnd <= run.glyphs.size();
}

HarfBuzzGlyphRunProductionContract HarfBuzzGlyphRunProductionContract::build(HarfBuzzAdapterResult input, ShapedTextRun fallbackInput,
    bool hasFallbackRun) {
    HarfBuzzGlyphRunProductionContract contract;
    contract.adapterResult = std::move(input);
    contract.fallbackRun = std::move(fallbackInput);
    contract.hasFallbackRun = hasFallbackRun;
    const auto& adapterResult = contract.adapterResult;
    const auto& fallbackRun = contract.fallbackRun;

    const ShapedTextRun& run = adapterResult.shapedRun;
    if (!adapterResult.usedRealShaper) {
        std::string message;
#if defined(DEBUG) && DEBUG
        message = adapterResult.diagnostic;
#endif
        if (message.empty()) message = "real HarfBuzz shaper did not produce this run";
        contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::RealShaperUnavailable, IssueSeverity::Blocking,
                                                            std::move(message)));
    }
    if (run.glyphs.empty()) {
        contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingGlyphMapping, IssueSeverity::Blocking,
                                                            "glyph run has no glyph ids/positions"));
    }
    if (run.clusters.empty()) {
        contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingClusterMapping, IssueSeverity::Blocking,
                                                            "glyph run has no text-to-glyph cluster mapping"));
    }

    for (const auto& cluster : run.clusters) {
        if (!clusterRangeValid(run, cluster)) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::InvalidClusterRange, IssueSeverity::Blocking,
                                                                "cluster points outside shaped text or glyph vector", cluster.sourceRange));
        }
#if defined(DEBUG) && DEBUG
        if (adapterResult.requestedSourceRange.isValid() && !cluster.sourceRange.isValid()) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingSourceRange, IssueSeverity::Warning,
                                                                "cluster is missing source range copied from shaping request"));
        }
#endif
    }

#if defined(DEBUG) && DEBUG
    for (const auto& glyph : run.glyphs) {
        if (glyph.xAdvance == 0.0 && glyph.yAdvance == 0.0 && glyph.glyphId != 0) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::ZeroAdvance, IssueSeverity::Warning,
                                                                "glyph has zero advance; verify mark/ligature positioning", glyph.sourceRange));
        }
        if (adapterResult.requestedSourceRange.isValid() && !glyph.sourceRange.isValid()) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingSourceRange, IssueSeverity::Warning,
                                                                "glyph is missing source range copied from shaping request"));
        }
    }
#endif

    if (hasFallbackRun) {
        contract.advanceDelta = std::abs(run.advanceX - fallbackRun.advanceX);
        contract.glyphCountDelta = run.glyphs.size() > fallbackRun.glyphs.size()
            ? run.glyphs.size() - fallbackRun.glyphs.size()
            : fallbackRun.glyphs.size() - run.glyphs.size();
        if (contract.advanceDelta > 0.5 || contract.glyphCountDelta > 0) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::FallbackDiff, IssueSeverity::Info,
                                                                "real shaping differs from fallback; keep diff in golden corpus"));
        }
    }

    return contract;
}

HarfBuzzGlyphRunProductionContract HarfBuzzGlyphRunProductionContract::shape(const std::string& text, const TextShaperOptions& shaperOptions,
    const HarfBuzzFontRequest& fontRequest, const HarfBuzzFontProvider& fontProvider,
    const HarfBuzzAdapterOptions& adapterOptions, bool collectFallbackDiff) {
    HarfBuzzAdapterResult adapterResult = HarfBuzzShaperAdapter::shape(text, shaperOptions, fontRequest, fontProvider, adapterOptions);
    HarfBuzzGlyphRunProductionContract result;
    if (collectFallbackDiff) {
        InlineItem item = InlineItem::textRun(text);
        item.sourceRange = adapterOptions.sourceRange;
        ShapedTextRun fallbackRun = adapterResult.usedFallback
            ? adapterResult.shapedRun : FallbackTextShaper().shape(item, shaperOptions);
        result = build(std::move(adapterResult), std::move(fallbackRun), true);
    } else {
        result = build(std::move(adapterResult));
    }
    // Preserve the success marker consumed by paragraph validation and native adapters.
    result.adapterResult.productionTransactionCommitted = result.readyForProduction();
    return result;
}

}
