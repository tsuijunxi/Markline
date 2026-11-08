//
//  MarklineView.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//

#import "MarklineEvent.h"
#import "MarklineParam.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, MarklineState) {
    MarklineStateNormal = 0,
    MarklineStateSelecting
};


@class MarklineView;
@class MarklineStreamUpdate;
typedef void (^MarklineRelayoutCompletion)(MarklineDocument * _Nullable document);
typedef void (^MarklineRelayoutHandler)(MarklineParam *param, MarklineRelayoutCompletion completion);

@interface MarklineSelectionAction : NSObject
@property (nonatomic, copy, readonly) NSString *identifier;
@property (nonatomic, copy, readonly) NSString *title;

- (instancetype)initWithIdentifier:(NSString *)identifier title:(NSString *)title;

- (instancetype)init NS_UNAVAILABLE;

@end


@protocol MarklineViewDelegate <NSObject>
@optional

- (MarklineEventDisposition)marklineView:(MarklineView * _Nonnull)mkView handleEvent:(MarklineEvent * _Nonnull)event;

- (void)marklineView:(MarklineView * _Nonnull)mkView didResolveDefaultAction:(MarklineDefaultActionDecision * _Nonnull)decision forEvent:(MarklineEvent * _Nonnull)event;

- (void)marklineView:(MarklineView * _Nonnull)mkView didChangeState:(MarklineState)state;

@end


@interface MarklineView : UIView

@property (nonatomic, weak, nullable) id<MarklineViewDelegate> delegate;

@property (nonatomic, copy, nullable) MarklineRelayoutHandler relayoutHandler;

@property (nonatomic, copy) NSArray<MarklineSelectionAction *> *selectionActions;

@property (nonatomic, copy, readonly) NSString *selectedText;

@property (nonatomic, copy, readonly) NSArray<MarklineSelectionSnapshot *> *searchMatches;

/// -1 means no emphasized match. This does not alter the text selection or scroll position.
@property (nonatomic, assign) NSInteger activeSearchResultIndex;

/// Target visual rows; attachments remain whole. Zero disables the read-only preview.
@property (nonatomic, assign) NSUInteger summaryLineLimit;

@property (nonatomic, assign, getter = isSummaryExpanded) BOOL summaryExpanded;

@property (nonatomic, assign, readonly, getter = isSummaryCollapsed) BOOL summaryCollapsed;

@property (nonatomic, assign, readonly) CGFloat displayHeight;

@property (nonatomic, copy, nullable) void (^selectionActionHandler)(NSString *identifier, NSString *selectedText);

/// Main-thread effective expansion/height notification, including adoption of a new document.
@property (nonatomic, copy, nullable) void (^summaryChangeHandler)(BOOL expanded, CGFloat displayHeight);


- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithFrame:(CGRect)frame NS_UNAVAILABLE;

- (nullable instancetype)initWithContent:(NSString * _Nonnull)content;

/// Build a document with `MarklineEngine.buildDocumentWithParam:` to obtain its height before mounting the view.
/// Reuse that document here to avoid parsing again. Large documents should be built off the main thread.
/// Uses the document's captured build parameters. Returns nil if the publication or parameter snapshot is missing.
- (nullable instancetype)initWithDocument:(MarklineDocument * _Nonnull)document;

/// Main-thread document replacement, preserving delegates and view configuration.
- (BOOL)bindDocument:(MarklineDocument *)document;

- (NSUInteger)highlightText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit;

/// Main-thread adoption of unmodified results queried from source, possibly on a worker thread.
/// Returns NO if source is no longer the current document; existing highlights remain unchanged.
- (BOOL)applySearchResults:(NSArray<MarklineSelectionSnapshot *> *)matches fromDocument:(MarklineDocument *)source;

- (void)clearSearchHighlights;

/// Main-thread operations on the current document's visible text, including block containers.
- (BOOL)selectAllText;

- (void)cancelSelection;

/// Copies one complete code body from the current publication, without fences or line numbers.
- (BOOL)copyCodeBlockWithIdentifier:(NSString *)identifier;

/// Resolves a current heading identifier or #fragment and scrolls the nearest vertical UIScrollView.
/// Returns NO for missing anchors, unsupported containers or an unlaid-out view. Main thread only.
- (BOOL)scrollToAnchor:(NSString *)anchor animated:(BOOL)animated;


/// Atomically replaces the rendered document with a published stream snapshot.
/// Active selection is cancelled because its source map belongs to the previous snapshot.
- (BOOL)applyStreamUpdate:(MarklineStreamUpdate * _Nonnull)update;

/// Rebuilds the current document for a new logical width. Only the latest request is adopted.
- (void)relayoutToWidth:(CGFloat)width completion:(nullable void (^)(BOOL adopted))completion;

/// Asynchronously rebuilds the current content with new typography and colors.
/// Content and width come from this view, not param. Completion runs once on the main thread.
/// Custom native views require relayoutHandler; a failed or superseded build leaves the document unchanged.
- (void)updateAppearanceWithParam:(MarklineParam *)param completion:(nullable void (^)(BOOL adopted))completion;

@end

NS_ASSUME_NONNULL_END
