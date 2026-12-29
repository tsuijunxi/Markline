// Exercise ownership and ordering independently of emulator pixel checks.
const assert = require('node:assert/strict')
const path = require('node:path')
const fs = require('node:fs')
assert(process.argv[2] === '--sdk' && process.argv[3])
const ts = require(path.resolve(process.argv[3], 'ets/build-tools/ets-loader/node_modules/typescript'))
const modules = { 'libmarkline.so': {} }
class Node {
  children = []
  commonAttribute = this
  width() { return this }
  height() { return this }
  clip() { return this }
  position(value) { this.coords = value; return this }
  hitTestBehavior() { return this }
  appendChild(c) { assert(!this.children.includes(c)); this.children.push(c) }
  insertChildAfter(c, preceding) {
    assert(!this.children.includes(c))
    assert(preceding === null || this.children.includes(preceding))
    this.children.splice(this.children.indexOf(preceding) + 1, 0, c)
  }
  removeChild(c) { assert(this.children.includes(c)); this.children.splice(this.children.indexOf(c),1) }
  clearChildren() { this.children = [] }
  dispose() { assert(!this.disposed); assert.equal(this.children.length,0); this.disposed = true }
}
class Content {
  addFrameNode(root) { assert(!this.root); this.root = root }
  removeFrameNode(root) { assert.equal(root,this.root); this.root = null }
}
modules['@kit.ArkUI'] = {FrameNode:Node, NodeContent:Content}
function load(name) {
  const source = fs.readFileSync(path.resolve(__dirname,'../src/main/ets/' + name + '.ets'),'utf8')
  const result = ts.transpileModule(source, { compilerOptions: {
    target:ts.ScriptTarget.ES2021, module:ts.ModuleKind.CommonJS, esModuleInterop:true
  } })
  const exports = {}
  new Function('exports','require','HitTestMode',result.outputText)(exports,id=>modules[id] ?? {},{None:0})
  modules['./' + name] = exports
  return exports
}
const custom = load('CustomElement')
let built = 0, disposed = 0
const mount = new custom.CustomElementMountInfo({}, {}, (ui,info) => {
  if (info.productToken === 99) throw Error('Factory failed')
  const node = new Node()
  node.id = info.request.identifier
  built++
  return new custom.CustomElementView(node, () => { node.dispose(); disposed++ })
})
custom.customElementMountInfo = () => mount
const { AttachmentContainer } = load('RenderChildren')
const ui = { vp2px:v => v * 3 }
const item = (identifier,y,revision=0,productToken=1) => ({
  request:{identifier,attributes:{}}, size:{width:40,height:30,depth:0},
  rect:{x:12,y,width:40,height:30}, markdownRect:{x:0,y:0,width:0,height:0}, revision,productToken
})
const deck = new AttachmentContainer()
const apply = list => deck.reconcile(ui,list,[],[],{},2,3)
const ids = () => deck.content.root.children.map(node => node.children[0].id)
apply([item('a',4),item('b',5)])
const [a,b] = deck.content.root.children
apply([item('b',12,0,2),item('c',16),item('a',24)])
assert.deepEqual(ids(),['b','c','a'])
assert.equal(deck.content.root.children[0],b)
assert.equal(deck.content.root.children[2],a)
assert.deepEqual(a.coords,{x:10,y:21})
assert.equal(built,3)
assert.equal(disposed,0)
apply([item('b',12,1),item('a',24)])
assert.equal(b.disposed,true)
assert.equal(disposed,2)
assert.equal(built,4)
assert.throws(()=>apply([item('d',4),item('e',6,0,99)]),/Factory failed/)
assert.deepEqual(ids(),['b','a'])
assert.equal(disposed,3)
apply([])
assert.deepEqual(ids(),[])
deck.clear()
deck.clear()
assert.equal(built,disposed)
assert.equal(deck.content.root,null)
console.log('Child insertion, reorder, movement, revision, release and failed factory passed')
