//
//  MarklineDocument.h
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Published document and immutable query-result models.
#pragma once

#import <UIKit/UIKit.h>
#import "MarklineEvent.h"

NS_ASSUME_NONNULL_BEGIN

@class MarklineParam;

/// Immutable preview description computed from a single laid-out document.
@interface MarklineSummary : NSObject

/// Visible preview text, with attachment-aware truncation.
@property (nonatomic, copy, readonly) NSString *text;

/// Height of the preview content in logical points; excludes the host's expand button.
@property (nonatomic, assign, readonly) CGFloat contentHeight;

/// Number of visual layout bands included in the preview, not source newline count.
@property (nonatomic, assign, readonly) NSUInteger lineCount;

/// YES when additional laid-out content lies beyond the preview.
@property (nonatomic, assign, readonly, getter=isTruncated) BOOL truncated;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Visible heading and navigation anchor from a single document publication.
@interface MarklineHeading : NSObject

/// Identifier for lookup within this document; use descriptors from the current publication.
@property (nonatomic, copy, readonly) NSString *identifier;

/// Visible heading text, without Markdown delimiters.
@property (nonatomic, copy, readonly) NSString *title;

/// Markdown heading level, from 1 through 6.
@property (nonatomic, assign, readonly) NSInteger level;

/// Heading bounds in document-local logical points.
@property (nonatomic, assign, readonly) CGRect rect;

/// Content source range in UTF-8 bytes, excluding some Markdown delimiters; not NSString indices.
@property (nonatomic, assign, readonly) NSInteger sourceStart;

/// Exclusive UTF-8 byte end of the heading content range.
@property (nonatomic, assign, readonly) NSInteger sourceEnd;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Code body and language used for whole-block copy, independent of horizontal scrolling.
@interface MarklineCodeBlock : NSObject

/// Identifier for lookup within this document; use descriptors from the current publication.
@property (nonatomic, copy, readonly) NSString *identifier;

/// Code fence language label; empty when no language was supplied.
@property (nonatomic, copy, readonly) NSString *language;

/// Parsed code body without fences or line numbers; MD4C may normalize tabs and line endings.
@property (nonatomic, copy, readonly) NSString *content;

- (instancetype)init NS_UNAVAILABLE;

@end

/// Published layout and query results. Retain while displaying or querying; UIKit mounting stays on main.
@interface MarklineDocument : NSObject

/// Laid-out document width in logical points.
@property (nonatomic, assign, readonly) CGFloat width;

/// Full laid-out document height in logical points, before preview or playback clipping.
@property (nonatomic, assign, readonly) CGFloat height;

/// Published visible text without Markdown delimiters; excludes a streaming suffix held back from display.
@property (nonatomic, copy, readonly) NSString *rawContent;

/// Code block descriptors from this publication; obtain a new list after replacing the document.
@property (nonatomic, copy, readonly) NSArray<MarklineCodeBlock *> *codeBlocks;

/// Visible headings in document order, with anchors and geometry from this publication.
@property (nonatomic, copy, readonly) NSArray<MarklineHeading *> *headings;

/// Literal rendered-text search; does not change selection. At most 10,000 results.
- (NSArray<MarklineSelectionSnapshot *> *)findText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit;

/// Computes a layout-based preview; zero leaves the document untruncated. Does not alter publication.
- (MarklineSummary *)summaryWithLineLimit:(NSUInteger)lineLimit;

/// Optional worker-thread preparation of the immutable playback index; no parsing or relayout.
- (BOOL)preparePlayback;

/// A copy of the captured build parameters, with global style defaults resolved.
@property (nonatomic, copy, readonly, nullable) MarklineParam *param;

@end

NS_ASSUME_NONNULL_END
