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
    for (const name of ['Markline','NativeDrawing','PlaybackState']) {
      const file = path.resolve(__dirname, `../src/main/ets/${name}.ets`);
      const result = ts.transpileModule(fs.readFileSync(file,'utf8'), {fileName:file,reportDiagnostics:true,
        compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}});
      assert(!result.diagnostics.some(d => d.category === ts.DiagnosticCategory.Error));
      fs.writeFileSync(path.join(temp,`${name}.js`),result.outputText);
    }
    require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
  const {MarklineEngine} = require(path.join(temp,'Markline.js'));
    const {PlaybackState,playbackClipPath,hostedPlaybackFrame,attachmentClips} = require(path.join(temp,'PlaybackState.js'));
    const font = fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'));
    assert(process.env.MARKLINE_TEST_FALLBACK_FONT, 'Unicode fallback font required');
    engine = await MarklineEngine.create([{family:'Body',data:font},
      {family:'Symbols',data:fs.readFileSync(process.env.MARKLINE_TEST_FALLBACK_FONT)}]);
    const source = 'A café café mixed text. '.repeat(30) + '\n\n```json\n{"key":123}\n```\n';
    const doc = await engine.build(source,{width:240,fontFamily:'Body'}); documents.push(doc);
    const paint = await doc.preparePaint(0xff1f2937,true);
    assert(paint.playbackPrepared && paint.blocks.length === 1);
    assert(paint.blocks[0].bodyBackground !== null);
    assert(paint.blocks[0].body); // Host verifies ownership/state, not Native Drawing.
    // A global cursor change outside this block must not invalidate its view.
    const bounds=new Float64Array([10,100,400,80]);
    const global={...paint.source.playbackFrame(0),complete:false,clips:new Float64Array([0,0,500,90]),chromeClips:new Float64Array(),activeBlock:''};
    const before=hostedPlaybackFrame(global,'code',bounds,null);
    assert.equal(before.clips.length,0);
    const waiting=hostedPlaybackFrame({...global,progress:99,clips:new Float64Array([0,0,500,95])},'code',bounds,before);
    assert.equal(waiting,before);
    const partial=hostedPlaybackFrame({...global,clips:new Float64Array([0,0,500,130])},'code',bounds,before);
    assert.notEqual(partial,before);assert.deepEqual(Array.from(partial.clips),[10,100,400,30]);
    const done=hostedPlaybackFrame({...global,clips:new Float64Array([0,0,500,180])},'code',bounds,partial);
    assert.deepEqual(Array.from(done.clips),Array.from(bounds));
    assert.equal(hostedPlaybackFrame({...global,clips:new Float64Array([0,0,500,600])},'code',bounds,done),done);
    // Plain completed blocks need no new clip after another packet arrives.
    const covered = {...global, clips:new Float64Array([0,0,500,180])};
    assert.equal(hostedPlaybackFrame(covered,'code',bounds,partial,true),null);
    assert.equal(hostedPlaybackFrame({...covered, clips:new Float64Array([0,0,409,180])},'code',bounds,partial,true).clips[2],399);
    assert.equal(hostedPlaybackFrame({...covered, clips:new Float64Array([0,0,500,179])},'code',bounds,partial,true).clips[3],79);
    const active = {...covered, activeBlock:'code', chromeClips:new Float64Array([10,100,400,30])};
    assert.equal(hostedPlaybackFrame(active,'code',bounds,done,true).chromeClips[3],30);
    const chrome=hostedPlaybackFrame({...global,activeBlock:'code',clips:new Float64Array([10,100,30,20]),chromeClips:new Float64Array([10,100,400,30])},'code',bounds,done);
    assert.deepEqual(Array.from(chrome.clips),[10,100,30,20]);
    assert.deepEqual(Array.from(chrome.chromeClips),[10,100,400,30]);
    // Preserve offscreen horizontal content so scrolling never cuts revealed text.
    assert.deepEqual(Array.from(hostedPlaybackFrame({...global,clips:new Float64Array([350,100,40,20])},'code',bounds,null).clips),[350,100,40,20]);
    assert.equal(hostedPlaybackFrame({...global,complete:true},'code',bounds,done),null);
    assert.equal(hostedPlaybackFrame(null,'code',bounds,done),null);

    const clipped = (f,old=null) => attachmentClips(f,10,100,400,80,old);
    const hidden = clipped(global);
    assert.equal(hidden.length,0);
    assert.equal(clipped(global,hidden),hidden);
    const slice = clipped({...global,clips:new Float64Array([0,0,500,130])},hidden);
    assert.deepEqual(Array.from(slice),[10,100,400,30]);
    assert.equal(clipped({...active,clips:new Float64Array([0,0,500,130])},slice),slice);
    assert.equal(clipped({...global,complete:true},slice),null);
    assert.equal(clipped({...covered,activeBlock:''}),null);
    assert.equal(clipped(null,slice),null);
    assert.equal(clipped({...global,clips:new Float64Array([5,5,1,1,10,100,400,80])}),null);
    const state = () => {const s=new PlaybackState();s.bind(paint);s.configure(true,false,60,true);return s;};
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
    const appended = await longer.preparePaint(0xff1f2937,true,paint);
    s.bind(appended);
    assert(s.frame.sourceEnd>=oldSource);assert(s.height>=oldHeight);
    // The native root and the public callback consume the same viewport.
    const viewport = state();
    assert.equal(viewport.height, 0);
    viewport.step(0);
    viewport.step(1e8);
    assert.equal(viewport.height, viewport.frame.contentHeight);
    assert(viewport.height > 0 && viewport.height < paint.height);
    const pausedHeight = viewport.height;
    viewport.configure(true, true, 60, true);
    viewport.bind(appended);
    assert.equal(viewport.height, Math.max(pausedHeight, viewport.frame.contentHeight));
    assert.equal(viewport.step(2e9), false);
    viewport.configure(true, false, 10000, false);
    for (let i=0; i<32 && viewport.running; i++) viewport.step(3e9 + i * 1e8);
    assert(viewport.frame.complete);
    assert.equal(viewport.height, appended.height);
    viewport.bind(paint); // shorter replacement must not inherit the old floor
    assert.equal(viewport.height, 0);
    viewport.clear();
    assert.equal(viewport.height, 0);
    // An append can arrive after native-only ticks with no ArkTS publication.
    const silent = state();
    const binding = require(process.env.MARKLINE_TEST_NAPI);
    binding.stepPlayback(silent.handle, 0, 60, [], false);
    binding.stepPlayback(silent.handle, 150000000, 60, [], false);
    const advanced = binding.copyPlaybackFrame(silent.handle);
    assert(advanced.sourceEnd > silent.tick.sourceEnd);
    silent.bind(appended);
    assert(silent.frame.sourceEnd >= advanced.sourceEnd);
    assert(silent.height >= advanced.contentHeight);
    silent.clear();
    const hiddenText=state();hiddenText.configure(true,false,60,false);
    assert.equal(hiddenText.frame.text,'');
    assert.equal(playbackClipPath(new Float64Array([100,200,20,10]),100,200,40,30,3),'M0 0H60V30H0Z');
    assert.equal(playbackClipPath(new Float64Array([90,190,100,100]),100,200,40,30,2),'M0 0H80V60H0Z');
    assert.equal(playbackClipPath(new Float64Array([0,0,1,1]),100,200,40,30,2),'M0 0L0 0Z');
    assert.throws(()=>playbackClipPath(new Float64Array(3),0,0,1,1,1),/geometry/);
    assert.throws(()=>playbackClipPath(new Float64Array(),0,0,1,1,0),/geometry/);
    const refill = state();
    assert.equal(refill.needsBuild(0.5), false);
    refill.configure(true, true, 60, true); assert.equal(refill.needsBuild(1000), false);
    refill.configure(false, false, 60, true); assert.equal(refill.needsBuild(1000), false);
    refill.configure(true, false, 60, true); assert.equal(refill.needsBuild(1000), true);
    // The budget query must not reveal any extra glyphs itself.
    assert.equal(refill.frame.progress, 0);
    refill.clear();
    s.clear();assert.equal(s.running,false);assert.equal(s.frame,null);
    appended.dispose();paint.dispose();
    console.log('Playback state passed: real native layers, 60/120 Hz, pause/background, stall cap, source resume, accessibility prefix, pixel clip coordinates');
  } finally {
    for(const doc of documents) doc.dispose();
    engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});
  }
}
main().catch(error=>{console.error(error);process.exitCode=1;});
