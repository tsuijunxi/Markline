// SDK-transpiled public stream with actual Native API workers, not an ArkUI test.
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
(async()=>{
 assert(process.argv[2]==='--sdk'&&process.argv[3]);
 const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
 const temp=fs.mkdtempSync(path.join(os.tmpdir(),'markline-stream-state-'));
 let engine,stream,cancelled;const documents=[];
 try{
  const proxy=path.join(temp,'node_modules/libmarkline.so');fs.mkdirSync(proxy,{recursive:true});
  fs.writeFileSync(path.join(proxy,'index.js'),`module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI||'/private/tmp/markline_napi.node')});`);
  const nativeDrawingFile=path.resolve(__dirname,'../src/main/ets/NativeDrawing.ets');
  fs.writeFileSync(path.join(temp,'NativeDrawing.js'),ts.transpileModule(fs.readFileSync(nativeDrawingFile,'utf8'),{
   compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}}).outputText);
  const file=path.resolve(__dirname,'../src/main/ets/Markline.ets');
  const output=ts.transpileModule(fs.readFileSync(file,'utf8'),{fileName:file,reportDiagnostics:true,
   compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}});
  assert(!output.diagnostics.some(d=>d.category===ts.DiagnosticCategory.Error));fs.writeFileSync(path.join(temp,'Markline.js'),output.outputText);
  require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
  const {MarklineEngine,MarklineStreamSchedulingPolicy,MarklineStreamRenderStatus}=require(path.join(temp,'Markline.js'));
  engine=await MarklineEngine.create([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  stream=await engine.createStream({width:240});assert.equal(stream.schedulingPolicy,MarklineStreamSchedulingPolicy.PlaybackBuffered);
  assert.equal(stream.preparesPlayback,false);
  // Same scheduling, different index policy. Replacing declarations rebuilds
  // the native context. Compare the cursor and clip rectangles after each step.
  const eager=await engine.createStream({width:240},MarklineStreamSchedulingPolicy.PlaybackBuffered,undefined,true);
  const lazy=await engine.createStream({width:240});
  try {
   assert.equal(eager.preparesPlayback,true);
   for(const update of [
    s=>s.append('# Title\n\nStable block.\n\nLast'),
    s=>s.append(' line.'),
    s=>s.updateCustomElements([]),
    s=>s.append('\n\nAnother tail.'),
    s=>s.replace('New text.'),
    s=>s.finish()
   ]){
    const pair=await Promise.all([update(eager),update(lazy)]);
    for(const u of pair){assert(u.published);documents.push(u.document);}
    const [a,b]=pair.map(u=>u.document);
    const end=b.advancePlayback(0,1e6);
    assert(end>0);
    assert.equal(a.advancePlayback(0,1e6),end);
    for(const progress of [0,end*0.5,end])assert.deepEqual(a.playbackFrame(progress),b.playbackFrame(progress));
   }
  }finally{eager.dispose();lazy.dispose();}
  stream.setBuildDemand(false);
  const first=await stream.append('Alpha.');assert(first.published);documents.push(first.document);
  const older=stream.append(' More.');const newer=stream.append(' More.');
  const skipped=await older;assert.equal(skipped.status,MarklineStreamRenderStatus.Stale);assert.equal(skipped.document,null);
  stream.setBuildDemand(true);
  const current=await newer;assert(current.published);documents.push(current.document);assert.equal(current.document.source,'Alpha. More. More.');
  stream.setBuildDemand(false);const held=stream.append(' Final.');
  const final=await stream.finish();assert(final.published&&final.finalUpdate);documents.push(final.document);
  assert.equal((await held).status,MarklineStreamRenderStatus.Stale);
  const full=await engine.build('Alpha. More. More. Final.',{width:240});documents.push(full);
  assert.deepEqual(final.document.info,full.info);stream.dispose();assert.equal(first.document.source,'Alpha.');
  await assert.rejects(stream.append('closed'),/closed/);
  cancelled=await engine.createStream({width:240});
  const original=await cancelled.append('First.');documents.push(original.document);
  cancelled.setBuildDemand(false);const pending=cancelled.append(' Paused.');cancelled.cancel();
  const stale=await pending;assert.equal(stale.status,MarklineStreamRenderStatus.Stale);assert.equal(stale.document,null);
  assert.equal(original.document.info.text,'First.');
  assert.throws(()=>cancelled.setBuildDemand(true),/disposed/);
  const C=require(path.join(temp,'CustomElement.js')),card=require('./custom_element_fixtures.cjs').publicCard;
  const cardSource='Before.\n\n<business-card id="trip">\nopaque\n</business-card>\n\nAfter.';
  const initial={tag:'business-card',key:'trip',markdown:'Original body.'};
  const changed={tag:'business-card',key:'trip',markdown:'Changed body.'};
  const cards=await engine.createStream({width:240,customElements:[card(C,initial)]});
  try {
   const original=await cards.append(cardSource);documents.push(original.document);
   cards.setBuildDemand(false);const held=cards.append('\n\nHeld source.');
   const updated=await cards.updateCustomElements([card(C,changed)]);documents.push(updated.document);
   assert.equal((await held).status,MarklineStreamRenderStatus.Stale);assert(updated.published);
   assert.equal(updated.document.source,cardSource+'\n\nHeld source.');
   assert(updated.document.info.text.includes('Changed body.'));assert(original.document.info.text.includes('Original body.'));
   const missing=await cards.updateCustomElements([card(C,{...changed,key:'missing'})]);documents.push(missing.document);assert.equal(missing.document.customElements().length,0);
   const restored=await cards.updateCustomElements([card(C,changed)]);documents.push(restored.document);cards.setBuildDemand(true);
   const recovered=await cards.append(' Recovered.');assert(recovered.published);documents.push(recovered.document);
   assert(recovered.document.info.text.includes('Changed body.'));
   const finished=await cards.finish();assert(finished.published);documents.push(finished.document);
  } finally {cards.dispose();}
  const coalesced=await engine.createStream({width:240},MarklineStreamSchedulingPolicy.Coalesced,100);
  try {
   const first=await coalesced.append('First.');documents.push(first.document);coalesced.setBuildDemand(false);
   const older=coalesced.append(' A.');const latest=coalesced.append(' B.');
   const last=await latest;assert(last.published);documents.push(last.document);assert.equal(last.document.source,'First. A. B.');
   const earlier=await older;if(earlier.document)documents.push(earlier.document);
   const final=await coalesced.finish();documents.push(final.document);assert(final.published);
  } finally {coalesced.dispose();}
  console.log('Public stream state passed: buffered input, core decisions, finish bypass, immutable documents and cancellation');
 }finally{for(const document of documents)document?.dispose();stream?.dispose();cancelled?.dispose();engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});}
})().catch(error=>{console.error(error);process.exitCode=1});
