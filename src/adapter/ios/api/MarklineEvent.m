//
//  MarklineEvent.m
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineEvent.h"

@implementation MarklineEventTarget

- (instancetype)initWithIdentifier:(NSInteger)identifier parentIdentifier:(NSInteger)parentIdentifier role:(MarklineEventTargetRole)role sourceRange:(NSRange)sourceRange URL:(NSString *)URL label:(NSString *)label taskMark:(NSString *)taskMark {
    self = [super init];
    if (self) {
        _identifier = identifier;
        _parentIdentifier = parentIdentifier;
        _role = role;
        _sourceRange = sourceRange;
        _URL = [URL copy];
        _label = [label copy];
        _taskMark = [taskMark copy];
    }
    return self;
}

@end

@implementation MarklineEvent

- (instancetype)initWithType:(MarklineEventType)type sequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration {
    self = [super init];
    if (self) {
        _type = type;
        _sequence = sequence;
        _documentGeneration = documentGeneration;
    }
    return self;
}

@end

@implementation MarklineActivateEvent

- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin documentPoint:(CGPoint)documentPoint target:(MarklineEventTarget *)target {
    self = [super initWithType:MarklineEventTypeActivate sequence:sequence documentGeneration:documentGeneration];
    if (self) {
        _origin = origin;
        _documentPoint = documentPoint;
        _target = target;
    }
    return self;
}

@end

@implementation MarklineSelectionRect

- (instancetype)initWithRect:(CGRect)rect sourceRange:(NSRange)sourceRange blockContainerIdentifier:(NSString *)blockContainerIdentifier baseline:(CGFloat)baseline lineIndex:(NSInteger)lineIndex {
    self = [super init];
    if (self) {
        _rect = rect;
        _sourceRange = sourceRange;
        _blockContainerIdentifier = [blockContainerIdentifier copy];
        _baseline = baseline;
        _lineIndex = lineIndex;
    }
    return self;
}

@end

@implementation MarklineSelectionPosition

- (instancetype)initWithSourceOffset:(NSInteger)sourceOffset affinity:(MarklineTextAffinity)affinity caretRect:(MarklineSelectionRect *)caretRect blockContainerIdentifier:(NSString *)blockContainerIdentifier rightToLeft:(BOOL)rightToLeft {
    self = [super init];
    if (self) {
        _sourceOffset = sourceOffset;
        _sourceRegionIdentifier = @""; _sourceRegionOffset = -1;
        _affinity = affinity;
        _caretRect = caretRect;
        _blockContainerIdentifier = [blockContainerIdentifier copy];
        _rightToLeft = rightToLeft;
    }
    return self;
}


- (instancetype)initWithSourceOffset:(NSInteger)sourceOffset affinity:(MarklineTextAffinity)affinity
                          caretRect:(MarklineSelectionRect *)caretRect blockContainerIdentifier:(NSString *)blockContainerIdentifier
                        rightToLeft:(BOOL)rightToLeft sourceRegionIdentifier:(NSString *)identifier sourceRegionOffset:(NSInteger)offset {
    if ((self = [self initWithSourceOffset:sourceOffset affinity:affinity caretRect:caretRect blockContainerIdentifier:blockContainerIdentifier rightToLeft:rightToLeft])) {
        _sourceRegionIdentifier = [identifier copy]; _sourceRegionOffset = offset;
    }
    return self;
}

@end

@implementation MarklineSelectionSnapshot

- (instancetype)initWithSourceRange:(NSRange)sourceRange selectedText:(NSString *)selectedText fragments:(NSArray<MarklineSelectionRect *> *)fragments startPosition:(MarklineSelectionPosition *)startPosition endPosition:(MarklineSelectionPosition *)endPosition backward:(BOOL)backward {
    self = [super init];
    if (self) {
        _sourceRange = sourceRange;
        _selectedText = [selectedText copy];
        _fragments = [fragments copy];
        _startPosition = startPosition;
        _endPosition = endPosition;
        _backward = backward;
    }
    return self;
}

@end

@implementation MarklineSelectionEvent

- (instancetype)initWithSequence:(uint64_t)sequence documentGeneration:(uint64_t)documentGeneration origin:(MarklineEventOrigin)origin phase:(MarklineSelectionPhase)phase anchorPoint:(CGPoint)anchorPoint focusPoint:(CGPoint)focusPoint snapshot:(MarklineSelectionSnapshot *)snapshot {
    self = [super initWithType:MarklineEventTypeSelection sequence:sequence documentGeneration:documentGeneration];
    if (self) {
        _origin = origin;
        _phase = phase;
        _anchorPoint = anchorPoint;
        _focusPoint = focusPoint;
        _snapshot = snapshot;
        _sourceRange = snapshot.sourceRange;
        _selectedText = snapshot.selectedText;
    }
    return self;
}

@end

@implementation MarklineDefaultActionDecision

- (instancetype)initWithStatus:(MarklineDefaultActionStatus)status kind:(MarklineDefaultActionKind)kind target:(MarklineEventTarget *)target shouldExecute:(BOOL)shouldExecute {
    self = [super init];
    if (self) {
        _status = status;
        _kind = kind;
        _target = target;
        _shouldExecute = shouldExecute;
    }
    return self;
}

@end
