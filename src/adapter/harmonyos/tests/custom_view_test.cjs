// Public SDK-transpiled API with actual native workers; no ArkUI runtime claim.
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
(async()=>{
 assert(process.argv[2]==='--sdk'&&process.argv[3]);
 const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
 const temp=fs.mkdtempSync(path.join(os.tmpdir(),'markline-custom-view-'));const documents=[];let engine,paint,stream;
 try {
  const proxy=path.join(temp,'node_modules/libmarkline.so');fs.mkdirSync(proxy,{recursive:true});
  fs.writeFileSync(path.join(proxy,'index.js'),`module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI||'/private/tmp/markline_napi.node')});`);
  const nativeDrawingFile=path.resolve(__dirname,'../src/main/ets/NativeDrawing.ets');
  fs.writeFileSync(path.join(temp,'NativeDrawing.js'),ts.transpileModule(fs.readFileSync(nativeDrawingFile,'utf8'),{
   compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}}).outputText);
  const file=path.resolve(__dirname,'../src/main/ets/Markline.ets');
  const result=ts.transpileModule(fs.readFileSync(file,'utf8'),{fileName:file,reportDiagnostics:true,
   compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}});
  assert(!result.diagnostics.some(d=>d.category===ts.DiagnosticCategory.Error));fs.writeFileSync(path.join(temp,'Markline.js'),result.outputText);
  const {MarklineEngine}=require(path.join(temp,'Markline.js'));
  engine=await MarklineEngine.create([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  const prefix='Before <badge id="sku"';
  const suffix=' title="Offer" data-role="stripped" alt="Badge"/> after.\n\n| A | B |\n|---|---|\n| Cell | <badge id="sku" alt="Table badge"/> |\n';
  const source=prefix+suffix,definition={tag:'badge',key:'sku',width:64,height:18,depth:6};
  const pending=engine.build(source,{width:240,customViews:[definition]});definition.width=120;
  const doc=await pending;documents.push(doc);const views=doc.customViews();assert.equal(views.length,2);
  assert.equal(views[0].frame[2],64);assert.equal(views[0].frame[3],24);
  assert(Math.abs(views[0].baseline-views[0].frame[1]-18)<.001);
  assert.equal(views[0].attributes.title,'Offer');assert.equal(views[0].attributes['data-role'],undefined);
  assert.equal(views[0].block,'');assert(views[1].block);assert.notEqual(views[0].id,views[1].id);
  paint=await doc.preparePaint(0xff111111,true);assert.equal(paint.customViews.length,2);assert(paint.main); // Opaque native paint; target Drawing is checked on the emulator.
  assert.deepEqual(paint.mainCustomViews,paint.customViews.filter(view=>view.block===''));
  for(const block of paint.blocks){
   assert.deepEqual(block.customViews,paint.customViews.filter(view=>view.block===block.info.id));
   assert.deepEqual(block.images,paint.images.filter(image=>image.block===block.info.id));
   assert.deepEqual(block.readingNodes,paint.readingNodes.filter(node=>node.block===block.info.id&&node.label.length>0&&node.role!==6&&node.role!==14));
  }

  const rebuilt=await doc.rebuildResources();documents.push(rebuilt);assert.deepEqual(rebuilt.customViews(),views);
  const narrow=await doc.relayoutToWidth(180);documents.push(narrow);
  definition.width=64;
  const full=await engine.build(source,{width:180,customViews:[definition]});documents.push(full);assert.deepEqual(narrow.customViews(),full.customViews());
  const streamPending=engine.createStream({width:240,customViews:[definition]});definition.height=80;
  stream=await streamPending;
  const first=await stream.append(prefix);documents.push(first.document);assert(!first.document.info.text.includes('<badge'));
  const next=await stream.append(suffix);documents.push(next.document);assert.deepEqual(next.document.customViews(),views);
  const updated=await stream.updateContainers([]);documents.push(updated.document);assert.deepEqual(updated.document.customViews(),views);
  const final=await stream.finish();documents.push(final.document);stream.dispose();assert.deepEqual(final.document.customViews(),views);
  views[0].frame[0]=999;views[0].attributes.title='mutated';
  assert.notEqual(doc.customViews()[0].frame[0],999);assert.equal(doc.customViews()[0].attributes.title,'Offer');
  for(const width of [-1,NaN,32769])await assert.rejects(engine.build('x',{width:240,customViews:[{...definition,width}]}));
  await assert.rejects(engine.build('x',{width:240,customViews:[definition,definition]}));
  await assert.rejects(engine.build('x',{width:240,customViews:[definition],customContainers:[{tag:'badge',key:'sku',markdown:'Body.'}]}));
  const boundary=await engine.createStream({width:240,customViews:[definition]});
  try {
   const quoted=await boundary.append('Before <badge id="sku" title="A > B"');documents.push(quoted.document);
   assert(!quoted.document.info.text.includes('<badge'));assert.equal(quoted.document.customViews().length,0);
   const comparison=await boundary.replace('A < b.');documents.push(comparison.document);assert.equal(comparison.document.info.text,'A < b.');
   const unknown=await boundary.replace('Literal <unknown title="x"');documents.push(unknown.document);assert(unknown.document.info.text.includes('<unknown'));
   const escaped=await boundary.replace('Escaped '+String.fromCharCode(92)+'<badge');documents.push(escaped.document);assert.equal(escaped.document.info.text,'Escaped <badge');
  } finally {boundary.dispose();}
  const calls=[];let fail=false,invalid=false;
  const measured={tag:'badge',key:'sku',measure:(attributes,context)=>{
   assert.equal(attributes.id,'sku');assert(context.fontSize>0);calls.push(context);
   if(fail)throw new Error('business measurement failed');
   const maximum=context.maxWidth>0?context.maxWidth:80;
   return {width:invalid?NaN:maximum/2,height:context.fontSize,depth:3};
  }};
  const measuredDoc=await engine.build(source,{width:240,customViews:[measured]});documents.push(measuredDoc);
  assert(calls.length>0);assert(calls.some(c=>c.maxWidth>0&&c.maxWidth<240));
  const measuredFrame=measuredDoc.customViews()[0].frame.slice();
  assert.equal(measuredFrame[3],19);
  const smaller=await measuredDoc.relayoutToWidth(120);documents.push(smaller);
  assert(smaller.customViews()[0].frame[2]<measuredFrame[2]);
  assert.deepEqual(measuredDoc.customViews()[0].frame,measuredFrame);
  fail=true;await assert.rejects(measuredDoc.relayoutToWidth(90));fail=false;
  invalid=true;await assert.rejects(measuredDoc.relayoutToWidth(90));invalid=false;
  const measuredStream=await engine.createStream({width:240,customViews:[measured]});
  try {
   const appended=await measuredStream.append(source);documents.push(appended.document);
   const declared=await measuredStream.updateContainers([]);documents.push(declared.document);
   const finished=await measuredStream.finish();documents.push(finished.document);
   measuredStream.dispose();
   const retained=await finished.document.relayoutToWidth(100);documents.push(retained);
   assert(retained.customViews()[0].frame[2]<measuredFrame[2]);
   assert.deepEqual(finished.document.customViews()[0].frame,measuredFrame);
  }finally{measuredStream.dispose();}
  const concurrent=await Promise.all(Array.from({length:4},()=>engine.build(source,{width:240,customViews:[measured]})));
  documents.push(...concurrent);assert(concurrent.every(d=>d.customViews()[0].frame[2]===measuredFrame[2]));
  await assert.rejects(engine.build(source,{width:240,customViews:[{tag:'badge',key:'sku',measure:()=>Promise.resolve({width:40,height:20})}]}));
  let cancelled;
  cancelled=await engine.createStream({width:240,customViews:[{tag:'badge',key:'sku',measure:()=>{
   cancelled.dispose();return {width:40,height:20};
  }}]});
  const stopped=await cancelled.append(source);
  assert.equal(stopped.document,null);assert.equal(stopped.published,false);cancelled.dispose();
  // Closing an owning runtime during a measurement must unblock native work.
  const {Worker}=require('node:worker_threads');
  for(const active of [false,true]) {
   const workerCode=`const {parentPort,workerData}=require('node:worker_threads');
    (async()=>{const api=require(workerData.module),fs=require('node:fs');
    const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(workerData.font)}]);
    api.build(engine,'<badge id="x"/>',{width:240,customViews:[{tag:'badge',key:'x',measure:()=>{
      if(workerData.active){parentPort.postMessage('measuring');Atomics.wait(new Int32Array(new SharedArrayBuffer(4)),0,0,10000);}
      return {width:80,height:20};}}]}).catch(()=>{});
    if(!workerData.active){parentPort.postMessage('queued');Atomics.wait(new Int32Array(new SharedArrayBuffer(4)),0,0,10000);}
    })().catch(error=>{throw error});`;
   const worker=new Worker(workerCode,{eval:true,workerData:{active,
    module:process.env.MARKLINE_TEST_NAPI||'/private/tmp/markline_napi.node',
    font:path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf')}});
   let timer;
   try {await Promise.race([
    new Promise((resolve,reject)=>{worker.once('error',reject);worker.once('message',()=>worker.terminate().then(resolve,reject));}),
    new Promise((_,reject)=>{timer=setTimeout(()=>reject(new Error('Measured runtime shutdown hung')),5000);})
   ]);}finally{clearTimeout(timer);worker.unref();}
  }
  console.log('Custom view API passed: baseline, table ownership, sanitized attributes, frozen input, paint/playback, incomplete stream, measured constraints, exception recovery, concurrent worker callbacks, queued/active runtime shutdown and rebuild parity');
 } finally {paint?.dispose();for(const doc of documents)doc?.dispose();stream?.dispose();engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});}
})().catch(error=>{console.error(error);process.exitCode=1});
