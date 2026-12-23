//
//  MarklinePlaybackView.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN
@class MarklineView, MarklineDocument, MarklineStreamUpdate;

/// Optional presentation layer. Main-thread API; ordinary MarklineView behavior is unchanged.
@interface MarklinePlaybackView : UIView

/// Mounted document view, or nil before binding and after releaseContent. Bind through this container.
@property (nonatomic, strong, readonly, nullable) MarklineView *contentView;

/// Enables progressive reveal; defaults to NO. Disabling reveals all accepted content.
@property (nonatomic) BOOL playbackEnabled;

/// Pauses only the reveal clock; input and background document builds may continue.
@property (nonatomic) BOOL playbackPaused;

/// Weighted units per second, default 60. Text/grapheme clusters cost 1, attachments 4; hidden block units do not consume time.
@property (nonatomic) double playbackRate;

/// YES while the current document is not fully revealed, including while playback is paused.
@property (nonatomic, readonly, getter=isPlaying) BOOL playing;

/// YES after the accepted final revision and all staged content have been fully revealed.
@property (nonatomic, readonly, getter=isPlaybackComplete) BOOL playbackComplete;

/// Currently revealed height in logical points, for sizing the host's message row.
@property (nonatomic, readonly) CGFloat displayHeight;

/// Main-thread notification of effective playing state or revealed-height changes.
@property (nonatomic, copy, nullable) void (^playbackChangeHandler)(BOOL playing, CGFloat displayHeight);

/// Optional main-thread consumer feedback for a PlaybackBuffered stream. Capture the stream weakly.
/// YES means the visible buffer is approaching its measured preparation/mount safety deadline.
/// NO also covers pause/offscreen; cold sessions use a conservative 0.5-second lead.
/// Assigning a handler immediately reports current demand. Does not change input or reveal speed.
@property (nonatomic, copy, nullable) void (^buildDemandHandler)(BOOL needed);

/// Once per accepted final revision after its latest document has been fully revealed.
@property (nonatomic, copy, nullable) void (^playbackCompletionHandler)(void);

/// Installs a document and restarts presentation; existing stream staging is discarded.
- (void)bindDocument:(MarklineDocument *)document;

/// Accepted results are staged independently from parsing/baseline publication.
/// Pass YES for replaceContent, including replacements that extend the old source.
- (BOOL)applyStreamUpdate:(MarklineStreamUpdate *)update replacingContent:(BOOL)replacing;

/// Reveals the latest accepted document immediately without changing parser state.
- (void)showAll;

/// Stops playback and detaches retained content. This view may be bound again later.
- (void)releaseContent;
@end
NS_ASSUME_NONNULL_END
