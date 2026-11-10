//
//  MarklineSelectMenuView.h
//  Markline
//
//  Created by tsuijunxi on 2026/8/2.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@protocol MarklineSelectMenuViewDelegate <NSObject>
- (void)didSelectAction:(NSString *)identifier;
@end

@class MarklineSelectionAction;
@interface MarklineSelectMenuView : UIView

@property (nonatomic, weak) id<MarklineSelectMenuViewDelegate> delegate;

@property (nonatomic, copy) NSArray<MarklineSelectionAction *> *selectionActions;

- (void)showAtRect:(CGRect)rect animated:(BOOL)animated;

- (void)showAtRect:(CGRect)rect withinRect:(CGRect)viewport animated:(BOOL)animated;

- (void)hide;

@end

NS_ASSUME_NONNULL_END
