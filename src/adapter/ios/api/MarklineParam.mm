//
//  MarklineParam.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineParam.h"
#import "MarklineConfig.h"
#include <cmath>


static id<ImageDownloaderDelegate> _imageDownloaderDelegate = nil;

namespace {
CGFloat normalizedMetric(CGFloat value, CGFloat fallback, CGFloat minimum, CGFloat maximum) {
    if (!std::isfinite(static_cast<double>(value))) return fallback;
    return MIN(MAX(value, minimum), maximum);
}
}

@interface MarklineParam ()
@property (nonatomic, assign) NSInteger presentationSourceEnd;
/// Internal geometry diagnostics can inspect construction nodes before release.
@property (nonatomic, assign) BOOL retainsLayoutForInspection;
@end

@implementation MarklineParam

- (instancetype)init {
    if (self = [super init]) {
        self.content = @"";
        self.maxWidth = 1.f;
        self.fontName = @"System";
        self.fontSize = 16.f;
        self.fontStyle = MarklineFontStyleRegular;
        self.lineSpace = 0.35f;
        self.align = MarklineAlignNatural;
        self.foregroundColor = [UIColor blackColor];
        self.backgroundColor = [UIColor whiteColor];
        self.allowedCustomHTMLTags = @[];
        self.customElements = @[];
        self.presentationSourceEnd = -1;
    }
    return self;
}

- (void)setMaxWidth:(CGFloat)maxWidth {
    _maxWidth = normalizedMetric(maxWidth, 1.f, 1.f, 32768.f);
}

- (void)setContent:(NSString *)content {
    _content = [content copy];
    _presentationSourceEnd = -1;
}

- (void)setFontSize:(CGFloat)fontSize {
    _fontSize = normalizedMetric(fontSize, 16.f, 1.f, 512.f);
}

- (void)setLineSpace:(CGFloat)lineSpace {
    _lineSpace = normalizedMetric(lineSpace, 0.35f, 0.f, 10.f);
}

- (id)copyWithZone:(NSZone *)zone {
    MarklineParam *copy = [[[self class] allocWithZone:zone] init];
    copy.content = self.content;
    copy.enableMath = self.enableMath;
    copy.layoutStyle = self.layoutStyle;
    copy.maxWidth = self.maxWidth;
    copy.fontName = self.fontName;
    copy.fontSize = self.fontSize;
    copy.fontStyle = self.fontStyle;
    copy.lineSpace = self.lineSpace;
    copy.align = self.align;
    copy.foregroundColor = self.foregroundColor;
    copy.backgroundColor = self.backgroundColor;
    copy.customElements = self.customElements;
    copy.allowedCustomHTMLTags = self.allowedCustomHTMLTags;
    copy.enableSemanticContentRightToLeft = self.enableSemanticContentRightToLeft;
    copy.presentationSourceEnd = self.presentationSourceEnd;
    copy.retainsLayoutForInspection = self.retainsLayoutForInspection;
    return copy;
}


+ (void)setImageDownloaderDelegate:(id<ImageDownloaderDelegate>)imageDownloaderDelegate {
    @synchronized (MarklineParam.class) { _imageDownloaderDelegate = imageDownloaderDelegate; }
}

+ (id<ImageDownloaderDelegate>)imageDownloaderDelegate {
    @synchronized (MarklineParam.class) { return _imageDownloaderDelegate; }
}

@end
