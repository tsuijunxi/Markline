//
//  InlineTextMeasurer.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  InlineTextMeasurer.h
//  Markline
//

#ifndef InlineTextMeasurer_h
#define InlineTextMeasurer_h

#include "InlineItem.h"
#include "LayoutEnvironment.h"
#include "TextPublicationOutcome.h"

#include <memory>
#include <string>
#include <stdexcept>

namespace md {

class Font;
class FontFactory;

class TextMeasurementError final : public std::runtime_error {
public:
    explicit TextMeasurementError(const std::string& reason) : std::runtime_error(reason) {}
};

struct InlineTextMeasurement {
    double width = 0.0;
    double ascent = 0.0;
    double descent = 0.0;

    TextPublicationOutcome outcome = TextPublicationOutcome::Committed;
    std::string failureReason;

    bool ready() const { return outcome == TextPublicationOutcome::Committed && failureReason.empty(); }
    void requireReady() const { if (!ready()) throw TextMeasurementError(failureReason); }
    bool hasVerticalMetrics() const { return ascent > 0.0 || descent > 0.0; }
};

class InlineTextMeasurer {
public:
    explicit InlineTextMeasurer(const LayoutEnvironment& environment);

    InlineTextMeasurement measure(const InlineItem& item) const;
    double measureWidth(const InlineItem& item) const;

private:
    std::shared_ptr<ParagraphLayoutRuntime> runtime;
    std::string fontName;
    int fontStyle;
    int fontSize;
    double lineHeight;
    std::shared_ptr<FontFactory> fontFactory;
    std::shared_ptr<Font> font;
    double scale;
};

}

#endif
