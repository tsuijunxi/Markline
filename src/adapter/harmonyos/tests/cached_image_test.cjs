'use strict'
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const api = require(process.env.MARKLINE_TEST_NAPI)
const source = '![alt](https://example.org/a.jpg)\n\n'
const owned = new Set()
const live = new Set()
const releases = []
let serial = 0
function retain(handle) { assert(handle); owned.add(handle); return handle }
function drop(handle) { assert(owned.delete(handle)); api.dispose(handle) }
function image(flags = 4, status = 0) {
  return {kind: 1, structure: 0, tag: '', flags, dispatch(handle, event) {
    if (event.operation === 3) {
      releases.push(event.productToken)
      live.delete(event.productToken)
      return
    }
    assert.equal(event.operation, 1)
    const token = ++serial
    live.add(token)
    // Complete from another turn so a cache hit cannot depend on synchronous callbacks.
    setImmediate(() => api.completeCustomElement(handle, 0, {
      status, presentation: 1, productToken: token, revision: 12,
      size: {width: event.context.maxWidth, height: 40, depth: 0},
      accessibilityText: event.request.body
    }))
  }}
}
const host = doc => api.customElementHosts(doc)[0]
const token = doc => host(doc).productToken
const update = async (stream, op, text) => retain((await api.update(stream, op, text)).document)
async function run() {
  const font = path.resolve(__dirname, '../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf')
  const engine = retain(await api.createEngine([{family: 'Body', data: fs.readFileSync(font)}]))
  const make = async provider => retain(await api.createStream(engine, {width: 240, customElements: [provider]}))
  const provider = image()
  for (const invalid of [image(6), {...image(), kind: 0, tag: 'badge'}, image(8)]) {
    await assert.rejects(make(invalid), /flags/)
  }
  const stream = await make(provider)
  const first = await update(stream, 0, source)
  const original = token(first)
  const second = await update(stream, 0, 'more')
  assert.equal(token(second), original)
  assert.equal(serial, 1)
  assert.deepEqual(host(second), host(first))
  const narrow = retain(await api.relayout(first, 112))
  assert.notEqual(token(narrow), original)
  assert.equal(host(narrow).size.width, 112)
  assert.equal(host(first).size.width, 240)
  const newUrl = await update(stream, 1, source.replace('a.jpg', 'b.jpg'))
  assert.notEqual(token(newUrl), original)
  assert.equal(host(newUrl).request.attributes.src, 'https://example.org/b.jpg')
  const newAlt = await update(stream, 1, source.replace('alt', 'ALT'))
  assert.notEqual(token(newAlt), original)
  assert.equal(host(newAlt).request.body, 'ALT')
  const duplicate = await update(stream, 1, source + source)
  const pair = api.customElementHosts(duplicate)
  assert.equal(pair.length, 2)
  assert.notEqual(pair[0].productToken, pair[1].productToken)
  assert.notEqual(pair[0].rect.y, pair[1].rect.y)
  const refreshed = retain((await api.updateCustomElements(stream, [image()])).document)
  assert.notEqual(token(refreshed), token(duplicate))
  assert.equal(token(first), original)
  assert(live.has(original))
  const independent = await make(provider)
  assert.notEqual(token(await update(independent, 0, source)), original)
  for (const registration of [image(0), image(4, 1), image(4, 3)]) {
    const s = await make(registration)
    const before = serial
    drop(await update(s, 0, source))
    drop(await update(s, 0, 'more'))
    assert.equal(serial - before, 2, 'uncached, pending and failed products must be retried')
    drop(s)
  }
  const many = await make(image())
  const held = await update(many, 0, source)
  const oldest = token(held)
  for (let i = 0; i < 32; i++) {
    drop(await update(many, 1, source.replace('a.jpg', i + '.jpg')))
  }
  const revisited = await update(many, 1, source)
  assert.notEqual(token(revisited), oldest)
  assert.equal(token(held), oldest)
  assert(live.has(oldest), 'eviction must not release a still-published product')
  drop(held)
  for (let i = 0; i < 100 && live.has(oldest); i++) await new Promise(resolve => setTimeout(resolve, 5))
  assert(!live.has(oldest))
}
;(async () => {
  try { await run() } finally { for (const h of [...owned].reverse()) drop(h) }
  for (let i = 0; i < 100 && live.size; i++) await new Promise(resolve => setTimeout(resolve, 10))
  assert.equal(live.size, 0)
  assert.equal(releases.length, serial, 'each factory must be released exactly once')
  console.log('Cached image reuse, invalidation, retries, eviction and release passed')
})().catch(error => { console.error(error); process.exitCode = 1 })
