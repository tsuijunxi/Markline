//
//  MarklineEvent.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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

/// Semantic interaction target captured from one publication.
@interface MarklineEventTarget : NSObject

/// Interaction target identifier in the associated document generation.
@property (nonatomic, assign, readonly) NSInteger identifier;
/// Parent interaction identifier, for resolving nested targets.
@property (nonatomic, assign, readonly) NSInteger parentIdentifier;
/// Semantic target role used for default-action resolution.
@property (nonatomic, assign, readonly) MarklineEventTargetRole role;
/// Source range in UTF-8 bytes; NSNotFound location denotes an absent range.
@property (nonatomic, assign, readonly) NSRange sourceRange;
/// Link or image address when applicable; nil for targets without an address.
@property (nonatomic, copy, readonly, nullable) NSString *URL;
/// Visible or alternative target label, when available.
@property (nonatomic, copy, readonly, nullable) NSString *label;
/// Source task marker when applicable; nil for non-task targets.
@property (nonatomic, copy, readonly, nullable) NSString *taskMark;

- (instancetype)init NS_UNAVAILABLE;

/// Creates target metadata; sourceRange uses UTF-8 bytes and identifiers refer to one publication.
- (instancetype)initWithIdentifier:(NSInteger)identifier parentIdentifier:(NSInteger)parentIdentifier role:(MarklineEventTargetRole)role sourceRange:(NSRange)sourceRange URL:(nullable NSString *)URL label:(nullable NSString *)label taskMark:(nullable NSString *)taskMark NS_DESIGNATED_INITIALIZER;

@end

/// Event identity; documentGeneration binds all coordinates and targets to one publication.
@interface MarklineEvent : NSObject

/// Event category.
@property (nonatomic, assign, readonly) MarklineEventType type;
/// Event sequence number, distinct from document generation and stream revision.
@property (nonatomic, assign, readonly) uint64_t sequence;
/// Publication generation against which the event was resolved.
@property (nonatomic, assign, readonly) uint64_t documentGeneration;

- (instancetype)init NS_UNAVAILABLE;

/// A generation identifies the publication against which this event was resolved.
- (instancetype)initWithType:(MarklineEventType)type sequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration;

@end

/// Activation request; the host decides whether to execute the resolved action.
@interface MarklineActivateEvent : MarklineEvent

/// Input source that produced the event.
@property (nonatomic, assign, readonly) MarklineEventOrigin origin;

/// Activation point in document-local logical points.
@property (nonatomic, assign, readonly) CGPoint documentPoint;

/// Semantic target resolved for this event or action decision.
@property (nonatomic, strong, readonly) MarklineEventTarget *target;

/// Creates an activation for the given generation; documentPoint uses logical points.
- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin documentPoint:(CGPoint)documentPoint target:(MarklineEventTarget *)target NS_DESIGNATED_INITIALIZER;

@end

/// Visual fragment/caret geometry with its corresponding UTF-8 source range.
@interface MarklineSelectionRect : NSObject

/// Selection fragment or caret bounds in document logical coordinates.
@property (nonatomic, assign, readonly) CGRect rect;

/// Source range in UTF-8 bytes; NSNotFound location denotes an absent range.
@property (nonatomic, assign, readonly) NSRange sourceRange;

/// Owning overflow container identifier; empty for main-document content.
@property (nonatomic, copy, readonly) NSString *blockContainerIdentifier;

/// Fragment baseline in the same logical coordinate system as rect.
@property (nonatomic, assign, readonly) CGFloat baseline;

/// Visual line index recorded for this fragment.
@property (nonatomic, assign, readonly) NSInteger lineIndex;

- (instancetype)init NS_UNAVAILABLE;

/// Creates one visual region; rect and baseline share document coordinates, sourceRange uses UTF-8 bytes.
- (instancetype)initWithRect:(CGRect)rect sourceRange:(NSRange)sourceRange blockContainerIdentifier:(NSString *)blockContainerIdentifier baseline:(CGFloat)baseline lineIndex:(NSInteger)lineIndex NS_DESIGNATED_INITIALIZER;

@end

/// Logical source caret and its visual affinity.
@interface MarklineSelectionPosition : NSObject

/// Caret position as a UTF-8 source byte offset.
@property (nonatomic, assign, readonly) NSInteger sourceOffset;

/// Empty for outer source; otherwise the document-qualified business region identity.
@property (nonatomic, copy, readonly) NSString *sourceRegionIdentifier;

/// Region-local UTF-8 byte offset, or -1 for outer source. sourceOffset anchors its owner.
@property (nonatomic, assign, readonly) NSInteger sourceRegionOffset;

/// Which adjacent text side the caret follows at a shared source boundary.
@property (nonatomic, assign, readonly) MarklineTextAffinity affinity;

/// Caret geometry and owning overflow container.
@property (nonatomic, strong, readonly) MarklineSelectionRect *caretRect;

/// Owning overflow container identifier; empty for main-document content.
@property (nonatomic, copy, readonly) NSString *blockContainerIdentifier;

/// Whether the caret's associated text runs right to left.
@property (nonatomic, assign, readonly, getter=isRightToLeft) BOOL rightToLeft;

- (instancetype)init NS_UNAVAILABLE;

/// Creates a caret at a UTF-8 offset; affinity disambiguates the adjacent text side.
- (instancetype)initWithSourceOffset:(NSInteger)sourceOffset affinity:(MarklineTextAffinity)affinity caretRect:(MarklineSelectionRect *)caretRect blockContainerIdentifier:(NSString *)blockContainerIdentifier rightToLeft:(BOOL)rightToLeft NS_DESIGNATED_INITIALIZER;


- (instancetype)initWithSourceOffset:(NSInteger)sourceOffset affinity:(MarklineTextAffinity)affinity
                          caretRect:(MarklineSelectionRect *)caretRect blockContainerIdentifier:(NSString *)blockContainerIdentifier
                        rightToLeft:(BOOL)rightToLeft sourceRegionIdentifier:(NSString *)identifier sourceRegionOffset:(NSInteger)offset;

@end

/// Selection or search-match text and visual geometry from one publication.
@interface MarklineSelectionSnapshot : NSObject

/// Source range in UTF-8 bytes; NSNotFound location denotes an absent range.
@property (nonatomic, assign, readonly) NSRange sourceRange;

/// Selected visible text in logical source order, without Markdown delimiters.
@property (nonatomic, copy, readonly) NSString *selectedText;

/// Visual regions of the selection; mixed-direction text may produce disjoint rectangles.
@property (nonatomic, copy, readonly) NSArray<MarklineSelectionRect *> *fragments;

/// Resolved logical start caret, independent of drag direction.
@property (nonatomic, strong, readonly) MarklineSelectionPosition *startPosition;

/// Resolved logical end caret, independent of drag direction.
@property (nonatomic, strong, readonly) MarklineSelectionPosition *endPosition;

/// Logical source order is independent of visual order in bidirectional text.
@property (nonatomic, assign, readonly, getter=isBackward) BOOL backward;

- (instancetype)init NS_UNAVAILABLE;

/// Creates a selection from matching logical text, source range and visual fragments.
- (instancetype)initWithSourceRange:(NSRange)sourceRange selectedText:(NSString *)selectedText fragments:(NSArray<MarklineSelectionRect *> *)fragments startPosition:(MarklineSelectionPosition *)startPosition endPosition:(MarklineSelectionPosition *)endPosition backward:(BOOL)backward NS_DESIGNATED_INITIALIZER;

@end

/// Selection gesture update, including a consistent snapshot.
@interface MarklineSelectionEvent : MarklineEvent

/// Input source that produced the event.
@property (nonatomic, assign, readonly) MarklineEventOrigin origin;

/// Selection gesture phase.
@property (nonatomic, assign, readonly) MarklineSelectionPhase phase;

/// Fixed drag anchor in document-local logical points.
@property (nonatomic, assign, readonly) CGPoint anchorPoint;

/// Moving drag endpoint in document-local logical points.
@property (nonatomic, assign, readonly) CGPoint focusPoint;

/// Source range in UTF-8 bytes; NSNotFound location denotes an absent range.
@property (nonatomic, assign, readonly) NSRange sourceRange;

/// Selected visible text in logical source order, without Markdown delimiters.
@property (nonatomic, copy, readonly) NSString *selectedText;

/// Selection text, source range and geometry from the event's publication.
@property (nonatomic, strong, readonly) MarklineSelectionSnapshot *snapshot;

/// Creates a gesture update whose anchor, focus and snapshot belong to the supplied generation.
- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin phase:(MarklineSelectionPhase)phase anchorPoint:(CGPoint)anchorPoint focusPoint:(CGPoint)focusPoint snapshot:(MarklineSelectionSnapshot *)snapshot NS_DESIGNATED_INITIALIZER;

@end

/// Default-action proposal; the decision does not itself navigate or change task state.
@interface MarklineDefaultActionDecision : NSObject

/// Reason the proposed default action may or may not execute.
@property (nonatomic, assign, readonly) MarklineDefaultActionStatus status;

/// Proposed host action, such as navigation, image opening or task toggling.
@property (nonatomic, assign, readonly) MarklineDefaultActionKind kind;

/// Semantic target resolved for this event or action decision.
@property (nonatomic, strong, readonly) MarklineEventTarget *target;

/// YES when the host may execute the proposed action; no action has been performed yet.
@property (nonatomic, assign, readonly) BOOL shouldExecute;

- (instancetype)init NS_UNAVAILABLE;

/// Creates an action proposal; shouldExecute records permission and does not execute the action.
- (instancetype)initWithStatus:(MarklineDefaultActionStatus)status kind:(MarklineDefaultActionKind)kind target:(MarklineEventTarget *)target shouldExecute:(BOOL)shouldExecute NS_DESIGNATED_INITIALIZER;

@end

NS_ASSUME_NONNULL_END
