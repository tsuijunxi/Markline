//
//  MLLayoutConfig.h
//  Markline
//
//  Created by tsuijunxi on 2026/6/16.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MLLayoutConfig_h
#define MLLayoutConfig_h
#include <memory>
#include <mutex>

namespace md { class Color;}
namespace md { class Insets;}
namespace md {

struct MarkdownLayoutStyle;

class MLLayoutConfig {
public:
    
    static MLLayoutConfig& Instance();
    
    double getTableBorderWidth() const;
    
    std::shared_ptr<Color> getTableBorderColor() const;
    
    std::shared_ptr<Insets> getTableCellInsets() const;
    
    double getQuoteLeftRuleWidth() const;
    
    std::shared_ptr<Color> getQuoteLeftRuleBackgroundColor() const;
    
    std::shared_ptr<Insets> getQuoteContentInsets() const;
    
    std::shared_ptr<Color> getQuoteForegroundColor() const;
    
    std::shared_ptr<Color> getCodeBackgroundColor() const;
    
    std::shared_ptr<Insets> getCodeContentInsets() const;

    bool getShowsCodeBlockLineNumbers() const;
    
    double getListLeftPadding() const;

    double getStrikeThroughBorderWidth() const;
    std::shared_ptr<Color> getStrikeThroughColor() const;
    double getUnderlineBorderWidth() const;
    double getUnderlineBottomPaddingFactor() const;
    std::shared_ptr<Color> getUnderlineColor() const;
    std::shared_ptr<Color> getLinkForegroundColor() const;

    MarkdownLayoutStyle snapshot() const;
    
private:
    MLLayoutConfig();
    static std::shared_ptr<Insets> copyInsets(const std::shared_ptr<Insets>& insets);
    
public:
    
    void setTableBorderWidth(double width);
    
    void setTableBorderColor(const std::shared_ptr<Color>& color);
    
    void setTableCellInsets(const std::shared_ptr<Insets>& insets);
    
    void setQuoteLeftRuleWidth(double width);
    
    void setQuoteLeftRuleBackgroundColor(const std::shared_ptr<Color>& color);
    
    void setQuoteContentInsets(const std::shared_ptr<Insets>& insets);
    
    void setQuoteForegroundColor(const std::shared_ptr<Color>& color);
    
    void setCodeBackgroundColor(const std::shared_ptr<Color>& color);
    
    void setCodeContentInsets(const std::shared_ptr<Insets>& insets);

    void setShowsCodeBlockLineNumbers(bool showsLineNumbers);
    
    void setListLeftPadding(double padding);

    void setStrikeThroughBorderWidth(double width);
    void setStrikeThroughColor(const std::shared_ptr<Color>& color);
    void setUnderlineBorderWidth(double width);
    void setUnderlineBottomPaddingFactor(double paddingFactor);
    void setUnderlineColor(const std::shared_ptr<Color>& color);
    void setLinkForegroundColor(const std::shared_ptr<Color>& color);
    
private:
    mutable std::mutex mMutex;
    double mTableBorderWidth;
    std::shared_ptr<Color> mTableBorderColor;
    std::shared_ptr<Insets> mTableCellInsets;
    double mQuoteLeftRuleWidth;
    std::shared_ptr<Color> mQuoteLeftRuleBackgroundColor;
    std::shared_ptr<Insets> mQuoteContentInsets;
    std::shared_ptr<Color> mQuoteForegroundColor;
    std::shared_ptr<Color> mCodeBackgroundColor;
    std::shared_ptr<Insets> mCodeContentInsets;
    bool mShowsCodeBlockLineNumbers;
    double mListLeftPadding;
    double mStrikeThroughBorderWidth;
    std::shared_ptr<Color> mStrikeThroughColor;
    double mUnderlineBorderWidth;
    double mUnderlineBottomPaddingFactor;
    std::shared_ptr<Color> mUnderlineColor;
    std::shared_ptr<Color> mLinkForegroundColor;
};

}
#endif /* MLLayoutConfig_hpp */
