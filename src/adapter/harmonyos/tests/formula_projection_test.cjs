// Run with the host NAPI bridge and the OpenHarmony SDK compiler.
'use strict'
const assert = require('node:assert/strict')
const fs = require('node:fs')
const os = require('node:os')
const path = require('node:path')
assert(process.argv[2] === '--sdk' && process.argv[3])
const ts = require(path.resolve(process.argv[3], 'ets/build-tools/ets-loader/node_modules/typescript'))
const api = require(process.env.MARKLINE_TEST_NAPI)

async function run() {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'markline-formula-'))
  const owned = []
  const keep = value => { owned.push(value); return value }
  try {
    const proxy = path.join(temp, 'node_modules/libmarkline.so')
    fs.mkdirSync(proxy, {recursive:true})
    fs.writeFileSync(path.join(proxy, 'index.js'), 'module.exports = require(process.env.MARKLINE_TEST_NAPI)')
    require('./custom_element_fixtures.cjs').transpileElements(ts, temp)
    const C = require(path.join(temp, 'CustomElement.js'))
    const font = path.resolve(__dirname, '../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf')
    const engine = keep(await api.createEngine([{family:'Body', data:fs.readFileSync(font)}]))
    const provider = new C.CustomElementProvider(() => new C.CustomElementPreparation(C.CustomElementStatus.Ready,
      C.PreparedCustomElement.hostedView({width:42, height:18, depth:3}, () => { throw Error('Unexpected mount') })))
    const options = registration => C.customElementOptions({width:240, enableMath:true, customElements:[registration]})
    const stream = keep(await api.createStream(engine, options(C.CustomElementRegistration.cachedLatex(provider))))
    const update = async (op, text) => keep((await api.update(stream, op, text)).document)
    const text = 'Before $x+1$ after.\n\n'
    const first = await update(0, text)
    const hosts = api.customElementHosts(first)
    assert.equal(hosts.length, 1)
    assert(C.isViewportFormula(hosts[0]))
    assert(!C.isViewportFormula({...hosts[0], markdownRect:{x:0, y:0, width:10, height:10}}))
    const second = await update(0, 'Next $y+2$ here.\n\n')
    const next = api.customElementHosts(second, first, hosts)
    assert.equal(next.length, 2)
    assert.equal(next[0], hosts[0])
    assert.deepEqual(next, api.customElementHosts(second))
    assert.notEqual(api.customElementHosts(second)[0], next[0])
    assert.notEqual(api.customElementHosts(second, first, [])[0], next[0])
    for (const source of ['New paragraph.\n\n' + text, text.replace('x+1', 'z+3')]) {
      const changed = await update(1, source)
      const values = api.customElementHosts(changed, first, hosts)
      assert.notEqual(values[0], hosts[0])
      assert.deepEqual(values, api.customElementHosts(changed))
    }
    const plain = keep(await api.build(engine, text, options(C.CustomElementRegistration.latex(provider))))
    assert(!C.isViewportFormula(api.customElementHosts(plain)[0]))
    console.log('Formula projection passed: opt-in, stable prefix, edits, movement and fallback')
  } finally {
    for (const value of owned.reverse()) api.dispose(value)
    fs.rmSync(temp, {recursive:true, force:true})
  }
}
run().catch(error => { console.error(error); process.exitCode = 1 })
