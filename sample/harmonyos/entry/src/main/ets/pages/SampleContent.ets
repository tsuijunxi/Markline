//
//  SampleContent.ets
//  Markline
//
//  Created on 12/20/2026.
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
