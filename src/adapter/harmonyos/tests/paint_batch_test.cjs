// Uses the real N-API worker. Portable paint commands are the host-side oracle;
// device RecordCmd playback still requires ArkUI.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const ts = process.argv[2] === '--sdk'
  ? require(path.resolve(process.argv[3], 'ets/build-tools/ets-loader/node_modules/typescript'))
  : require('typescript')
const api = require(path.resolve(process.env.MARKLINE_TEST_NAPI))
const modules = { 'libmarkline.so': api }
function load(name, platform = {}) {
  const fileName = path.resolve(__dirname, '../src/main/ets/' + name + '.ets')
  const compiled = ts.transpileModule(fs.readFileSync(fileName, 'utf8'), {
    fileName, reportDiagnostics: true, compilerOptions: {
      module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2021, esModuleInterop: true
    }
  })
  assert.deepEqual(compiled.diagnostics, [])
  const exports = {}
  new Function('exports', 'require', ...Object.keys(platform), compiled.outputText)(exports, id => modules[id], ...Object.values(platform))
  return modules['./' + name] = exports
}
load('NativeDrawing')
load('CustomElement')
const { MarklineEngine } = load('Markline')
const { PlaybackState } = load('PlaybackState')
const { ReadingTree } = load('ReadingTree', { ObservedV2: target => target, Trace: () => {} })
const color = 0xff1f2937
const options = { width: 246, fontFamily: 'Body', fontSize: 17 }
const text = ['one', 'two', 'three', 'four'].map(w => '```txt\n' + w + '\n```\n\n').join('')

async function parity(snapshot) {
  assert.deepEqual(snapshot.readingNodes, api.accessibility(snapshot.source.handle))
  async function check(paint, index, pinned, layer) {
    const expected = await api.preparePaint(snapshot.source.handle, index, pinned, color, layer)
    try { assert.deepEqual(api.paintData(paint.handle), api.paintData(expected)) }
    finally { api.dispose(expected) }
  }
  await check(snapshot.main, -1, false, 0)
  for (const [i, b] of snapshot.blocks.entries()) {
    await check(b.body, i, false, snapshot.playbackPrepared ? 2 : 0)
    if (b.info.pinnedWidth === 0) {
      assert.equal(b.pinned, null)
      assert.equal(b.pinnedBackground, null)
    } else {
      await check(b.pinned, i, true, snapshot.playbackPrepared ? 2 : 0)
      if (snapshot.playbackPrepared) await check(b.pinnedBackground, i, true, 1)
    }
    if (snapshot.playbackPrepared) await check(b.bodyBackground, i, false, 1)
    else assert.equal(b.bodyBackground, null)
  }
}
function readingGroups() {
  const tree = new ReadingTree()
  const source = Array.from({length: 35}, (_, id) => ({ id, label: String(id) }))
  const update = nodes => {
    tree.update(nodes)
    const flat = tree.groups.flatMap(g => g.nodes)
    assert.equal(flat.length, nodes.length)
    flat.forEach((node, i) => assert.equal(node, nodes[i]))
    assert.equal(new Set(tree.groups.map(g => g.key)).size, tree.groups.length)
  }
  update(source)
  const groups = tree.groups
  const slices = groups.map(g => g.nodes)
  update(source.slice())
  assert.equal(tree.groups, groups)
  groups.forEach((g, i) => assert.equal(g.nodes, slices[i]))
  const changed = source.slice()
  changed[17] = { id: 17, label: 'corrected' }
  update(changed)
  assert.equal(tree.groups, groups)
  assert.equal(groups[0].nodes, slices[0])
  assert.notEqual(groups[1].nodes, slices[1])
  assert.equal(groups[2].nodes, slices[2])
  update(changed.concat(source.slice(0, 16)))
  assert.equal(tree.groups[0], groups[0])
  assert.equal(tree.groups[0].nodes, slices[0])
  update(changed.slice(1, 19))
  update(changed.slice(0, 16))
  update([])
  update(source)
  assert.notEqual(tree.groups[0], groups[0])
  assert.notEqual(tree.groups[0].key, groups[0].key)
}
async function readingReuse(engine, playback) {
  const prefix = '# Stable\n\n[link](https://example.test)\n\nChanging'
  const doc = await engine.build(prefix, options)
  const old = await doc.preparePaint(color, playback)
  const original = api.accessibility(doc.handle)
  const tail = original.findIndex(node => node.label === 'Changing')
  assert.ok(tail > 0)
  const left = await engine.build(prefix + ' left', options)
  const right = await engine.build(prefix + ' right', options)
  const pending = [left, right].map(d => d.preparePaint(color, playback, old))
  old.dispose()
  doc.dispose()
  const snapshots = await Promise.all(pending)
  for (const current of snapshots) {
    await parity(current)
    assert.notEqual(current.readingNodes, old.readingNodes)
    assert.equal(current.readingNodes[0], old.readingNodes[0])
    const updated = current.readingNodes.find(n => n.id === original[tail].id)
    assert.ok(updated)
    assert.notEqual(updated, old.readingNodes[tail])
    assert.notEqual(updated.label, original[tail].label)
    // Missing or truncated baselines must be rebuilt, never partly populated.
    assert.deepEqual(api.paintAccessibility(current.cache, []), current.readingNodes)
    current.dispose()
  }
  assert.deepEqual(old.readingNodes, original)
  left.dispose()
  right.dispose()
}
async function sharedBlocks(engine, playback) {
  const doc = await engine.build(text, options)
  const baseline = await doc.preparePaint(color, playback)
  const more = await engine.build(text + 'tail', options)
  const hidden = [baseline.blocks[1].info.id]
  const [left, right] = await Promise.all([
    more.preparePaint(color, playback, baseline),
    more.preparePaint(color, playback, baseline, hidden)
  ])
  assert.equal(left.blocks[0], baseline.blocks[0])
  assert.equal(right.blocks[0], baseline.blocks[0])
  assert.notEqual(right.blocks[1], baseline.blocks[1])
  assert.equal(right.blocks[1].body, null)
  const shared = left.blocks[0].body
  baseline.dispose()
  baseline.dispose()
  left.dispose()
  assert.ok(shared.handle)
  assert.equal(right.blocks[1].body, null)
  const again = await more.preparePaint(color, playback, right, hidden)
  assert.equal(again.blocks[1], right.blocks[1])
  await right.materialize(1)
  assert.equal(again.blocks[1].body, null)
  const deferred = await more.preparePaint(color, playback, right, hidden)
  assert.equal(deferred.blocks[1].body, null)
  assert.notEqual(deferred.blocks[1], right.blocks[1])
  deferred.dispose()
  await parity(right)
  right.dispose()
  await again.materialize(1)
  await parity(again)
  again.dispose()
  assert.equal(shared.handle, null)
  doc.dispose()
  more.dispose()
}
async function batches(engine, codeLineNumbers) {
  options.layoutStyle = { codeLineNumbers }
  const stream = await engine.createStream(options)
  const first = (await stream.append(text)).document
  const old = await first.preparePaint(color, true)
  first.dispose()
  assert.equal(old.blocks.length, 4)
  assert.ok(old.blocks.every(b => !!b.pinned === codeLineNumbers))
  await parity(old)
  const id = old.blocks[1].info.id
  const doc = (await stream.append('tail')).document
  const loading = doc.preparePaint(color, true, old, [id])
  old.dispose()
  old.dispose()
  const next = await loading
  assert.equal(next.reusedLayers, codeLineNumbers ? 12 : 6)
  assert.equal(next.blocks[1].body, null)
  const restored = next.materialize(1)
  assert.equal(await next.materialize(1), null)
  assert.ok((await restored).body)
  await parity(next)
  const alternate = await doc.preparePaint(0xff111111, true, next)
  assert.equal(alternate.reusedLayers, 0)
  assert.notEqual(alternate.blocks[0], next.blocks[0])
  alternate.dispose()
  const staticPaint = await doc.preparePaint(color, false, next)
  assert.equal(staticPaint.reusedLayers, 0)
  await parity(staticPaint)
  staticPaint.dispose()
  const resized = await doc.relayoutToWidth(200)
  const smaller = await resized.preparePaint(color, true, next)
  assert.equal(smaller.reusedLayers, 0)
  await parity(smaller)
  smaller.dispose()
  resized.dispose()
  const replacement = await engine.build(text.replace('one', 'six'), options)
  const changed = await replacement.preparePaint(color, true, next, [id])
  assert.equal(changed.reusedLayers, 0)
  await parity(changed)
  changed.dispose()
  replacement.dispose()
  const recolored = await engine.build(text + 'tail!', {
    ...options, layoutStyle: { codeLineNumbers, codeBackgroundColor: 0xffaabbcc, codePlainColor: 0xff123456 }
  })
  const fresh = await recolored.preparePaint(color, true, next)
  assert.equal(fresh.reusedLayers, 0)
  assert.notEqual(fresh.blocks[0], next.blocks[0])
  await parity(fresh)
  fresh.dispose()
  recolored.dispose()
  const update = await stream.append(' end')
  const deferred = await update.document.preparePaint(color, true, next, [id])
  assert.equal(deferred.blocks[1].body, null)
  const late = deferred.materialize(1)
  deferred.dispose()
  assert.equal(await late, null)
  update.document.dispose()
  doc.dispose()
  next.dispose()
  const final = await stream.finish()
  final.document.dispose()
  stream.dispose()
}
async function clock(engine) {
  const doc = await engine.build('A', options)
  const more = await engine.build('A fast answer grows here.', options)
  const other = await engine.build('This replaces the text.', options)
  for (const d of [doc, more, other]) await d.preparePlayback()
  for (const hz of [60, 90, 120]) {
    const interval = 1e9 / hz
    function start() {
      const player = new PlaybackState()
      player.configure(true, false, 420, false)
      player.bind(doc, doc.info.height)
      assert.equal(player.step(0), false)
      player.step(interval)
      assert.ok(player.frame.complete)
      return player
    }
    const p = start()
    p.configure(true, false, 420, false)
    p.bind(more, more.info.height)
    const expected = more.advancePlayback(p.frame.progress, 420 / hz)
    assert.ok(p.step(5 * interval))
    assert.equal(p.frame.sourceEnd, more.playbackFrame(expected).sourceEnd)
    for (const reason of ['pause', 'hide', 'gap', 'clear', 'replace', 'rate']) {
      const player = start()
      if (reason === 'pause') player.configure(true, true, 420, false)
      if (reason === 'hide') player.configure(false, false, 420, false)
      if (reason === 'rate') player.configure(true, false, 210, false)
      if (reason === 'clear') player.clear()
      player.configure(true, false, 420, false)
      const d = reason === 'replace' ? other : more
      player.bind(d, d.info.height)
      const before = player.frame
      assert.equal(player.step(reason === 'gap' ? 2e9 : 5 * interval), false, reason)
      assert.equal(player.frame, before)
    }
  }
  for (const d of [doc, more, other]) d.dispose()
}
async function main() {
  const font = fs.readFileSync(path.resolve(__dirname, '../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))
  const engine = await MarklineEngine.create([{ family: 'Body', data: font }])
  try {
    readingGroups()
    await clock(engine)
    await readingReuse(engine, false)
    await readingReuse(engine, true)
    await sharedBlocks(engine, false)
    await batches(engine, true)
    await sharedBlocks(engine, true)
    await batches(engine, false)
  } finally { engine.dispose() }
  console.log('Passed: 60/90/120Hz, clock resets, layer and reading node parity, reuse, invalidation, deferral, re-entry, stale disposal')
}
main().catch(error => { console.error(error); process.exitCode = 1 })
