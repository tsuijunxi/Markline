#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN
@class MarklineView, MarklineDocument, MarklineStreamUpdate;

/// Optional presentation layer. Main-thread API; ordinary MarklineView behavior is unchanged.
@interface MarklinePlaybackView : UIView
@property (nonatomic, strong, readonly, nullable) MarklineView *contentView;
@property (nonatomic) BOOL playbackEnabled;
@property (nonatomic) BOOL playbackPaused;
/// Weighted units per second. Text clusters cost 1; code/table rows and attachments cost 4.
@property (nonatomic) double playbackRate;
@property (nonatomic, readonly, getter=isPlaying) BOOL playing;
@property (nonatomic, readonly, getter=isPlaybackComplete) BOOL playbackComplete;
@property (nonatomic, readonly) CGFloat displayHeight;
@property (nonatomic, copy, nullable) void (^playbackChangeHandler)(BOOL playing, CGFloat displayHeight);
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
