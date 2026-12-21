// Execute SDK-transpiled adapter state against the real C++/NAPI bridge.
// This does not instantiate ArkUI or verify GPU output on HarmonyOS.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
async function main() {
  if (process.argv[2] !== '--sdk' || !process.argv[3]) throw new Error('Pass --sdk /path/to/sdk');
  assert(process.env.MARKLINE_TEST_NAPI, 'Real native bridge required');
  const ts = require(path.join(path.resolve(process.argv[3]), 'ets/build-tools/ets-loader/node_modules/typescript'));
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'markline-playback-state-'));
  let engine;
  const documents = [];
  try {
    const moduleDir = path.join(temp, 'node_modules/libmarkline.so');
    fs.mkdirSync(moduleDir, {recursive:true});
    fs.writeFileSync(path.join(moduleDir,'index.js'), `module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI)});`);
    for (const name of ['Markline','PlaybackState']) {
      const file = path.resolve(__dirname, `../src/main/ets/${name}.ets`);
      const result = ts.transpileModule(fs.readFileSync(file,'utf8'), {fileName:file,reportDiagnostics:true,
        compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}});
      assert(!result.diagnostics.some(d => d.category === ts.DiagnosticCategory.Error));
      fs.writeFileSync(path.join(temp,`${name}.js`),result.outputText);
    }
    const {MarklineEngine} = require(path.join(temp,'Markline.js'));
    const {PlaybackState,playbackClipPath} = require(path.join(temp,'PlaybackState.js'));
    const font = fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'));
    assert(process.env.MARKLINE_TEST_FALLBACK_FONT, 'Unicode fallback font required');
    engine = await MarklineEngine.create([{family:'Body',data:font},
      {family:'Symbols',data:fs.readFileSync(process.env.MARKLINE_TEST_FALLBACK_FONT)}]);
    const source = 'A café café mixed text. '.repeat(30) + '\n\n```json\n{"key":123}\n```\n';
    const doc = await engine.build(source,{width:240,fontFamily:'Body'}); documents.push(doc);
    const paint = await doc.preparePaint(0xff1f2937,true);
    assert(paint.playbackPrepared && paint.blocks.length === 1);
    assert(paint.blocks[0].bodyBackground !== null);
    assert(paint.blocks[0].body.resources.length > 0);
    const state = () => {const s=new PlaybackState();s.bind(paint.source,paint.height);s.configure(true,false,60,true);return s;};
    const atRate = hz => {
      const s=state(); s.step(0);
      for (let i=1;i<=hz;i++) s.step(i*1e9/hz);
      s.step(1.01e9); return s.frame;
    };
    assert.equal(atRate(60).sourceEnd,atRate(120).sourceEnd);
    assert.equal(atRate(60).text,atRate(120).text);
    const s=state(); s.step(0); const initial=s.frame;
    assert.equal(s.step(1e6),false); assert.equal(s.frame,initial);
    s.step(1e8); assert(s.frame.sourceEnd>0);
    s.configure(true,true,60,true); const frozen=s.frame;
    assert.equal(s.step(20e9),false); assert.equal(s.frame,frozen);
    s.configure(true,false,60,true); assert.equal(s.step(21e9),false);
    s.configure(false,false,60,true); assert.equal(s.step(30e9),false);
    s.configure(true,false,60,true); assert.equal(s.step(31e9),false);
    const baseline=state();baseline.step(0);baseline.step(0.15e9);
    const stalled=state();stalled.step(0);stalled.step(20e9);
    assert.equal(stalled.frame.sourceEnd,baseline.frame.sourceEnd);
    assert.throws(()=>s.configure(true,false,NaN,true),/rate/);
    assert.equal(s.step(NaN),false);
    const longer=await engine.build(source+'\n\nAn appended paragraph.',{width:240,fontFamily:'Body'}); documents.push(longer);
    await longer.preparePlayback();
    const oldSource=s.frame.sourceEnd, oldHeight=s.height;
    s.bind(longer,longer.info.height);
    assert(s.frame.sourceEnd>=oldSource);assert(s.height>=oldHeight);
    const hiddenText=state();hiddenText.configure(true,false,60,false);
    assert.equal(hiddenText.frame.text,'');
    assert.equal(playbackClipPath(new Float64Array([100,200,20,10]),100,200,40,30,3),'M0 0H60V30H0Z');
    assert.equal(playbackClipPath(new Float64Array([90,190,100,100]),100,200,40,30,2),'M0 0H80V60H0Z');
    assert.equal(playbackClipPath(new Float64Array([0,0,1,1]),100,200,40,30,2),'M0 0L0 0Z');
    assert.throws(()=>playbackClipPath(new Float64Array(3),0,0,1,1,1),/geometry/);
    assert.throws(()=>playbackClipPath(new Float64Array(),0,0,1,1,0),/geometry/);
    s.clear();assert.equal(s.running,false);assert.equal(s.frame,null);
    paint.dispose();
    console.log('Playback state passed: real native layers, 60/120 Hz, pause/background, stall cap, source resume, accessibility prefix, pixel clip coordinates');
  } finally {
    for(const doc of documents) doc.dispose();
    engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});
  }
}
main().catch(error=>{console.error(error);process.exitCode=1;});
