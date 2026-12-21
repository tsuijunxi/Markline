// Real host Native API/engine verification; not an ArkUI clock or rendering test.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const native = require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
const root = path.resolve(__dirname, '../../../..');
(async () => {
  const engine = await native.createEngine([{family: 'Body', data: fs.readFileSync(path.join(root, 'sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  const options = {width: 240};
  const prefix = 'First **visible** text.\n\n';
  const previous = await native.build(engine, prefix, options);
  const document = await native.build(engine, prefix + '```txt\n' + 'W'.repeat(180) + ' tail\nsecond row\n```\n\nLast paragraph.', options);
  assert(native.sourceExtends(document, previous)); assert(!native.sourceExtends(previous, document));
  await native.preparePlayback(document);
  const start = native.playbackFrame(document, 0, -1, false);
  assert(!start.complete && start.clips.length === 0 && start.text === '' && start.total > 180);
  const at = frequency => {
    let cursor = 0;
    for (let i = 0; i < frequency; ++i) cursor = native.advancePlayback(document, cursor, 30 / frequency, []);
    return cursor;
  };
  assert(Math.abs(at(60)-at(120)) < 0.00001);
  const partial = native.playbackFrame(document, 30, -1, true);
  assert(partial.activeBlock.length > 0 && partial.chromeClips instanceof Float64Array && partial.chromeClips.length > 0);
  assert(partial.clips instanceof Float64Array && partial.clips.length > 0);
  assert(Math.abs(native.advancePlayback(document, 30, 2, []) - native.advancePlayback(document, 30, 2, [{blockIndex:0,offsetX:600}])) > 1);
  const resumed = native.playbackFrame(document, 0, Buffer.byteLength(prefix), false);
  assert(resumed.progress > 0 && resumed.sourceEnd > 0 && resumed.text === '');
  assert.throws(() => native.playbackFrame(document, NaN, -1, false), /status/);
  assert.throws(() => native.advancePlayback(document, 0, Infinity, []), /status/);
  assert.throws(() => native.advancePlayback(document, 0, 1, [{blockIndex:-1, offsetX:0}]), /range/);
  assert.throws(() => native.advancePlayback(document, 0, 1, [{blockIndex:0, offsetX:NaN}]), /status/);
  const final = native.playbackFrame(document, Infinity, -1, true);
  // Preparation owns a reference even when JS disposes the wrapper immediately.
  const pending = native.preparePlayback(document); native.dispose(document); await pending;
  native.dispose(previous); native.dispose(engine);
  assert(final.complete && final.text.includes('Last paragraph.') && final.nextProgress === Infinity);
  assert(partial.clips.length > 0);
  assert.throws(() => native.playbackFrame(document, 0, -1, false), /Disposed/);
  console.log('Native playback bridge: time budgets, hosted viewport pacing, source resume, detached frames and concurrent disposal passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
