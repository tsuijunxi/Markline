//
//  MLSampleTheme.h
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#import <UIKit/UIKit.h>
#import <Markline/Markline.h>

// Sample policy: resolve UIKit colors on the main thread before building off-thread.
static inline UIColor *MLSampleColor(uint32_t rgb) {
    return [UIColor colorWithRed:((rgb >> 16) & 255) / 255.0 green:((rgb >> 8) & 255) / 255.0 blue:(rgb & 255) / 255.0 alpha:1];
}

static inline UIColor *MLSampleBadgeForeground(void) {
    return [UIColor colorWithDynamicProvider:^UIColor *(UITraitCollection *traits) {
        return MLSampleColor(traits.userInterfaceStyle == UIUserInterfaceStyleDark ? 0x90e0bd : 0x14664f);
    }];
}

static inline UIColor *MLSampleBadgeBackground(void) {
    return [UIColor colorWithDynamicProvider:^UIColor *(UITraitCollection *traits) {
        return MLSampleColor(traits.userInterfaceStyle == UIUserInterfaceStyleDark ? 0x173c30 : 0xdef5eb);
    }];
}

static inline void MLSampleApplyTheme(MarklineParam *param, UITraitCollection *traits) {
    BOOL dark = traits.userInterfaceStyle == UIUserInterfaceStyleDark;
    param.foregroundColor = [UIColor.labelColor resolvedColorWithTraitCollection:traits];
    param.backgroundColor = [UIColor.systemBackgroundColor resolvedColorWithTraitCollection:traits];
    MarklineStyle *style = [param.layoutStyle ?: [MarklineConfig snapshot] copy];
    MarklineStyle *light = [MarklineStyle new];
    style.tableBackgroundColor = dark ? 0xff171a21 : light.tableBackgroundColor;
    style.tableHeaderBackgroundColor = dark ? 0xff252a34 : light.tableHeaderBackgroundColor;
    style.tableBorderColor = dark ? MLSampleColor(0x454b57) : light.tableBorderColor;
    style.quoteForegroundColor = dark ? MLSampleColor(0xb9c2d0) : light.quoteForegroundColor;
    style.quoteLeftRuleBackgroundColor = style.tableBorderColor;
    style.linkForegroundColor = dark ? MLSampleColor(0x8ab4f8) : light.linkForegroundColor;
    style.codeBackgroundColor = dark ? MLSampleColor(0x181b22) : light.codeBackgroundColor;
    style.codeLineNumberColor = dark ? 0xff9aa5b5 : light.codeLineNumberColor;
    style.codePlainColor = dark ? 0xffe5e7eb : light.codePlainColor;
    style.codeKeywordColor = dark ? 0xffc4a5ff : light.codeKeywordColor;
    style.codeStringColor = dark ? 0xff7ee0bf : light.codeStringColor;
    style.codeCommentColor = dark ? 0xffa1aab8 : light.codeCommentColor;
    style.codeNumberColor = dark ? 0xfff6bf79 : light.codeNumberColor;
    style.codeOperatorColor = dark ? 0xffd1d5db : light.codeOperatorColor;
    style.codeTypeColor = dark ? 0xff7dd3fc : light.codeTypeColor;
    style.codeFunctionColor = dark ? 0xfffda4af : light.codeFunctionColor;
    style.codePropertyColor = dark ? 0xff93c5fd : light.codePropertyColor;
    style.codePreprocessorColor = dark ? 0xfff0abfc : light.codePreprocessorColor;
    style.strikeThroughColor = param.foregroundColor;
    style.underlineColor = param.foregroundColor;
    param.layoutStyle = style;
}
