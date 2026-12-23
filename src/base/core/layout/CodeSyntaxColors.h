//
//  CodeSyntaxColors.h
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

// In CodeTokenKind order. One field list for native defaults and iOS/JNI bindings.
// Public field names stay unchanged.
// Each consumer supplies a local macro, expanded at compile time (no runtime reflection).
#define MARKLINE_CODE_COLOR_FIELDS(FIELD) \
    FIELD(Plain, codePlainColor, 0xff111827u) \
    FIELD(Keyword, codeKeywordColor, 0xff7c3aedu) \
    FIELD(String, codeStringColor, 0xff0f766eu) \
    FIELD(Comment, codeCommentColor, 0xff6b7280u) \
    FIELD(Number, codeNumberColor, 0xffb45309u) \
    FIELD(Operator, codeOperatorColor, 0xff374151u) \
    FIELD(Type, codeTypeColor, 0xff0369a1u) \
    FIELD(Function, codeFunctionColor, 0xff9f1239u) \
    FIELD(Property, codePropertyColor, 0xff1d4ed8u) \
    FIELD(Preprocessor, codePreprocessorColor, 0xffa21cafu)
