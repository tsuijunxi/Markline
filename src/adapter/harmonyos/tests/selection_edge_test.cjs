// Exercise actual SDK-transpiled edge timing/coordinates with a numerical scroll
// host. This proves the controller contract, not ArkUI gestures or rendering.
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
assert(process.argv[2]==='--sdk'&&process.argv[3]);
const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
const source=path.resolve(__dirname,'../src/main/ets/SelectionEdgeScroll.ets');
const result=ts.transpileModule(fs.readFileSync(source,'utf8'),{fileName:source,reportDiagnostics:true,
 compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS}});
assert(!result.diagnostics.some(d=>d.category===ts.DiagnosticCategory.Error));
const directory=fs.mkdtempSync(path.join(os.tmpdir(),'markline-selection-edge-'));
try{
 const file=path.join(directory,'edge.cjs');fs.writeFileSync(file,result.outputText);
 const {SelectionEdgeScroll}=require(file);
 const fixture=(initial=0)=>{
  const value={offset:initial,calls:0,allowed:true};
  value.host={viewport:()=>new Float64Array([0,value.offset,240,180]),scrollBy:delta=>{
   value.calls++;if(!value.allowed)return false;
   const next=Math.min(1820,Math.max(0,value.offset+delta));
   if(next===value.offset)return false;value.offset=next;return true;
  }};return value;
 };
 const atRate=hz=>{
  const f=fixture(),edge=new SelectionEdgeScroll();edge.update(f.host,20,179,2000);edge.step(0);
  for(let i=1;i<=hz;i++){
   // Pointer events during continuous dragging must not reset elapsed time.
   edge.update(f.host,20,f.offset+179,2000);edge.step(i*1e9/hz);
  }
  return f.offset;
 };
 assert(Math.abs(atRate(60)-atRate(120))<1e-7);assert(Math.abs(atRate(60)-345)<1e-7);
 const f=fixture(),edge=new SelectionEdgeScroll();edge.update(f.host,20,179,2000);
 assert.equal(edge.step(0),null);assert.equal(f.calls,0);
 const point=edge.step(20e9);assert(Math.abs(f.offset-17.25)<1e-7);assert.equal(point[1],179+f.offset);
 const calls=f.calls;edge.stop();assert.equal(edge.step(30e9),null);assert.equal(f.calls,calls);
 edge.update(f.host,20,f.offset+179,2000);edge.step(100e9);assert.equal(f.calls,calls);
 edge.step(100.01e9);assert(Math.abs(f.offset-20.7)<1e-6);
 const up=fixture(200),upEdge=new SelectionEdgeScroll();upEdge.update(up.host,10,201,2000);upEdge.step(0);
 for(let i=1;i<=120;i++)upEdge.step(i*1e9/120);
 assert.equal(up.offset,0);assert.equal(upEdge.running,false);
 const blocked=fixture();blocked.allowed=false;const blockedEdge=new SelectionEdgeScroll();
 blockedEdge.update(blocked.host,20,179,2000);blockedEdge.step(0);blockedEdge.step(1e8);
 assert.equal(blockedEdge.running,false);assert.equal(blocked.calls,1);blockedEdge.step(2e8);assert.equal(blocked.calls,1);
 for(const offset of [0,1820]){
  const bound=fixture(offset),b=new SelectionEdgeScroll();b.update(bound.host,20,offset+(offset===0?0:180),2000);
  assert.equal(b.running,false);b.step(0);b.step(1e9);assert.equal(bound.calls,0);
 }
 const deferred=fixture();let queued=0;deferred.host.scrollBy=delta=>{queued+=delta;return true;};
 const delayed=new SelectionEdgeScroll();delayed.update(deferred.host,20,179,2000);delayed.step(0);
 assert.equal(delayed.step(1e8),null,'Uncommitted offsets must not be predicted');
 deferred.offset+=queued;queued=0;
 assert.equal(delayed.step(1e8)[1],179+deferred.offset);assert.equal(queued,0,'Repeated timestamps must not double scroll');
 const invalid=new SelectionEdgeScroll();invalid.update({viewport:()=>new Float64Array(3),scrollBy:()=>{throw Error('invalid viewport scrolled');}},0,0,100);
 assert.equal(invalid.running,false);invalid.update(f.host,NaN,0,2000);assert.equal(invalid.running,false);
 assert.equal(edge.step(NaN),null);assert.equal(edge.step(-1),null);
 console.log('Selection edge passed: 60/120 Hz, continuous moves, stall cap, stop/resume, bounds/physics and committed-coordinate projection');
}finally{fs.rmSync(directory,{recursive:true,force:true});}
