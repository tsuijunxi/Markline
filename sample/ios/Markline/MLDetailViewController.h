//
//  MLDetailViewController.h
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@class MLTableViewCellModel;
@interface MLDetailViewController : UITableViewController
@property(nonatomic, strong) NSString *plistName;
@property(nonatomic) BOOL combinesSamples;

@end

NS_ASSUME_NONNULL_END
