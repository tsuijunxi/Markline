//
//  SampleContent.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

export const SAMPLE_SOURCE: string = '# Direct C++ rendering\n\n' +
  'The **same engine** performs parsing, shaping and layout in the background.\n' +
  '[HarmonyOS](https://example.test/harmony) paints retained glyphs on Canvas.\n\n' +
  '![Inline photo](https://example.test/markline-inline.png)\n\n' +
  '| Phase | Owner |\n|---|---|\n| Parse and layout | Shared C++ |\n' +
  '| Paint and scrolling | ArkUI |\n' +
  '| Table image | ![Table photo](https://example.test/markline-table.png) |\n\n' +
  '```json\n{"description":"A deliberately long line to exercise horizontal scrolling", "ready":true}\n```\n\n' +
  'The final paragraph appears after the code block.\n';

export function longSearchSource(): string {
  let paragraphs: string = '';
  for (let i = 0; i < 18; i++) paragraphs += `Section ${i} describes a different part of a long document.\n\n`;
  return '# Search navigation\n\n[top needle](https://example.test/top)\n\n' + paragraphs +
    '| Left | Right |\n|---|---|\n| ' + 'long_column_'.repeat(18) +
    ' | [deep needle](https://example.test/deep) |';
}


// Business-owned card markup. The engine receives the extracted slot explicitly.
export const BUSINESS_CARD_SOURCE: string = 'Before card.\n\n' +
  '<business-card id="trip">\n<gallery>Business images</gallery>\n<markdown>\n' +
  '## Card description\n\nThis **Markdown body** shares selection with outside paragraphs.\n' +
  'Open the [card link](https://example.test/card).\n</markdown>\n' +
  '<actions>Details and Save</actions>\n</business-card>\n\nAfter card.';

export const CUSTOM_VIEW_SOURCE: string = '# Custom attachments\n\n' +
  'Inline <badge id="offer" title="Inline offer" alt="Offer"/> after.\n\n' +
  'This sample keeps ordinary Markdown text in the same document while the host supplies the pink controls. ' +
  'Layout and baseline measurements come from C++, and each control remains independently interactive.\n\n' +
  '| Item | Details | Action |\n|---|---|---|\n' +
  '| Product | ' + 'long_column_'.repeat(18) + ' | <badge id="offer" title="Table offer" alt="Offer"/> |\n\n' +
  'End of attachment demo.';
