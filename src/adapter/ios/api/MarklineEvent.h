#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// All source ranges and offsets in this API use UTF-8 bytes, not NSString UTF-16 indices.
/// An absent range has location NSNotFound. Geometry uses document-local logical points.
typedef NS_ENUM(NSUInteger, MarklineEventType) {
    MarklineEventTypeActivate,
    MarklineEventTypeSelection
};

typedef NS_ENUM(NSUInteger, MarklineEventOrigin) {
    MarklineEventOriginTouch,
    MarklineEventOriginAccessibility,
    MarklineEventOriginProgrammatic
};

typedef NS_ENUM(NSUInteger, MarklineEventTargetRole) {
    MarklineEventTargetRoleNone,
    MarklineEventTargetRoleLink,
    MarklineEventTargetRoleImage,
    MarklineEventTargetRoleTask
};

typedef NS_ENUM(NSUInteger, MarklineEventDisposition) {
    MarklineEventDispositionContinue,
    MarklineEventDispositionPreventDefault,
    MarklineEventDispositionHandled
};

typedef NS_ENUM(NSUInteger, MarklineSelectionPhase) {
    MarklineSelectionPhaseStart,
    MarklineSelectionPhaseChange,
    MarklineSelectionPhaseEnd,
    MarklineSelectionPhaseCancel
};

typedef NS_ENUM(NSUInteger, MarklineTextAffinity) {
    MarklineTextAffinityUpstream,
    MarklineTextAffinityDownstream
};

typedef NS_ENUM(NSUInteger, MarklineDefaultActionKind) {
    MarklineDefaultActionKindNone,
    MarklineDefaultActionKindNavigateLink,
    MarklineDefaultActionKindOpenImage,
    MarklineDefaultActionKindToggleTask
};

typedef NS_ENUM(NSUInteger, MarklineDefaultActionStatus) {
    MarklineDefaultActionStatusReady,
    MarklineDefaultActionStatusPrevented,
    MarklineDefaultActionStatusHandled,
    MarklineDefaultActionStatusUnsupported,
    MarklineDefaultActionStatusStaleGeneration,
    MarklineDefaultActionStatusInvalidTarget
};

@interface MarklineEventTarget : NSObject

@property (nonatomic, assign, readonly) NSInteger identifier;
@property (nonatomic, assign, readonly) NSInteger parentIdentifier;
@property (nonatomic, assign, readonly) MarklineEventTargetRole role;
@property (nonatomic, assign, readonly) NSRange sourceRange;
@property (nonatomic, copy, readonly, nullable) NSString *URL;
@property (nonatomic, copy, readonly, nullable) NSString *label;
@property (nonatomic, copy, readonly, nullable) NSString *taskMark;

- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithIdentifier:(NSInteger)identifier parentIdentifier:(NSInteger)parentIdentifier role:(MarklineEventTargetRole)role sourceRange:(NSRange)sourceRange URL:(nullable NSString *)URL label:(nullable NSString *)label taskMark:(nullable NSString *)taskMark NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineEvent : NSObject

@property (nonatomic, assign, readonly) MarklineEventType type;
@property (nonatomic, assign, readonly) uint64_t sequence;
@property (nonatomic, assign, readonly) uint64_t documentGeneration;

- (instancetype)init NS_UNAVAILABLE;

/// A generation identifies the publication against which this event was resolved.
- (instancetype)initWithType:(MarklineEventType)type sequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration;

@end

@interface MarklineActivateEvent : MarklineEvent

@property (nonatomic, assign, readonly) MarklineEventOrigin origin;
@property (nonatomic, assign, readonly) CGPoint documentPoint;
@property (nonatomic, strong, readonly) MarklineEventTarget *target;

- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin documentPoint:(CGPoint)documentPoint target:(MarklineEventTarget *)target NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineSelectionRect : NSObject

@property (nonatomic, assign, readonly) CGRect rect;
@property (nonatomic, assign, readonly) NSRange sourceRange;
@property (nonatomic, copy, readonly) NSString *blockContainerIdentifier;
@property (nonatomic, assign, readonly) CGFloat baseline;
@property (nonatomic, assign, readonly) NSInteger lineIndex;

- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithRect:(CGRect)rect sourceRange:(NSRange)sourceRange blockContainerIdentifier:(NSString *)blockContainerIdentifier baseline:(CGFloat)baseline lineIndex:(NSInteger)lineIndex NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineSelectionPosition : NSObject

@property (nonatomic, assign, readonly) NSInteger sourceOffset;
@property (nonatomic, assign, readonly) MarklineTextAffinity affinity;
@property (nonatomic, strong, readonly) MarklineSelectionRect *caretRect;
@property (nonatomic, copy, readonly) NSString *blockContainerIdentifier;
@property (nonatomic, assign, readonly, getter=isRightToLeft) BOOL rightToLeft;

- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithSourceOffset:(NSInteger)sourceOffset affinity:(MarklineTextAffinity)affinity caretRect:(MarklineSelectionRect *)caretRect blockContainerIdentifier:(NSString *)blockContainerIdentifier rightToLeft:(BOOL)rightToLeft NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineSelectionSnapshot : NSObject

@property (nonatomic, assign, readonly) NSRange sourceRange;
@property (nonatomic, copy, readonly) NSString *selectedText;
@property (nonatomic, copy, readonly) NSArray<MarklineSelectionRect *> *fragments;
@property (nonatomic, strong, readonly) MarklineSelectionPosition *startPosition;
@property (nonatomic, strong, readonly) MarklineSelectionPosition *endPosition;
/// Logical source order is independent of visual order in bidirectional text.
@property (nonatomic, assign, readonly, getter=isBackward) BOOL backward;

- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithSourceRange:(NSRange)sourceRange selectedText:(NSString *)selectedText fragments:(NSArray<MarklineSelectionRect *> *)fragments startPosition:(MarklineSelectionPosition *)startPosition endPosition:(MarklineSelectionPosition *)endPosition backward:(BOOL)backward NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineSelectionEvent : MarklineEvent

@property (nonatomic, assign, readonly) MarklineEventOrigin origin;
@property (nonatomic, assign, readonly) MarklineSelectionPhase phase;
@property (nonatomic, assign, readonly) CGPoint anchorPoint;
@property (nonatomic, assign, readonly) CGPoint focusPoint;
@property (nonatomic, assign, readonly) NSRange sourceRange;
@property (nonatomic, copy, readonly) NSString *selectedText;
@property (nonatomic, strong, readonly) MarklineSelectionSnapshot *snapshot;

- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin phase:(MarklineSelectionPhase)phase anchorPoint:(CGPoint)anchorPoint focusPoint:(CGPoint)focusPoint snapshot:(MarklineSelectionSnapshot *)snapshot NS_DESIGNATED_INITIALIZER;

@end

@interface MarklineDefaultActionDecision : NSObject

@property (nonatomic, assign, readonly) MarklineDefaultActionStatus status;
@property (nonatomic, assign, readonly) MarklineDefaultActionKind kind;
@property (nonatomic, strong, readonly) MarklineEventTarget *target;
@property (nonatomic, assign, readonly) BOOL shouldExecute;

- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithStatus:(MarklineDefaultActionStatus)status kind:(MarklineDefaultActionKind)kind target:(MarklineEventTarget *)target shouldExecute:(BOOL)shouldExecute NS_DESIGNATED_INITIALIZER;

@end

NS_ASSUME_NONNULL_END
