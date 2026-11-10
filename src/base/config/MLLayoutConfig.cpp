//
//  MLLayoutConfig.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/6/16.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MLLayoutConfig.h"
#include <memory>
#include "Insets.h"
#include "FactoryProvider.h"
#include "LayoutEnvironment.h"

#include <algorithm>
#include <cmath>

namespace md {

namespace {

double normalizedMetric(double value) {
    return std::isfinite(value) ? std::max(0.0, std::min(32768.0, value)) : 0.0;
}

}

MLLayoutConfig& MLLayoutConfig::Instance() {
    static MLLayoutConfig config;
    return config;
}

MLLayoutConfig::MLLayoutConfig() {
    std::shared_ptr<GraphicsFactory> gf = FactoryProvider::getInstance()->getGraphicsFactory();
    
    // table
    setTableBorderWidth(1.0);
    setTableCellInsets(std::make_shared<Insets>(5, 8, 5, 8));
    setTableBorderColor(gf->createColor(223, 226, 229));
    

    // quote
    setQuoteLeftRuleWidth(4.f);
    setQuoteContentInsets(std::make_shared<Insets>(4, 8, 4, 0.f));
    setQuoteLeftRuleBackgroundColor(gf->createColor(223, 226, 229));
    setQuoteForegroundColor(gf->createColor(153, 153, 153));
    
    // code
    setCodeContentInsets(std::make_shared<Insets>(0.f, 0.f, 0.f, 0.f));
    setCodeBackgroundColor(gf->createColor(223, 226, 229));
    setShowsCodeBlockLineNumbers(true);
    
    // list
    setListLeftPadding(0.f);

    // inline styles
    setLinkForegroundColor(gf->createColor(63, 92, 212));
    setUnderlineColor(gf->createColor(0, 0, 0));
    setUnderlineBorderWidth(1.f);
    setUnderlineBottomPaddingFactor(1.f);
    setStrikeThroughColor(gf->createColor(0, 0, 0));
    setStrikeThroughBorderWidth(1.f);
}

std::shared_ptr<Insets> MLLayoutConfig::copyInsets(const std::shared_ptr<Insets>& insets) {
    return insets ? std::make_shared<Insets>(normalizedMetric(insets->top), normalizedMetric(insets->left), normalizedMetric(insets->bottom),
            normalizedMetric(insets->right))
        : std::shared_ptr<Insets>();
}

double MLLayoutConfig::getTableBorderWidth() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mTableBorderWidth;
}

std::shared_ptr<Color> MLLayoutConfig::getTableBorderColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mTableBorderColor;
}

std::shared_ptr<Insets> MLLayoutConfig::getTableCellInsets() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return copyInsets(mTableCellInsets);
}

double MLLayoutConfig::getQuoteLeftRuleWidth() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mQuoteLeftRuleWidth;
}

std::shared_ptr<Color> MLLayoutConfig::getQuoteLeftRuleBackgroundColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mQuoteLeftRuleBackgroundColor;
}

std::shared_ptr<Insets> MLLayoutConfig::getQuoteContentInsets() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return copyInsets(mQuoteContentInsets);
}

std::shared_ptr<Color> MLLayoutConfig::getQuoteForegroundColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mQuoteForegroundColor;
}


std::shared_ptr<Color> MLLayoutConfig::getCodeBackgroundColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mCodeBackgroundColor;
}

std::shared_ptr<Insets> MLLayoutConfig::getCodeContentInsets() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return copyInsets(mCodeContentInsets);
}

bool MLLayoutConfig::getShowsCodeBlockLineNumbers() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mShowsCodeBlockLineNumbers;
}

double MLLayoutConfig::getListLeftPadding() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mListLeftPadding;
}

double MLLayoutConfig::getStrikeThroughBorderWidth() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mStrikeThroughBorderWidth;
}

std::shared_ptr<Color> MLLayoutConfig::getStrikeThroughColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mStrikeThroughColor;
}

double MLLayoutConfig::getUnderlineBorderWidth() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mUnderlineBorderWidth;
}

double MLLayoutConfig::getUnderlineBottomPaddingFactor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mUnderlineBottomPaddingFactor;
}

std::shared_ptr<Color> MLLayoutConfig::getUnderlineColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mUnderlineColor;
}

std::shared_ptr<Color> MLLayoutConfig::getLinkForegroundColor() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mLinkForegroundColor;
}

MarkdownLayoutStyle MLLayoutConfig::snapshot() const {
    std::lock_guard<std::mutex> lock(mMutex);
    MarkdownLayoutStyle style;
    style.tableBorderWidth = mTableBorderWidth;
    style.tableBorderColor = mTableBorderColor;
    if (mTableCellInsets) {
        style.tableCellInsets = {mTableCellInsets->top, mTableCellInsets->left, mTableCellInsets->bottom, mTableCellInsets->right};
    }
    style.quoteRuleWidth = mQuoteLeftRuleWidth;
    style.quoteRuleColor = mQuoteLeftRuleBackgroundColor;
    style.quoteForegroundColor = mQuoteForegroundColor;
    if (mQuoteContentInsets) {
        style.quoteContentInsets = {mQuoteContentInsets->top, mQuoteContentInsets->left, mQuoteContentInsets->bottom, mQuoteContentInsets->right};
    }
    style.codeBackgroundColor = mCodeBackgroundColor;
    if (mCodeContentInsets) {
        style.codeContentInsets = {mCodeContentInsets->top, mCodeContentInsets->left, mCodeContentInsets->bottom, mCodeContentInsets->right};
    }
    style.showsCodeBlockLineNumbers = mShowsCodeBlockLineNumbers;
    style.listLeftPadding = mListLeftPadding;
    style.linkForegroundColor = mLinkForegroundColor;
    style.underlineWidth = mUnderlineBorderWidth;
    style.underlineBottomPaddingFactor = mUnderlineBottomPaddingFactor;
    style.underlineColor = mUnderlineColor;
    style.strikeThroughWidth = mStrikeThroughBorderWidth;
    style.strikeThroughColor = mStrikeThroughColor;
    return style;
}

void MLLayoutConfig::setTableBorderWidth(double width) {
    std::lock_guard<std::mutex> lock(mMutex);
    mTableBorderWidth = normalizedMetric(width);
}

void MLLayoutConfig::setTableBorderColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mTableBorderColor = color;
}

void MLLayoutConfig::setTableCellInsets(const std::shared_ptr<Insets>& insets) {
    std::lock_guard<std::mutex> lock(mMutex);
    mTableCellInsets = copyInsets(insets);
}

void MLLayoutConfig::setQuoteLeftRuleWidth(double width) {
    std::lock_guard<std::mutex> lock(mMutex);
    mQuoteLeftRuleWidth = normalizedMetric(width);
}

void MLLayoutConfig::setQuoteLeftRuleBackgroundColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mQuoteLeftRuleBackgroundColor = color;
}

void MLLayoutConfig::setQuoteContentInsets(const std::shared_ptr<Insets>& insets) {
    std::lock_guard<std::mutex> lock(mMutex);
    mQuoteContentInsets = copyInsets(insets);
}

void MLLayoutConfig::setQuoteForegroundColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mQuoteForegroundColor = color;
}

void MLLayoutConfig::setCodeBackgroundColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mCodeBackgroundColor = color;
}

void MLLayoutConfig::setCodeContentInsets(const std::shared_ptr<Insets>& insets) {
    std::lock_guard<std::mutex> lock(mMutex);
    mCodeContentInsets = copyInsets(insets);
}

void MLLayoutConfig::setShowsCodeBlockLineNumbers(bool showsLineNumbers) {
    std::lock_guard<std::mutex> lock(mMutex);
    mShowsCodeBlockLineNumbers = showsLineNumbers;
}

void MLLayoutConfig::setListLeftPadding(double padding) {
    std::lock_guard<std::mutex> lock(mMutex);
    mListLeftPadding = normalizedMetric(padding);
}

void MLLayoutConfig::setStrikeThroughBorderWidth(double width) {
    std::lock_guard<std::mutex> lock(mMutex);
    mStrikeThroughBorderWidth = normalizedMetric(width);
}

void MLLayoutConfig::setStrikeThroughColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mStrikeThroughColor = color;
}

void MLLayoutConfig::setUnderlineBorderWidth(double width) {
    std::lock_guard<std::mutex> lock(mMutex);
    mUnderlineBorderWidth = normalizedMetric(width);
}

void MLLayoutConfig::setUnderlineBottomPaddingFactor(double paddingFactor) {
    std::lock_guard<std::mutex> lock(mMutex);
    mUnderlineBottomPaddingFactor = normalizedMetric(paddingFactor);
}

void MLLayoutConfig::setUnderlineColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mUnderlineColor = color;
}

void MLLayoutConfig::setLinkForegroundColor(const std::shared_ptr<Color>& color) {
    std::lock_guard<std::mutex> lock(mMutex);
    mLinkForegroundColor = color;
}

} // namespace md
