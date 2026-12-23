//
//  MarklineTypes.h
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Shared public scalar types for document and custom-content configuration.
#pragma once

#import <Foundation/Foundation.h>

/// Base font traits; bold and italic may be combined.
typedef NS_ENUM(NSInteger, MarklineFontStyle) {
    MarklineFontStyleRegular       = 0,
    MarklineFontStyleBold          = 1 << 1,
    MarklineFontStyleItalic        = 1 << 2,
    MarklineFontStyleBoldItalic    = MarklineFontStyleBold | MarklineFontStyleItalic
};

/// Paragraph alignment; natural follows base direction. Justified expansion is currently limited.
typedef NS_ENUM(NSInteger, MarklineAlign) {
    MarklineAlignNatural         = 0,
    MarklineAlignLeft            = 1,
    MarklineAlignRight           = 2,
    MarklineAlignCenter          = 3,
    MarklineAlignJustified       = 4
};
