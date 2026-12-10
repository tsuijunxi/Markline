//
//  MarklineParam.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineParam.h"
#import "MarklineConfig.h"
#import "MarklineEventAdapter.h"
#include <cmath>
#include <memory>
#include "RenderDocument.h"
#include "BlockContainerMountSpec.h"


@implementation MarklineCustomViewMeasureContext
- (instancetype)initWithMinimumSize:(CGSize)minimumSize maximumSize:(CGSize)maximumSize
                           fontName:(NSString *)fontName fontSize:(double)fontSize fontStyle:(MarklineFontStyle)fontStyle {
    if ((self = [super init])) {
        _minimumSize = minimumSize;
        _maximumSize = maximumSize;
        _fontName = [fontName copy];
        _fontSize = fontSize;
        _fontStyle = fontStyle;
    }
    return self;
}
@end

static id<ImageDownloaderDelegate> _imageDownloaderDelegate = nil;

namespace {
CGFloat normalizedMetric(CGFloat value, CGFloat fallback, CGFloat minimum, CGFloat maximum) {
    if (!std::isfinite(static_cast<double>(value))) return fallback;
    return MIN(MAX(value, minimum), maximum);
}
}

@interface MarklineDocument ()
@property std::shared_ptr<md::RenderDocument> document;
@property (nonatomic, copy, readwrite, nullable) MarklineParam *param;
@end

@interface MarklineCodeBlock ()
- (instancetype)initWithIdentifier:(NSString *)identifier language:(NSString *)language content:(NSString *)content;
@end

@implementation MarklineCodeBlock

- (instancetype)initWithIdentifier:(NSString *)identifier language:(NSString *)language content:(NSString *)content {
    if ((self = [super init])) {
        _identifier = [identifier copy];
        _language = [language copy];
        _content = [content copy];
    }
    return self;
}

@end

@interface MarklineHeading ()
- (instancetype)initWithHeading:(const md::DocumentHeading&)heading;
@end

@implementation MarklineHeading

- (instancetype)initWithHeading:(const md::DocumentHeading&)heading {
    if ((self = [super init])) {
        _identifier = [[NSString alloc] initWithBytes:heading.identifier.data() length:heading.identifier.size() encoding:NSUTF8StringEncoding] ?: @"";
        _title = [[NSString alloc] initWithBytes:heading.title.data() length:heading.title.size() encoding:NSUTF8StringEncoding] ?: @"";
        _level = heading.level;
        _rect = CGRectMake(heading.rect.x, heading.rect.y, heading.rect.width, heading.rect.height);
        _sourceStart = heading.sourceRange.start;
        _sourceEnd = heading.sourceRange.end;
    }
    return self;
}

@end

@interface MarklineSummary ()
- (instancetype)initWithSummary:(const md::TextSummary&)summary;
@end

@implementation MarklineSummary

- (instancetype)initWithSummary:(const md::TextSummary&)summary {
    if ((self = [super init])) {
        _text = [[NSString alloc] initWithBytes:summary.text.data() length:summary.text.size() encoding:NSUTF8StringEncoding] ?: @"";
        _contentHeight = summary.contentHeight;
        _lineCount = summary.lineCount;
        _truncated = summary.truncated;
    }
    return self;
}

@end

@implementation MarklineDocument
@synthesize param = _param;

- (MarklineParam *)param {
    return [_param copy];
}

- (CGFloat)width {
    if (!_document) return 0.f;
    return _document->getDocumentWidth();
}

- (CGFloat)height {
    if (!_document) return 0.f;
    return _document->getDocumentHeight();
}

- (NSString *)rawContent {
    if (!_document) return @"";
    const std::string text = _document->getRawContent();
    return [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding] ?: @"";
}

- (NSArray<MarklineCodeBlock *> *)codeBlocks {
    const auto blockContainers = _document ? _document->getBlockContainerRenderPlanSplit() : nullptr;
    NSMutableArray *blocks = [NSMutableArray array];
    const auto string = [](const std::string& value) { return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @""; };
    if (blockContainers) for (const auto& host : blockContainers->containers) {
        if (host.spec.kind != md::BlockContainerKind::CodeBlock) continue;
        [blocks addObject:[[MarklineCodeBlock alloc] initWithIdentifier:string(host.spec.identifier) language:string(host.spec.codeLanguage) content:string(host.spec.codeText)]];
    }
    return blocks;
}

- (NSArray<MarklineHeading *> *)headings {
    NSMutableArray *result = [NSMutableArray array];
    if (_document) for (const auto& heading : _document->getHeadings()) [result addObject:[[MarklineHeading alloc] initWithHeading:heading]];
    return result;
}

- (NSArray<MarklineSelectionSnapshot *> *)findText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit {
    NSMutableArray *result = [NSMutableArray array];
    if (!_document) return result;
    const std::string text(query.UTF8String ?: "", [query lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    for (const auto& match : _document->findText(text, caseSensitive, limit)) [result addObject:[MarklineEventAdapter selectionSnapshotFromCore:match]];
    return result;
}

- (MarklineSummary *)summaryWithLineLimit:(NSUInteger)lineLimit {
    return [[MarklineSummary alloc] initWithSummary:_document ? _document->summarize(lineLimit) : md::TextSummary()];
}

- (BOOL)preparePlayback {
    if (!_document) return NO;
    _document->playbackFrame(0);
    return YES;
}

@end


@implementation CustomViewParam
@end

@interface MarklineParam ()
@property (nonatomic, assign) NSInteger presentationSourceEnd;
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
    copy.layoutStyle = self.layoutStyle;
    copy.maxWidth = self.maxWidth;
    copy.fontName = self.fontName;
    copy.fontSize = self.fontSize;
    copy.fontStyle = self.fontStyle;
    copy.lineSpace = self.lineSpace;
    copy.align = self.align;
    copy.foregroundColor = self.foregroundColor;
    copy.backgroundColor = self.backgroundColor;
    copy.generatefunc = self.generatefunc;
    copy.allowedCustomHTMLTags = self.allowedCustomHTMLTags;
    copy.enableSemanticContentRightToLeft = self.enableSemanticContentRightToLeft;
    copy.presentationSourceEnd = self.presentationSourceEnd;
    return copy;
}


+ (void)setImageDownloaderDelegate:(id<ImageDownloaderDelegate>)imageDownloaderDelegate {
    @synchronized (MarklineParam.class) { _imageDownloaderDelegate = imageDownloaderDelegate; }
}

+ (id<ImageDownloaderDelegate>)imageDownloaderDelegate {
    @synchronized (MarklineParam.class) { return _imageDownloaderDelegate; }
}

@end
