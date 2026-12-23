// Tests actual SDK-transpiled geometry, including real native match rectangles.
// This does not instantiate ArkUI components or assert device scrolling.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

async function main() {
  if (process.argv.length !== 4 || process.argv[2] !== '--sdk') throw new Error('Pass --sdk /path/to/openharmony-sdk');
  const sdk = path.resolve(process.argv[3]);
  const ts = require(path.join(sdk, 'ets/build-tools/ets-loader/node_modules/typescript'));
  const source = path.resolve(__dirname, '../src/main/ets/SearchViewport.ets');
  const compiled = ts.transpileModule(fs.readFileSync(source, 'utf8'), {
    fileName: source, reportDiagnostics: true,
    compilerOptions: {target: ts.ScriptTarget.ES2021, module: ts.ModuleKind.CommonJS},
  });
  assert(!compiled.diagnostics.some(d => d.category === ts.DiagnosticCategory.Error));
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'markline-search-viewport-'));
  try {
    const file = path.join(temporary, 'SearchViewport.cjs');
    fs.writeFileSync(file, compiled.outputText);
    const {searchRevealOffset: offset, searchVisibleFrame: visible} = require(file);
    const frame = new Float64Array([10, 100, 240, 150]);
    assert.equal(offset(frame, new Float64Array([510,120,40,18]),600,0,16),300);
    assert.equal(offset(frame, new Float64Array([30,120,30,18]),600,300,16),4);
    assert.equal(offset(frame, new Float64Array([110,120,30,18]),600,0,16),0);
    assert.equal(offset(frame, new Float64Array([110,120,30,18]),120,20,16),0);
    assert.equal(offset(frame, new Float64Array([110,120,400,18]),700,0,16),84);
    const original = new Float64Array([510,120,40,18]);
    const shown = visible(frame,original,300,16,20);
    assert.deepEqual(Array.from(shown),[210,120,40,18]);
    shown[0] = -1;
    assert.deepEqual(Array.from(original),[510,120,40,18]);
    assert.deepEqual(Array.from(visible(frame,new Float64Array([-40,90,400,200]),0,16,20)),[26,120,224,130]);

    assert(process.env.MARKLINE_TEST_NAPI, 'Real native bridge required');
    const api = require(process.env.MARKLINE_TEST_NAPI);
    const font = fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'));
    const engine = await api.createEngine([{family:'Body',data:font}]);
    let document;
    try {
      document = await api.build(engine,
        '| Left | Right |\n|---|---|\n| [needle](https://example.test/left) ' + 'column_'.repeat(50) +
        ' | [needle](https://example.test/right) |', {width:240,fontFamily:'Body'});
      const block = api.blocks(document)[0];
      const matches = await api.findText(document,'needle',true,1000);
      assert.equal(matches.length,2);
      let current = 0;
      for (const index of [1,0]) {
        const fragment = matches[index].fragments[0];
        assert.equal(fragment.block,block.id);
        current = offset(block.frame,fragment.frame,block.contentWidth,current,block.pinnedWidth);
        if (index === 1) assert(current > 0);
        const rect = visible(block.frame,fragment.frame,current,block.pinnedWidth,block.headerHeight);
        assert(rect[2] > 0 && rect[3] > 0);
        assert(rect[0] >= block.frame[0]+block.pinnedWidth);
        assert(rect[0]+rect[2] <= block.frame[0]+block.frame[2]+1e-6);
        const hit = api.hitLink(document,rect[0]+rect[2]/2+current,rect[1]+rect[3]/2);
        assert.equal(hit.url,'https://example.test/' + (index === 1 ? 'right':'left'));
      }
    } finally { if (document) api.dispose(document); api.dispose(engine); }
    console.log('Search viewport geometry passed: bounds, gutters, wide ranges, native table matches and link coordinates');
    console.log('ArkUI scrolling/runtime remains a separate gate.');
  } finally { fs.rmSync(temporary,{recursive:true,force:true}); }
}
main().catch(error => {console.error(error);process.exitCode=1;});
