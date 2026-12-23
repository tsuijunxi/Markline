//
//  layout_style.dart
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

part of '../markline.dart';

/// Request-local typography/code options, retained across streaming and image
/// relayout. Color overrides use ARGB; null retains the engine default.
final class MarklineLayoutStyle {
  MarklineLayoutStyle({
    this.tableBackgroundColor,
    this.tableHeaderBackgroundColor,
    this.tableBorderColor,
    this.quoteRuleColor,
    this.quoteForegroundColor,
    this.codeBackgroundColor,
    this.linkColor,
    this.underlineColor,
    this.strikeThroughColor,
    this.codeLineNumberColor,
    this.codePlainColor,
    this.codeKeywordColor,
    this.codeStringColor,
    this.codeCommentColor,
    this.codeNumberColor,
    this.codeOperatorColor,
    this.codeTypeColor,
    this.codeFunctionColor,
    this.codePropertyColor,
    this.codePreprocessorColor,

    List<double> headingFontScales = const [1.5, 1.375, 1.25, 1.125, 1, 1],
    this.headingSpacingBefore = 1,
    this.headingSpacingAfter = .3,
    this.paragraphSpacing = .65,
    this.codeFontScale = .9,
    this.codeLineNumbers = true,
    this.codeLanguage = false,
    this.codeCopyButton = false,
    this.codeWrapLines = false,
    this.tableBorderWidth = 1,
    this.quoteRuleWidth = 4,
    this.listLeftPadding = 0,
    this.underlineWidth = 1,
    this.underlineBottomPaddingFactor = 1,
    this.strikeThroughWidth = 1,
    this.tableCellInsets = const MarklineInsets(
      top: 5,
      left: 8,
      bottom: 5,
      right: 8,
    ),
    this.quoteContentInsets = const MarklineInsets(
      top: 4,
      left: 8,
      bottom: 4,
      right: 0,
    ),
    this.codeContentInsets = const MarklineInsets(
      top: 0,
      left: 0,
      bottom: 0,
      right: 0,
    ),
  }) : headingFontScales = List.unmodifiable(headingFontScales) {
    if (this.headingFontScales.length != 6)
      throw ArgumentError.value(
        headingFontScales,
        'headingFontScales',
        'Six heading levels required',
      );
  }
  final ui.Color? tableBackgroundColor;
  final ui.Color? tableHeaderBackgroundColor;
  final ui.Color? tableBorderColor;
  final ui.Color? quoteRuleColor;
  final ui.Color? quoteForegroundColor;
  final ui.Color? codeBackgroundColor;
  final ui.Color? linkColor;
  final ui.Color? underlineColor;
  final ui.Color? strikeThroughColor;
  final ui.Color? codeLineNumberColor;
  final ui.Color? codePlainColor;
  final ui.Color? codeKeywordColor;
  final ui.Color? codeStringColor;
  final ui.Color? codeCommentColor;
  final ui.Color? codeNumberColor;
  final ui.Color? codeOperatorColor;
  final ui.Color? codeTypeColor;
  final ui.Color? codeFunctionColor;
  final ui.Color? codePropertyColor;
  final ui.Color? codePreprocessorColor;
  final List<double> headingFontScales;
  final double headingSpacingBefore,
      headingSpacingAfter,
      paragraphSpacing,
      codeFontScale;
  final bool codeLineNumbers, codeLanguage, codeCopyButton, codeWrapLines;
  final double tableBorderWidth;
  final double quoteRuleWidth;
  final double listLeftPadding;
  final double underlineWidth;
  final double underlineBottomPaddingFactor;
  final double strikeThroughWidth;
  final MarklineInsets tableCellInsets;
  final MarklineInsets quoteContentInsets;
  final MarklineInsets codeContentInsets;
}

final class _NativeLayoutStyle extends Struct {
  @Array(6)
  external Array<Double> headingFontScales;
  @Double()
  external double headingSpacingBefore;
  @Double()
  external double headingSpacingAfter;
  @Double()
  external double paragraphSpacing;
  @Double()
  external double codeFontScale;
  @Int32()
  external int codeLineNumbers;
  @Int32()
  external int codeLanguage;
  @Int32()
  external int codeCopyButton;
  @Int32()
  external int codeWrapLines;
  @Double()
  external double tableBorderWidth;
  @Double()
  external double quoteRuleWidth;
  @Double()
  external double listLeftPadding;
  @Double()
  external double underlineWidth;
  @Double()
  external double underlineBottomPaddingFactor;
  @Double()
  external double strikeThroughWidth;
  external _NativeInsets tableCellInsets;
  external _NativeInsets quoteContentInsets;
  external _NativeInsets codeContentInsets;
  @Uint32()
  external int colorMask;
  @Array(10)
  external Array<Uint32> colors;
  @Uint32()
  external int syntaxColorMask;
  @Array(10)
  external Array<Uint32> syntaxColors;
}

/// Logical document units; immutable and independent of platform widgets.
final class MarklineInsets {
  const MarklineInsets({
    this.top = 0,
    this.left = 0,
    this.bottom = 0,
    this.right = 0,
  });
  final double top, left, bottom, right;
}

final class _NativeInsets extends Struct {
  @Double()
  external double top;
  @Double()
  external double left;
  @Double()
  external double bottom;
  @Double()
  external double right;
}
