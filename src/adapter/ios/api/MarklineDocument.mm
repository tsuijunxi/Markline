//
//  MarklineDocument.mm
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineDocument.h"
#import "MarklineParam.h"
#import "MarklineEventAdapter.h"

#include <memory>
#include "RenderDocument.h"
#include "BlockContainerMountSpec.h"

@interface MarklineDocument ()
@property (nonatomic, assign) NSTimeInterval ml_streamBuildStartedAt;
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
        [blocks addObject:[[MarklineCodeBlock alloc] initWithIdentifier:string(host.spec.identifier) language:string(host.spec.codeLanguage) content:string(host.spec.codeText())]];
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
