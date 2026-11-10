//
//  MarklineSelectView.h
//  Markline
//
//  Created by tsuijunxi on 2026/7/27.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>
#import "MarklineEvent.h"
#import "MarklineMagnifierView.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MarklineSelectEvent) {
    MarklineSelectEventStartSelection,
    MarklineSelectEventChangeSelection,
    MarklineSelectEventFinishSelection,
    MarklineSelectEventWillModifySelection,
    MarklineSelectEventModifySelection,
    MarklineSelectEventDidModifySelection,
    MarklineSelectEventCancelSelection
};

@class MarklineSelectView;
@protocol MarklineSelectViewDelegate <MarklineMagnifierViewDelegate>
- (void)selectView:(MarklineSelectView *)selectView didChangeState:(BOOL)isSelecting;
@optional
- (BOOL)selectView:(MarklineSelectView *)selectView shouldProcessSelectionEvent:(MarklineSelectEvent)event anchorPoint:(CGPoint)anchorPoint focusPoint:(CGPoint)focusPoint;
- (CGRect)selectView:(MarklineSelectView *)selectView visibleRectForDocumentRect:(CGRect)rect blockContainerIdentifier:(NSString *)blockContainerIdentifier;
- (void)selectView:(MarklineSelectView *)selectView didInvokeAction:(NSString *)identifier;
- (CGRect)selectionViewportRectForSelectView:(MarklineSelectView *)selectView;
@end

@class MarklineParam;
@class MarklineSelectionAction;
@interface MarklineSelectView : UIView

@property (nonatomic, assign, readonly) BOOL isSelecting;

@property (nonatomic, assign, readonly) BOOL hasSelection;

@property (nonatomic, weak) id<MarklineSelectViewDelegate> delegate;

@property (nonatomic, strong) NSArray<NSValue *> *rects;

@property (nonatomic, copy) NSArray<MarklineSelectionAction *> *selectionActions;


- (void)fireEvent:(MarklineSelectEvent)event info:(NSDictionary * _Nullable)info;

- (void)applySelectionEvent:(MarklineSelectionEvent *)event;

- (void)showSelectionEvent:(MarklineSelectionEvent *)event;

- (void)refreshSelectionGeometry;

- (BOOL)containsSelectionHandleAtPoint:(CGPoint)point;

- (void)selectionViewportWillBeginScrolling;

- (void)selectionViewportDidEndScrolling;

@end

NS_ASSUME_NONNULL_END
