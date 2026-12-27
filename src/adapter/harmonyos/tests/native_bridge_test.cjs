// Host verification of the shared Native API subset; not an ArkUI/device test.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const api = require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
const root = path.resolve(__dirname, '../../../..');
const fallback = process.env.MARKLINE_TEST_FALLBACK_FONT;
assert(fallback, 'Set MARKLINE_TEST_FALLBACK_FONT to a local Unicode font');
const fonts = [
  {family: 'Body', data: fs.readFileSync(path.join(root, 'sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))},
  {family: 'Symbols', data: fs.readFileSync(fallback)},
];
const options = {width: 240, fontFamily: 'Body'};
(async () => {
  assert.throws(() => api.dispose({}), /resource|Native API/);
  assert.throws(() => api.createEngine([{family: 'bad', data: new Uint16Array(1)}]), /Uint8Array/);
  assert.throws(() => api.createEngine([{...fonts[0], faceIndex: NaN}]), /range/);
  // Input snapshots are taken before scheduling, then owned by C++. Caller
  // mutation/GC must never affect the transferred font or delayed painting.
  const mutableFont = new Uint8Array(fonts[0].data);
  const pendingEngine = api.createEngine([{family: 'Owned', data: mutableFont}]);
  mutableFont.fill(0);
  const transferredEngine = await pendingEngine;
  const transferredDocument = await api.build(transferredEngine, 'Owned **font**.', {width: 240});
  api.dispose(transferredEngine);
  const transferredPaint = await api.preparePaint(transferredDocument, -1, false, 0xff1f2937, 0);
  api.dispose(transferredDocument);
  assert(api.paintData(transferredPaint).resources.some(resource => resource.verbs.length > 0));
  api.dispose(transferredPaint);
  const engine = await api.createEngine(fonts);
  const source = '# Heading\n\nA **bold** paragraph.\n\n- one\n- two\n\n'
      + '| A | B |\n|---|---|\n| one | two |\n\n```json\n{"long_key":123}\n```\n';
  const document = await api.build(engine, source, options);
  assert.equal(api.documentInfo(document, true).text, source);
  const info = api.documentInfo(document, false);
  assert(info.width > 0 && info.height > 0);
  assert(info.text.includes('Heading') && !info.text.includes('**'));
  const summary = await api.summarize(document, 1);
  assert.equal(summary.text, 'Heading');
  assert(summary.truncated && summary.lineCount > 1);
  assert(summary.contentHeight > 0 && summary.contentHeight < info.height);
  assert.throws(() => api.summarize(document, -1), /range/);
  assert.throws(() => api.summarize(document, 1.5), /range/);
  const summaryDocument = await api.build(engine, source, options);
  const pendingSummary = api.summarize(summaryDocument, 0);
  api.dispose(summaryDocument);
  const fullSummary = await pendingSummary;
  assert.equal(fullSummary.truncated, false);
  assert.equal(fullSummary.lineCount, summary.lineCount);
  // Public document size rounds up; the native summary preserves layout precision.
  assert.equal(Math.ceil(fullSummary.contentHeight), info.height);
  assert(fullSummary.text.includes('long_key'));
  const blocks = api.blocks(document);
  assert.equal(blocks.length, 2);
  assert(blocks.some(b => b.code.includes('long_key')));
  const retained = api.retain(document);
  const main = await api.preparePaint(retained, -1, false, 0xff1f2937, 0);
  api.dispose(retained);
  const paint = api.paintData(main);
  assert(paint.geometry instanceof Float64Array);
  assert(paint.tags instanceof Uint32Array);
  assert.equal(paint.geometry.length / 12, paint.tags.length / 3);
  assert(paint.resources.some(r => r.verbs.length > 0));
  api.dispose(main);
  assert(paint.resources.some(r => r.verbs.length > 0));
  for (let i = 0; i < blocks.length; i++) {
    for (const pinned of [false, true]) {
      const list = await api.preparePaint(document, i, pinned, 0xff1f2937, 0);
      api.paintData(list); api.dispose(list);
    }
  }
  const reading = api.accessibility(document).filter(n => n.label.length > 0);
  assert(reading.length > 0);
  assert(reading.every(n => n.frame.length === 4 && Array.from(n.frame).every(Number.isFinite)));
  assert(reading.some(n => n.role === 15 && n.headingLevel === 1));
  assert(reading.some(n => n.role === 8 && n.block.length > 0));
  const linkDoc = await api.build(engine, '[Open](https://example.test/page)', options);
  const linkNode = api.accessibility(linkDoc).find(n => n.role === 5);
  assert.equal(linkNode.url, 'https://example.test/page');
  assert.deepEqual(api.hitLink(linkDoc, linkNode.frame[0] + linkNode.frame[2] / 2,
      linkNode.frame[1] + linkNode.frame[3] / 2), {url: linkNode.url, label: 'Open'});
  assert.equal(api.hitLink(linkDoc, -1, -1), null);
  assert.throws(() => api.hitLink(linkDoc, NaN, 0), /status/);
  api.dispose(linkDoc);
  assert.throws(() => api.hitLink(linkDoc, 0, 0), /Disposed/);
  const photoSource = '![photo](https://example.test/napi-photo.png)\n\n| Image | Note |\n|---|---|\n| ![cell](https://example.test/napi-cell.png) | beside |';
  const photoDocument = await api.build(engine, photoSource, options);
  const photos = api.images(photoDocument);
  assert.equal(photos.length, 2); assert(photos[1].block.length > 0);
  assert(api.publishImageSize(photoDocument, 0, 192, 64));
  assert(api.publishImageSize(photoDocument, 1, 192, 64));
  assert.throws(() => api.publishImageSize(photoDocument, -1, 192, 64), /range/);
  const reflow = api.rebuildResources(photoDocument);
  api.dispose(photoDocument);
  const resizedPhoto = await reflow;
  assert.equal(api.documentInfo(resizedPhoto, true).text, photoSource);
  assert(Math.abs(api.images(resizedPhoto)[0].frame[3] / api.images(resizedPhoto)[0].frame[2] - 1 / 3) < 0.001);
  assert.equal(api.publishImageSize(resizedPhoto, 0, 192, 64), false);
  assert.equal(photos[0].label, 'photo'); // JS values outlive their native document.
  api.dispose(resizedPhoto);
  const queryDoc = await api.build(engine, '# Alpha\n\n## Alpha\n\nStraße café café **needle**.\n\n| A | B |\n|---|---|\n| needle | other |', options);
  const pendingQueries = [api.headings(queryDoc), api.findText(queryDoc, 'needle', true, 1000),
    api.findText(queryDoc, 'STRASSE', false, 1000), api.findText(queryDoc, 'é', true, 1000)];
  assert.throws(() => api.findText(queryDoc, 'needle', true, -1), /range/);
  api.dispose(queryDoc);
  const [headings, matches, folded, normalized] = await Promise.all(pendingQueries);
  assert.deepEqual(headings.map(h => h.level), [1,2]);
  assert.notEqual(headings[0].identifier, headings[1].identifier);
  assert.equal(matches.length, 2); assert.equal(folded[0].text, 'Straße'); assert.equal(normalized.length, 2);
  assert(matches.every(m => m.fragments.length > 0 && m.text === 'needle'));
  assert(matches.some(m => m.fragments.some(f => f.block.length > 0)));
  const selectedDoc = await api.build(engine,
    'Alpha **bold** café café.\n\n| A | B |\n|---|---|\n| cell | value |\n\n```txt\ncode last\n```\n', options);
  const selected = await api.select(selectedDoc,0,0,0,0,2,false);
  assert(selected.valid && selected.text.includes('Alpha bold') && selected.text.includes('code last'));
  assert(!selected.text.includes('**'));
  assert(selected.fragments.some(f=>f.block.length>0) && selected.fragments.some(f=>f.block.length===0));
  const [ax,ay,aw,ah]=selected.start.frame, [fx,fy,fw,fh]=selected.end.frame;
  const reversed = await api.select(selectedDoc,fx+fw/2,fy+fh/2,ax+aw/2,ay+ah/2,1,true);
  assert(reversed.backward && reversed.text===selected.text);
  const miss = await api.select(selectedDoc,-1000,-1000,-1000,-1000,1,false);
  assert(!miss.valid);
  await assert.rejects(api.select(selectedDoc,NaN,0,0,0,0,false),/status/);
  await assert.rejects(api.select(selectedDoc,0,0,0,0,3,false),/status/);
  const pendingSelection=api.select(selectedDoc,0,0,0,0,2,false);
  api.dispose(selectedDoc);
  assert.equal((await pendingSelection).text,selected.text);
  assert(selected.start.frame[3]>0);
  const stream = await api.createStream(engine, options);
  const first = api.update(stream, 0, 'Hello [title](https://');
  assert.throws(() => api.update(stream, 0, 'racing'), /serialize/);
  const a = await first;
  assert(!api.documentInfo(a.document, false).text.includes('https://'));
  const b = await api.update(stream, 0, 'example.com)\n\nDone.');
  const done = await api.update(stream, 2, '');
  const whole = await api.build(engine, 'Hello [title](https://example.com)\n\nDone.', options);
  assert.deepEqual(api.documentInfo(done.document, false), api.documentInfo(whole, false));
  assert.equal(a.revision, 1); assert.equal(b.revision, 2); assert(done.finalUpdate);
  api.dispose(stream);
  assert(api.documentInfo(done.document, false).text.includes('Done'));
  for (const value of [a.document, b.document, done.document, whole]) api.dispose(value);
  await assert.rejects(api.build(engine, 'invalid', {width: NaN}));
  const builds = Array.from({length: 8}, (_, i) => api.build(engine, `Concurrent ${i}`, options));
  api.dispose(engine); api.dispose(engine);
  const docs = await Promise.all(builds);
  docs.forEach((doc, i) => { assert(api.documentInfo(doc, false).text.includes(`${i}`)); api.dispose(doc); });
  assert(api.documentInfo(document, false).height > 0);
  api.dispose(document);
  assert.throws(() => api.documentInfo(document, false), /Disposed/);
  console.log('Native API host: real async builds, stream ordering/rejection, paint resources, hosted blocks, concurrent disposal OK');
})().catch(error => { console.error(error); process.exitCode = 1; });
