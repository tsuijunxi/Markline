//
//  MLTableViewCell.h
//  Markline_Example
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2023 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@class MarklineParam;
@class MarklineDocument;

@interface MLTableViewCellModel : NSObject
@property (nonatomic, strong) NSAttributedString* latexString;
@property (nonatomic, strong) NSString *rawString;
@property (nonatomic, assign) NSInteger index;
@property (nonatomic, strong) NSString *command;
@property (nonatomic, assign) CGFloat height;
@property (nonatomic, strong) MarklineParam *param;
@property (nonatomic, strong) MarklineDocument *document;
@end

@protocol MLTableViewCellDelegate <NSObject>
- (void)isInSelecting:(BOOL)selecting;
@end

@interface MLTableViewCell : UITableViewCell
@property (nonatomic, strong) MLTableViewCellModel *model;
@property (nonatomic, weak) id<MLTableViewCellDelegate> delegate;
@end

NS_ASSUME_NONNULL_END
