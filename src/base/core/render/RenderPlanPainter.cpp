//
//  RenderPlanPainter.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "RenderPlanPainter.h"

#include "FactoryProvider.h"
#include "Font.h"
#include "FontFactory.h"
#include "Color.h"
#include "Graphics2D.h"
#include "GraphicsFactory.h"
#include "View.h"
#include "CustomElementView.h"
#include "CodeTextLayout.h"
#include "InlineItem.h"
#include "UnicodePositionMap.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace md {
namespace {

constexpr uint32_t kCodeBackground = 0xffe5e7eb;
constexpr uint32_t kCodeRuleColor = 0xffd1d5db;
constexpr uint32_t kTableBackground = 0xffffffff;
constexpr uint32_t kTableBorder = 0xffd0d7de;

} // namespace

RenderPlanPainter::RenderPlanPainter(const RenderPlan& plan, Graphics2D& graphics, double originX, double originY, const FrameRect* clip, PaintMode mode)
: plan_(plan), graphics_(&graphics), originX_(originX), originY_(originY), clip_(clip ? *clip : FrameRect{}), hasClip_(clip != nullptr), mode_(mode) {
    if (!hasClip_ && graphics.clipBounds(clip_)) {
        clip_.x -= originX_;
        clip_.y -= originY_;
        hasClip_ = true;
    }
}

std::shared_ptr<Color> RenderPlanPainter::colorForRGBA(uint32_t rgba) const {
    return FactoryProvider::getInstance()->getGraphicsFactory()->createColor(static_cast<int>(rgba), true);
}

std::shared_ptr<Color> RenderPlanPainter::foregroundColorFor(const FrameRenderPayload& payload) const {
    if (payload.foregroundColor) return payload.foregroundColor;
    return payload.hasForegroundColor ? colorForRGBA(payload.foregroundRGBA) : nullptr;
}

std::shared_ptr<Color> RenderPlanPainter::backgroundColorFor(const FrameRenderPayload& payload) const {
    if (payload.backgroundColor) return payload.backgroundColor;
    return payload.hasBackgroundColor ? colorForRGBA(payload.backgroundRGBA) : nullptr;
}

bool RenderPlanPainter::isCodeText(const FrameRenderPayload& payload) {
    return isCodeSemantic(payload.semantic);
}

RenderPlanTextPaint RenderPlanPainter::resolveTextPaint( const FrameRenderCommand& command) const {
    const FrameRenderPayload& payload = command.payload;
    const bool code = isCodeText(payload);
    const bool inlineCode = payload.semantic == RenderSemantic::InlineCode;

    RenderPlanTextPaint paint;
    paint.text = code ? CodeTextLayout::expandTabs(payload.textData().text) : payload.textData().text;
    paint.rect = payload.rect;
    paint.visibleRect = payload.visibleRect;
    paint.baseline = payload.baseline;
    paint.fontName = payload.textData().fontName.empty() ? ((code && !inlineCode) ? "monospace" : plan_.fontName) : payload.textData().fontName;
    if (paint.fontName.empty()) paint.fontName = "Serif";
    paint.fontSize = std::max(1, static_cast<int>(std::lround(payload.textData().fontSize > 0.0 ? payload.textData().fontSize : plan_.fontSize)));
    paint.fontStyle = (code && !inlineCode) ? Font::PLAIN : (payload.textData().fontStyle != 0 ? payload.textData().fontStyle : Font::PLAIN);
    paint.clipped = payload.clippedByViewport;
    paint.leadingPadding = inlineCode && (!payload.inlineCodePaddingResolved || payload.inlineCodeLeadingPadding) ? kInlineCodeHorizontalPadding : 0.0;

    if (payload.textData().textRuns.empty()) return paint;

    const UnicodePositionMap positionMap = UnicodePositionMap::build(paint.text);
    paint.spans.reserve(payload.textData().textRuns.size());
    for (const FrameRenderTextRun& run : payload.textData().textRuns) {
        const size_t sourceStart = std::min(run.startByte, payload.textData().text.size());
        const size_t sourceEnd = std::min(run.endByte, payload.textData().text.size());
        if (sourceEnd <= sourceStart) continue;
        const size_t renderedStart = code ? CodeTextLayout::expandTabs(payload.textData().text.substr(0, sourceStart)).size() : sourceStart;
        const size_t renderedEnd = code ? CodeTextLayout::expandTabs(payload.textData().text.substr(0, sourceEnd)).size() : sourceEnd;
        const PlatformTextRange range = positionMap.platformRangeForUtf8({static_cast<int>(renderedStart), static_cast<int>(renderedEnd)});
        if (!range.exact) continue;
        TextSpan span;
        span.startUtf16 = range.iosUtf16Start;
        span.endUtf16 = range.iosUtf16End;
        span.foregroundRGBA = run.foregroundRGBA;
        span.hasForegroundColor = run.hasForegroundColor;
        paint.spans.push_back(span);
    }
    return paint;
}

GlyphRunPaintRequest RenderPlanPainter::resolveGlyphPaint(const FrameRenderPayload& payload) const {
    GlyphRunPaintRequest request;
    request.run = payload.retainedGlyphRun;
    request.participatesInTextFade = !payload.independentSourceRegion && payload.semantic != RenderSemantic::CodeLineNumber &&
        payload.semantic != RenderSemantic::ListMarker;
    request.stableFontId = payload.textData().stableFontId;
    request.fontGeneration = payload.textData().fontGeneration;
    request.providerRolloverGeneration = payload.textData().providerRolloverGeneration;
    request.providerRolloverSequence = payload.textData().providerRolloverSequence;
    request.containsColorGlyphs = payload.textData().containsColorGlyphs;
    request.originX = originX_ + payload.glyphOffsetX;
    request.originY = originY_ + payload.glyphOffsetY;
    return request;
}

void RenderPlanPainter::fillRect(const FrameRect& rect) {
    if (!graphics_ || rect.width <= 0.0 || rect.height <= 0.0) return;
    graphics_->fillRect(originX_ + rect.x, originY_ + rect.y, rect.width, rect.height);
}

void RenderPlanPainter::fillInlineCodeBackground(const FrameRect& rect) {
    if (!graphics_ || rect.width <= 0.0 || rect.height <= 0.0) return;
    graphics_->fillRoundedRect(originX_ + rect.x, originY_ + rect.y, rect.width, rect.height, 3.0, 3.0);
}

bool RenderPlanPainter::paintText(const FrameRenderCommand& command) {
    if (!command.payload.hasTextPayload()) return false;
    if (mode_ == PaintMode::Validate) return true;
    const std::shared_ptr<Color> previousColor = graphics_ ? graphics_->getColor() : nullptr;
    const std::shared_ptr<Font> previousFont = graphics_ ? graphics_->getFont() : nullptr;
    const std::shared_ptr<Color> foreground = foregroundColorFor(command.payload);
    const std::shared_ptr<Color> explicitBackground = backgroundColorFor(command.payload);
    const bool inlineCode = command.payload.semantic == RenderSemantic::InlineCode;
    RenderPlanTextPaint textPaint = resolveTextPaint(command);

    if (graphics_) {
        const std::shared_ptr<Color> background = inlineCode && command.payload.inlineCodePaddingResolved
            ? nullptr
            : (explicitBackground ? explicitBackground : (inlineCode ? colorForRGBA(kCodeBackground) : nullptr));
        if (background) {
            graphics_->setColor(background);
            if (inlineCode) {
                fillInlineCodeBackground(command.payload.rect);
            } else {
                fillRect(command.payload.rect);
            }
        }
        graphics_->setFont(FactoryProvider::getInstance()->getFontFactory()->createFont(textPaint.fontName, textPaint.fontStyle, textPaint.fontSize));
        graphics_->setColor(foreground ? foreground : (previousColor ? previousColor : colorForRGBA(0xff000000)));
    }

    GraphicsTextPaint paint;
    paint.text = std::move(textPaint.text);
    paint.x = originX_ + textPaint.rect.x + textPaint.leadingPadding;
    paint.baseline = originY_ + textPaint.baseline;
    paint.clipped = textPaint.clipped;
    paint.clipX = originX_ + textPaint.visibleRect.x;
    paint.clipY = originY_ + textPaint.visibleRect.y;
    paint.clipWidth = textPaint.visibleRect.width;
    paint.clipHeight = textPaint.visibleRect.height;
    paint.spans = std::move(textPaint.spans);
    const bool painted = graphics_->draw(paint);
    if (graphics_) {
        if (previousColor) graphics_->setColor(previousColor);
        if (previousFont) graphics_->setFont(previousFont);
    }
    return painted;
}

void RenderPlanPainter::paintRule(const FrameRenderCommand& command) {
    if (mode_ == PaintMode::Validate) return;
    const std::shared_ptr<Color> previousColor = graphics_->getColor();
    std::shared_ptr<Color> color;
    if (command.payload.tableBorderRGBA != 0) {
        color = colorForRGBA(command.payload.tableBorderRGBA);
    } else {
        color = foregroundColorFor(command.payload);
    }
    if (!color && command.frameType == FrameTypeCode) color = colorForRGBA(kCodeRuleColor);
    if (color) graphics_->setColor(color);
    fillRect(command.payload.visibleRect);
    if (previousColor) graphics_->setColor(previousColor);
}

void RenderPlanPainter::paintContainer(const FrameRenderCommand& command) {
    if (mode_ == PaintMode::Validate) return;
    std::shared_ptr<Color> background = backgroundColorFor(command.payload);
    const bool inlineCodeBackground = command.payload.semantic == RenderSemantic::InlineCodeBackground;
    if (!background && (command.frameType == FrameTypeCode || inlineCodeBackground)) {
        background = colorForRGBA(kCodeBackground);
    }
    if (!background) return;
    const std::shared_ptr<Color> previousColor = graphics_->getColor();
    graphics_->setColor(background);
    if (inlineCodeBackground) {
        fillInlineCodeBackground(command.payload.visibleRect);
    } else {
        fillRect(command.payload.visibleRect);
    }
    if (previousColor) graphics_->setColor(previousColor);
}

bool RenderPlanPainter::paintTableCell(const FrameRenderCommand& command) {
    const FrameRect& rect = command.payload.visibleRect;
    if (!command.payload.hasTablePaintPayload || rect.width <= 0.0 || rect.height <= 0.0) {
        return false;
    }
    if (mode_ == PaintMode::Validate) return true;

    const std::shared_ptr<Color> previousColor = graphics_->getColor();
    const std::shared_ptr<Color> background = backgroundColorFor(command.payload);
    graphics_->setColor(background ? background : colorForRGBA(
        command.payload.tableBackgroundRGBA != 0
            ? command.payload.tableBackgroundRGBA : kTableBackground));
    fillRect(rect);

    graphics_->setColor(command.payload.tableBorderColor ? command.payload.tableBorderColor
        : colorForRGBA(command.payload.tableBorderRGBA != 0 ? command.payload.tableBorderRGBA : kTableBorder));
    const double border = std::max(0.0, command.payload.borderWidth);
    if (border > 0.0) {
        const double x = originX_ + rect.x;
        const double y = originY_ + rect.y;
        const double horizontalBorder = std::min(border, rect.height);
        const double verticalBorder = std::min(border, rect.width);
        graphics_->fillRect(x, y, rect.width, horizontalBorder);
        graphics_->fillRect(x, y + rect.height - horizontalBorder, rect.width, horizontalBorder);
        graphics_->fillRect(x, y, verticalBorder, rect.height);
        graphics_->fillRect(x + rect.width - verticalBorder, y, verticalBorder, rect.height);
    }
    if (previousColor) graphics_->setColor(previousColor);
    return true;
}

void RenderPlanPainter::paintCommand(const FrameRenderCommand& command) {
    switch (command.type) {
        case FrameRenderCommandType::DrawText: {
            if (!command.payload.hasTextPayload()) break;
            if (!command.payload.hasRetainedGlyphPayload()) {
                if (command.payload.retainedGlyphRun) {
                    ++result_.retainedGlyphFailures;
                    ++result_.skippedCommands;
                    result_.publishable = false;
                    if (result_.publicationOutcome != TextPublicationOutcome::Retry) result_.publicationOutcome = TextPublicationOutcome::Discarded;
                    result_.stableLineFailureReason = "invalid-retained-glyph-payload";
                    break;
                }
                if (paintText(command)) {
                    ++result_.directTextCommands;
                } else {
                    ++result_.skippedCommands;
                    result_.publishable = false;
                    result_.usedFallback = true;
                    result_.publicationOutcome = TextPublicationOutcome::Fallback;
                }
                break;
            }

            std::shared_ptr<Color> previousColor;
            if (mode_ == PaintMode::Draw) {
                previousColor = graphics_->getColor();
                const auto foreground = foregroundColorFor(command.payload);
                if (foreground) graphics_->setColor(foreground);
            }
            const GlyphPaintResult glyph = graphics_->drawGlyphRun(resolveGlyphPaint(command.payload), mode_);
            if (mode_ == PaintMode::Draw && previousColor) graphics_->setColor(previousColor);

            if (glyph.status == GlyphPaintStatus::Painted) {
                if (glyph.usedGlyphPath) ++result_.directGlyphPathCommands;
                else ++result_.directGlyphCommands;
                break;
            }
            if (glyph.providerReceiptMismatch) ++result_.providerReceiptMismatches;
            if (glyph.glyphPathRequired) ++result_.glyphPathRequiredCommands;
            if (glyph.glyphPathFailed) ++result_.glyphPathFailures;
            if (glyph.status == GlyphPaintStatus::Retry) {
                if (glyph.retainedGlyphFailure) ++result_.retainedGlyphFailures;
                ++result_.skippedCommands;
                result_.publishable = false;
                result_.publicationOutcome = TextPublicationOutcome::Retry;
                break;
            }
            // Retained geometry cannot be repainted by reshaping the source text.
            ++result_.retainedGlyphFailures;
            ++result_.skippedCommands;
            result_.publishable = false;
            if (result_.publicationOutcome != TextPublicationOutcome::Retry) result_.publicationOutcome = TextPublicationOutcome::Discarded;
            if (result_.stableLineFailureReason.empty()) result_.stableLineFailureReason = "retained-glyph-paint-failed";
            break;
        }
        case FrameRenderCommandType::DrawRule:
            paintRule(command);
            ++result_.directRuleCommands;
            break;
        case FrameRenderCommandType::DrawContainer:
            paintContainer(command);
            ++result_.directContainerCommands;
            break;
        case FrameRenderCommandType::DrawTableCell:
            if (paintTableCell(command)) {
                ++result_.directTableCellCommands;
            } else {
                ++result_.tablePaintFailures;
                ++result_.skippedCommands;
                result_.usedFallback = true;
            }
            break;
        case FrameRenderCommandType::DrawCustomView:
            if (!command.payload.platformView) {
                ++result_.skippedCommands;
                break;
            }
            if (mode_ == PaintMode::Draw) {
                const auto& rect = command.payload.rect;
                const auto element = std::dynamic_pointer_cast<CustomElementView>(command.payload.platformView);
                if (element && element->prepared() && element->prepared()->presentation == CustomElementPresentation::Drawable) {
                    const auto previousColor = graphics_->getColor();
                    const auto previousFont = graphics_->getFont();
                    bool painted = false;
                    try {
                        painted = element->prepared()->drawable->paint(*graphics_, originX_ + rect.x, originY_ + rect.y, rect.width, rect.height);
                    } catch (const std::exception&) {
                        painted = false;
                    }
                    if (previousColor) graphics_->setColor(previousColor);
                    if (previousFont) graphics_->setFont(previousFont);
                    if (!painted) {
                        result_.publishable = false;
                        result_.usedFallback = true;
                        ++result_.skippedCommands;
                        break;
                    }
                    ++result_.directCustomViewCommands;
                    break;
                }
                bool mounted = false;
                try {
                    double depth = command.payload.platformView->getDepth();
                    if (command.payload.baseline > rect.y && command.payload.baseline <= rect.y + rect.height)
                        depth = rect.height - (command.payload.baseline - rect.y);
                    depth = std::max(0.0, std::min(rect.height, depth));
                    command.payload.platformView->setSize(rect.width, rect.height - depth, depth);
                    command.payload.platformView->setX(originX_ + rect.x);
                    command.payload.platformView->setY(originY_ + rect.y);
                    mounted = graphics_->draw(element ? element->hostedView() : command.payload.platformView);
                } catch (const std::exception&) { mounted = false; }
                if (!mounted) {
                    result_.publishable = false;
                    result_.usedFallback = true;
                    result_.stableLineFailureReason = "custom-element-view-mount-failed";
                    ++result_.skippedCommands;
                    break;
                }
            }
            ++result_.directCustomViewCommands;
            break;
        case FrameRenderCommandType::DrawTable:
            break;
        case FrameRenderCommandType::Skip:
            ++result_.skippedCommands;
            break;
    }
}

RenderPlanPaintResult RenderPlanPainter::paint() {
    result_ = {};
    result_.mode = mode_;
    result_.totalCommands = plan_.commands.size();
    const RenderPlanValidationResult validation = plan_.validationForPaint();
    result_.usedFallback = validation.status == RenderPlanValidationStatus::FallbackRequired || plan_.publicationOutcome == TextPublicationOutcome::Fallback;
    result_.publicationOutcome = plan_.publicationOutcome;
    result_.stableLineReady = validation.ready();
    result_.stableLineFailureReason = validation.machineReason;
    if (!validation.ready()) {
        result_.publishable = false;
        if (validation.status == RenderPlanValidationStatus::FallbackRequired) result_.publicationOutcome = TextPublicationOutcome::Fallback;
        else if (result_.publicationOutcome == TextPublicationOutcome::Committed) result_.publicationOutcome = TextPublicationOutcome::Discarded;
        return result_;
    }

    if (hasClip_) {
        const size_t visible = plan_.visitVisibleCommands(clip_, [this](const FrameRenderCommand& command) { paintCommand(command); });
        result_.culledCommands = plan_.commands.size() - visible;
    } else {
        for (size_t i = 0; i < plan_.commands.size(); ++i) paintCommand(plan_.commands.publishedAt(i));
    }
    return result_;
}

} // namespace md
