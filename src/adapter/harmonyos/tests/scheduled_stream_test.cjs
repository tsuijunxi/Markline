// Real asynchronous Native API builds; no ArkUI widgets are created here.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI||'/private/tmp/markline_napi.node');
(async()=>{
 const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
 const documents=[];let stream,cancelled;
 const own=result=>{if(result.document)documents.push(result.document);return result;};
 try{
  stream=await api.createStream(engine,{width:240});api.configureScheduling(stream,2,80);api.setBuildDemand(stream,false);
  const first=api.submitInput(stream,0,'Alpha.');assert.equal(api.buildDecision(stream).kind,1);
  const initial=own(await api.renderRevision(stream,first));assert.equal(initial.status,0);
  const older=api.submitInput(stream,0,' More.');const newest=api.submitInput(stream,0,' More.');
  assert.equal(api.buildDecision(stream).kind,3);
  const stale=await api.renderRevision(stream,older);assert.equal(stale.status,1);assert.equal(stale.document,null);
  api.setBuildDemand(stream,true);assert.equal(api.buildDecision(stream).kind,1);
  const work=api.renderRevision(stream,newest);
  // Resource.busy protects render workers, but must not reject source/control input.
  const latest=api.submitInput(stream,0,' While building.');api.setBuildDemand(stream,false);
  const intermediate=own(await work);assert([0,1].includes(intermediate.status));
  const current=own(await api.renderRevision(stream,latest));assert.equal(current.status,0);
  assert.equal(api.documentInfo(current.document,true).text,'Alpha. More. More. While building.');
  assert.equal(api.documentInfo(initial.document,true).text,'Alpha.');
  api.submitInput(stream,0,' Final.');assert.equal(api.buildDecision(stream).kind,3);
  const finalRevision=api.submitInput(stream,2,'');assert.equal(api.buildDecision(stream).kind,1);
  assert.throws(()=>api.submitInput(stream,0,'closed'),/status/);
  const final=own(await api.renderRevision(stream,finalRevision));assert.equal(final.status,0);assert(final.finalUpdate);
  // Finish releases the build context. A duplicate revision must be rejected
  // before touching it; the published display document remains usable.
  const duplicate=await api.renderRevision(stream,finalRevision);
  assert.equal(duplicate.status,1);assert.equal(duplicate.document,null);
  const source='Alpha. More. More. While building. Final.';
  const full=await api.build(engine,source,{width:240});documents.push(full);
  assert.deepEqual(api.documentInfo(final.document,false),api.documentInfo(full,false));
  cancelled=await api.createStream(engine,{width:240});api.configureScheduling(cancelled,2,80);
  const revision=api.submitInput(cancelled,0,'Cancelled.');const pending=api.renderRevision(cancelled,revision);
  api.cancelStream(cancelled);
  const discarded=await pending;assert.equal(discarded.status,1);assert.equal(discarded.document,null);
  assert.throws(()=>api.submitInput(cancelled,0,'late'),/status/);
  for(const invalid of [0,-1,1.5,NaN,Infinity,2**64])assert.throws(()=>api.renderRevision(stream,invalid),/range/);
  console.log('Scheduled Native API passed: independent input/control, buffered demand, stale results, finish parity and cancellation before delivery');
 }finally{for(const document of documents)api.dispose(document);if(stream)api.dispose(stream);if(cancelled)api.dispose(cancelled);api.dispose(engine);}
})().catch(error=>{console.error(error);process.exitCode=1});
