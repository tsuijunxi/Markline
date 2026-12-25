//
//  MarklineView.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineEvent.h"
#import "MarklineParam.h"
#import "MarklineDocument.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, MarklineState) {
    MarklineStateNormal = 0,
    MarklineStateSelecting
};


@class MarklineView;
@class MarklineStreamUpdate;
/// Complete a host rebuild once with a document, or nil on failure; the view checks request freshness.
typedef void (^MarklineRelayoutCompletion)(MarklineDocument * _Nullable document);
/// Recreates content and host-defined attachments using the supplied parameter snapshot.
typedef void (^MarklineRelayoutHandler)(MarklineParam *param, MarklineRelayoutCompletion completion);

@interface MarklineSelectionAction : NSObject
/// Action identifier returned to selectionActionHandler when the menu item is chosen.
@property (nonatomic, copy, readonly) NSString *identifier;
/// User-visible title of the selection menu item.
@property (nonatomic, copy, readonly) NSString *title;

/// Creates a custom menu item; identifier is delivered unchanged to selectionActionHandler.
- (instancetype)initWithIdentifier:(NSString *)identifier title:(NSString *)title;

- (instancetype)init NS_UNAVAILABLE;

@end


@protocol MarklineViewDelegate <NSObject>
@optional

/// Receives a main-thread event before default-action resolution; return the desired disposition.
- (MarklineEventDisposition)marklineView:(MarklineView * _Nonnull)mkView handleEvent:(MarklineEvent * _Nonnull)event;

/// Delivers the resolved action on main; the host performs navigation/image/task actions when permitted.
- (void)marklineView:(MarklineView * _Nonnull)mkView didResolveDefaultAction:(MarklineDefaultActionDecision * _Nonnull)decision forEvent:(MarklineEvent * _Nonnull)event;

/// Main-thread notification when entering or leaving selection mode.
- (void)marklineView:(MarklineView * _Nonnull)mkView didChangeState:(MarklineState)state;

@end


/// Native document host. Configure, bind and interact with the view on the main thread.
@interface MarklineView : UIView

/// Receives main-thread events and selection-state changes; held weakly.
@property (nonatomic, weak, nullable) id<MarklineViewDelegate> delegate;

/// Optional host rebuild hook. Otherwise the SDK rebuilds using captured providers. Complete each request once.
@property (nonatomic, copy, nullable) MarklineRelayoutHandler relayoutHandler;

/// Additional selection-menu items; an empty array leaves only built-in actions.
@property (nonatomic, copy) NSArray<MarklineSelectionAction *> *selectionActions;

/// Current selection's visible text; empty when there is no active selection.
@property (nonatomic, copy, readonly) NSString *selectedText;

/// Accepted search results for the currently bound document, in match order.
@property (nonatomic, copy, readonly) NSArray<MarklineSelectionSnapshot *> *searchMatches;

/// -1 means no emphasized match. This does not alter the text selection or scroll position.
@property (nonatomic, assign) NSInteger activeSearchResultIndex;

/// Target visual rows; attachments remain whole. Zero disables the read-only preview.
@property (nonatomic, assign) NSUInteger summaryLineLimit;

/// User expansion preference, preserved when a replacement document is adopted.
@property (nonatomic, assign, getter = isSummaryExpanded) BOOL summaryExpanded;

/// Whether the current document actually exceeds the preview limit and is collapsed.
@property (nonatomic, assign, readonly, getter = isSummaryCollapsed) BOOL summaryCollapsed;

/// Current preview height in points, including the expand/collapse control when present.
@property (nonatomic, assign, readonly) CGFloat displayHeight;

/// Main-thread callback for a custom menu action, with its identifier and selected text.
@property (nonatomic, copy, nullable) void (^selectionActionHandler)(NSString *identifier, NSString *selectedText);

/// Main-thread effective expansion/height notification, including adoption of a new document.
@property (nonatomic, copy, nullable) void (^summaryChangeHandler)(BOOL expanded, CGFloat displayHeight);


- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithFrame:(CGRect)frame NS_UNAVAILABLE;

/// Convenience construction that builds synchronously with defaults; use a prepared document for long text.
- (nullable instancetype)initWithContent:(NSString * _Nonnull)content;

/// Build a document with `MarklineEngine.buildDocumentWithParam:` to obtain its height before mounting the view.
/// Reuse that document here to avoid parsing again. Large documents should be built off the main thread.
/// Uses the document's captured build parameters. Returns nil if the publication or parameter snapshot is missing.
- (nullable instancetype)initWithDocument:(MarklineDocument * _Nonnull)document;

/// Main-thread document replacement, preserving delegates and view configuration.
- (BOOL)bindDocument:(MarklineDocument *)document;

/// Searches the current document synchronously and applies highlights; returns the match count.
/// Empty queries or a zero limit clear matches. This does not modify the text selection.
- (NSUInteger)highlightText:(NSString *)query caseSensitive:(BOOL)caseSensitive limit:(NSUInteger)limit;

/// Main-thread adoption of unmodified results queried from source, possibly on a worker thread.
/// Returns NO if source is no longer the current document; existing highlights remain unchanged.
- (BOOL)applySearchResults:(NSArray<MarklineSelectionSnapshot *> *)matches fromDocument:(MarklineDocument *)source;

/// Removes search highlights without changing the document or active text selection.
- (void)clearSearchHighlights;

/// Main-thread operations on the current document's visible text, including block containers.
- (BOOL)selectAllText;

/// Clears the selection, handles and action menu; safe when no selection is active.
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
/// The host supplies resolved colors; the SDK does not observe system theme changes.
/// An active stream retains its construction parameters: replace it with a new stream using
/// the new parameters and accumulated source before applying further updates.
/// Captured CustomElement providers receive the new layout/appearance context on the build queue.
/// A failed or superseded build leaves the document unchanged.
- (void)updateAppearanceWithParam:(MarklineParam *)param completion:(nullable void (^)(BOOL adopted))completion;

@end

NS_ASSUME_NONNULL_END
