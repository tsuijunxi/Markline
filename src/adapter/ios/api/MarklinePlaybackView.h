//
//  MarklinePlaybackView.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN
@class MarklineView, MarklineDocument, MarklineStreamUpdate, MarklinePlaybackView;

/// All callbacks run on the main thread. The host owns scrolling and message-row sizing.
@protocol MarklinePlaybackViewDelegate <NSObject>
@optional
- (void)playbackViewDidChangePresentation:(MarklinePlaybackView *)view;
- (void)playbackViewDidComplete:(MarklinePlaybackView *)view;
@end

/// Optional presentation layer. Main-thread API; ordinary MarklineView behavior is unchanged.
@interface MarklinePlaybackView : UIView

@property (nonatomic, weak, nullable) id<MarklinePlaybackViewDelegate> delegate;

/// Optional trailing dot while playback has exhausted available content and awaits more input.
/// Hidden during reveal, pause and after final input; defaults to NO. Never becomes document content.
@property (nonatomic) BOOL loadingIndicatorEnabled;
/// Glyph-only fade; defaults to NO. Images/custom regions keep their existing appearance.
@property (nonatomic) BOOL textFadeEnabled;
/// Positive finite seconds, default 0.3.
@property (nonatomic) NSTimeInterval textFadeDuration;
@property (nonatomic, readonly, getter=isFading) BOOL fading;
@property (nonatomic, readonly) BOOL loadingIndicatorVisible;
/// Container coordinates; CGRectNull while no indicator can be shown.
@property (nonatomic, readonly) CGRect loadingIndicatorRect;
/// nil inherits the bound document foreground color.
@property (nonatomic, strong, nullable) UIColor *loadingIndicatorColor;

/// Mounted document view, or nil before binding and after releaseContent. Bind through this container.
@property (nonatomic, strong, readonly, nullable) MarklineView *contentView;

/// Enables progressive reveal; defaults to NO. Disabling reveals all accepted content.
@property (nonatomic) BOOL playbackEnabled;

/// Pauses only the reveal clock; input and background document builds may continue.
@property (nonatomic) BOOL playbackPaused;

/// Weighted units per second, default 60. Text/grapheme clusters cost 1, attachments 4; hidden block units do not consume time.
@property (nonatomic) double playbackRate;
/// Set before playback begins. Zero selects 60 Hz.
@property (nonatomic) NSInteger playbackFramesPerSecond;
/// Opt in to spending up to one frame of visible idle time on a complete short append.
/// Defaults to NO. Longer appends retain normal display-link pacing.
@property (nonatomic) BOOL usesIdlePlaybackBudget;
@property (nonatomic, copy, nullable) void (^replayCursorHandler)(NSInteger, BOOL);
@property (nonatomic, copy, nullable) void (^playbackTickHandler)(NSTimeInterval);

/// YES while the current document is not fully revealed, including while playback is paused.
@property (nonatomic, readonly, getter=isPlaying) BOOL playing;

/// YES after the accepted final revision, all staged content and text fades have completed.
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

/// Once per accepted final revision after its latest document is revealed and its text fades have settled.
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
