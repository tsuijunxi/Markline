//
//  HarfBuzzGlyphRunProduction.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzGlyphRunProduction.h"

#include <algorithm>
#include <cmath>
#include <sstream>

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

HarfBuzzGlyphRunIssue HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind kind, IssueSeverity severity, const std::string& message,
                                                    SourceRange sourceRange) {
    HarfBuzzGlyphRunIssue issue;
    issue.kind = kind;
    issue.severity = severity;
    issue.message = message;
    issue.sourceRange = sourceRange;
    return issue;
}

static bool clusterRangeValid(const ShapedTextRun& run, const TextCluster& cluster) {
    return cluster.textStart <= cluster.textEnd
        && cluster.textEnd <= run.text.size()
        && cluster.glyphStart <= cluster.glyphEnd
        && cluster.glyphEnd <= run.glyphs.size();
}

HarfBuzzGlyphRunProductionContract HarfBuzzGlyphRunProductionContract::build(const HarfBuzzAdapterResult& adapterResult, const ShapedTextRun& fallbackRun,
    bool hasFallbackRun) {
    HarfBuzzGlyphRunProductionContract contract;
    contract.adapterResult = adapterResult;
    contract.fallbackRun = fallbackRun;
    contract.hasFallbackRun = hasFallbackRun;

    const ShapedTextRun& run = adapterResult.shapedRun;
    if (!adapterResult.usedRealShaper) {
        contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::RealShaperUnavailable, IssueSeverity::Blocking,
                                                            adapterResult.diagnostic.empty() ? "real HarfBuzz shaper did not produce this run" : adapterResult.diagnostic));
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
        if (adapterResult.request.sourceRange.isValid() && !cluster.sourceRange.isValid()) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingSourceRange, IssueSeverity::Warning,
                                                                "cluster is missing source range copied from shaping request"));
        }
    }

    for (const auto& glyph : run.glyphs) {
        if (glyph.xAdvance == 0.0 && glyph.yAdvance == 0.0 && glyph.glyphId != 0) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::ZeroAdvance, IssueSeverity::Warning,
                                                                "glyph has zero advance; verify mark/ligature positioning", glyph.sourceRange));
        }
        if (adapterResult.request.sourceRange.isValid() && !glyph.sourceRange.isValid()) {
            contract.issues.push_back(HarfBuzzGlyphRunIssue::create(HarfBuzzGlyphRunIssueKind::MissingSourceRange, IssueSeverity::Warning,
                                                                "glyph is missing source range copied from shaping request"));
        }
    }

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

bool HarfBuzzShapingTransactionResult::readyToPublish() const {
    return state == HarfBuzzShapingTransactionState::Committed && published && contract.readyForProduction();
}

HarfBuzzShapingTransactionResult HarfBuzzShapingTransactionResult::execute(const std::string& text, const TextShaperOptions& shaperOptions,
    const HarfBuzzFontRequest& fontRequest, const HarfBuzzFontProvider& fontProvider,
    const HarfBuzzAdapterOptions& adapterOptions, bool collectFallbackDiff) {
    HarfBuzzShapingTransactionResult transaction;
    transaction.state = HarfBuzzShapingTransactionState::Pending;
    HarfBuzzAdapterResult adapterResult = HarfBuzzShaperAdapter::shape(text, shaperOptions, fontRequest, fontProvider, adapterOptions);
    if (collectFallbackDiff) {
        InlineItem item = InlineItem::textRun(text);
        item.sourceRange = adapterOptions.sourceRange;
        const ShapedTextRun fallbackRun = adapterResult.usedFallback
            ? adapterResult.shapedRun : FallbackTextShaper().shape(item, shaperOptions);
        transaction.contract = HarfBuzzGlyphRunProductionContract::build(adapterResult, fallbackRun, true);
    } else {
        transaction.contract = HarfBuzzGlyphRunProductionContract::build(adapterResult);
    }
    transaction.state = HarfBuzzShapingTransactionState::Prepared;
    if (transaction.contract.readyForProduction()) {
        transaction.published = true;
        transaction.state = HarfBuzzShapingTransactionState::Committed;
        transaction.contract.adapterResult.productionTransactionCommitted = true;
    } else {
        transaction.state = HarfBuzzShapingTransactionState::Aborted;
    }
    return transaction;
}

}
