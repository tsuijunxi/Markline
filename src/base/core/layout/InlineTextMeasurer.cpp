//
//  InlineTextMeasurer.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  InlineTextMeasurer.cpp
//  Markline
//

#include "InlineTextMeasurer.h"

#include "FactoryProvider.h"
#include "ParagraphLayoutRuntime.h"
#include "Font.h"
#include "FontFactory.h"
#include "TextLayout.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {
namespace {

InlineTextMeasurement failedMeasurement(const std::string& reason, TextPublicationOutcome outcome = TextPublicationOutcome::Discarded) {
    InlineTextMeasurement result;
    result.failureReason = reason;
    result.outcome = outcome == TextPublicationOutcome::Committed ? TextPublicationOutcome::Discarded : outcome;
    return result;
}

}

InlineTextMeasurer::InlineTextMeasurer(const LayoutEnvironment& environment)
    : runtime(environment.paragraphLayoutRuntime), fontName(environment.fontName.empty() ? "Serif" : environment.fontName),
      fontStyle(environment.fontStyle), fontSize(std::max(1, static_cast<int>(std::lround(environment.fontSize)))),
      lineHeight(environment.lineHeight > 0.0 ? environment.lineHeight : fontSize * 18.0 / 14.0),
      scale(environment.scale <= 0.0 ? 1.0 : environment.scale) {
    // Standalone callers without a paragraph runtime keep the native fallback.
    if (!runtime) {
        fontFactory = FactoryProvider::getInstance()->getFontFactory();
        if (fontFactory) font = fontFactory->createFont(fontName, fontStyle, fontSize);
    }
}

double InlineTextMeasurer::measureWidth(const InlineItem& item) const {
    const auto result = measure(item);
    result.requireReady();
    return result.width;
}

InlineTextMeasurement InlineTextMeasurer::measure(const InlineItem& item) const {
    InlineTextMeasurement result;
    if (item.type != InlineItemType::TextRun) {
        result.width = item.width;
        if (!std::isfinite(result.width) || result.width < 0.0) return failedMeasurement("inline-measurement-invalid-width");
        return result;
    }
    if (item.text.empty()) return result;
    if (runtime) {
        ParagraphLayoutTransactionRequest request;
        request.transactionId = "inline-measurement";
        // Measurement has no document identity; only displayed text and style affect geometry.
        request.items.push_back(InlineItem::textRun(item.text, {0, static_cast<int>(item.text.size())}));
        request.items.front().style = item.style;
        request.fontFamily = fontName;
        request.fontStyle = fontStyle;
        request.fontSize = fontSize;
        request.lineHeight = lineHeight;
        request.maxWidth = 1.0;
        request.wrapLines = false;
        request.align = Align::Left;
        request.allowCacheReuse = true;
        request.cacheResult = true;
        const auto transaction = runtime->execute(std::move(request));
        // Do not silently switch font providers after an injected runtime fails.
        if (!transaction) return failedMeasurement("inline-measurement-runtime-unavailable");
        if (!transaction->ready()) {
            std::string reason = transaction->issues.empty() ? "inline-measurement-transaction-failed" : transaction->issues.front().message;
            for (const auto& result : transaction->textRuntimeResults) {
                for (const auto& issue : result.issues) reason += "; " + issue;
            }
            return failedMeasurement(reason, transaction->publicationOutcome);
        }
        result.width = transaction->paragraphFrame.width * scale;
        for (const auto& line : transaction->paragraphFrame.lines) {
            result.ascent = std::max(result.ascent, line.baseline * scale);
            result.descent = std::max(result.descent, (line.height - line.baseline) * scale);
        }
        if (!std::isfinite(result.width) || result.width < 0.0 || !std::isfinite(result.ascent) || !std::isfinite(result.descent)) {
            return failedMeasurement("inline-measurement-invalid-metrics");
        }
        return result;
    }
    if (!fontFactory || !font) return failedMeasurement("inline-measurement-font-unavailable");

    std::shared_ptr<TextLayout> textLayout = fontFactory->createTextLayout(item.text, font);
    if (!textLayout) return failedMeasurement("inline-measurement-text-layout-unavailable");

    result.width = textLayout->getAdvanceWidth() * scale;
    result.ascent = textLayout->getAscent() * scale;
    result.descent = textLayout->getDescent() * scale;
    if (!std::isfinite(result.width) || result.width < 0.0 || !std::isfinite(result.ascent) || result.ascent < 0.0 ||
        !std::isfinite(result.descent) || result.descent < 0.0) return failedMeasurement("inline-measurement-invalid-metrics");
    return result;
}

}
