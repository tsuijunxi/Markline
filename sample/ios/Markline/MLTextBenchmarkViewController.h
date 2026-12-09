#import <UIKit/UIKit.h>

/// Demo-only Markline / UITextView / YYTextView comparison.
/// Separates full preparation, observable CPU drawing, and refresh proxies.
/// Optional --benchmark-memory-engine measures one engine in a fresh process.
/// This controller adds no SDK API or production instrumentation.
API_AVAILABLE(ios(16.0))
@interface MLTextBenchmarkViewController : UIViewController
@end
