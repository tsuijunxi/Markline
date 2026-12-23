// Sample font integration through the real shared engine; not an ArkUI test.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const api = require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
(async () => {
  const root = path.resolve(__dirname, '../../../../sample/resource/portable_demo_fonts');
  const fonts = JSON.parse(fs.readFileSync(path.join(root, 'fonts.json'), 'utf8'))
    .map(font => ({...font, data: fs.readFileSync(path.join(root, font.file))}));
  assert(fonts.some(font => font.family === 'monospace'));
  assert(fonts.some(font => font.family === 'MarklineDemoFlags'));
  const engine = await api.createEngine(fonts);
  try {
    for (const source of ['🇨🇳 🇯🇵 🇰🇷 🇺🇳', '👩🏽‍💻 👨🏽‍🔧 👨‍👩‍👧‍👦', '😀 🎉 👍🏾 👍🏻', '```txt\niiii\nWWWW\n```']) {
      const document = await api.build(engine, source, {width: 300, fontFamily: fonts[0].family, fontSize: 16});
      try {
        assert(api.documentInfo(document, false).height > 0);
        if (!source.startsWith('```')) {
          const paint = await api.preparePaint(document, -1, false, 0xff1f2937, 0);
          try { assert(api.paintData(paint).resources.some(resource => resource.png.length > 0), 'Color emoji drawing must survive font fallback'); }
          finally { api.dispose(paint); }
        }
      } finally { api.dispose(document); }
    }
  } finally { api.dispose(engine); }
  console.log('Demo monospace, flags, ZWJ and skin-tone font regression passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
