// Real Native API ownership and decisions; not an ArkUI input test.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
(async()=>{
 const engine=await api.createEngine([
  {family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))},
  {family:'Symbols',data:fs.readFileSync(process.env.MARKLINE_TEST_TASK_FONT || (process.platform==='darwin'?'/System/Library/Fonts/Apple Symbols.ttf':'/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'))}
 ]);
 const doc=await api.build(engine,'[Open](https://example.test/event)\n\n- [ ] Pending\n\n![Photo](https://example.test/photo.png)',{width:240,fontFamily:'Body'});
 const next=await api.build(engine,'Replacement.',{width:240,fontFamily:'Body'});
 const events=[];
 try{
  for(const [text,kind] of [['Open',1],['Pending',3]]){
   const rect=(await api.findText(doc,text,true,1))[0].fragments[0].frame;
   const event=api.activate(doc,rect[0]+rect[2]/2,rect[1]+rect[3]/2,-1,0);assert(event);events.push(event);
   const info=api.activationInfo(event);assert.equal(info.kind,kind);assert(info.path.length>0);
   assert.match(info.sequence,/^[1-9][0-9]*$/);assert.match(info.generation,/^[1-9][0-9]*$/);
   for(let disposition=0;disposition<3;disposition++){
    const decision=api.completeActivation(doc,event,disposition);
    assert.equal(decision.status,disposition);assert.equal(decision.shouldExecute,disposition===0);
   }
   const accessible=api.activate(doc,0,0,info.target,1);events.push(accessible);
   assert.equal(api.activationInfo(accessible).origin,1);
  }
  const wrapped=await api.build(engine,'WWWW [WWW x](https://example.test/wrapped) suffix',{width:110,fontFamily:'Body'});
  try {
   const node=api.accessibility(wrapped).find(n=>n.role===5);assert(node);
   const r=node.frame;assert.equal(api.activate(wrapped,r[0]+r[2]/2,r[1]+r[3]/2,-1,1),null);
   const event=api.activateReadingNode(wrapped,node.id);assert(event);events.push(event);
   const info=api.activationInfo(event);assert.equal(info.url,'https://example.test/wrapped');assert.equal(info.origin,1);
   assert.equal(api.activateReadingNode(wrapped,2147483647),null);
   assert.throws(()=>api.activateReadingNode(wrapped,-1),/status/);
  }finally{api.dispose(wrapped);}
  for(const node of api.accessibility(doc).filter(n=>n.role===6||n.role===7)) {
   const event=api.activateReadingNode(doc,node.id);assert(event);events.push(event);
   assert.equal(api.activationInfo(event).kind,node.role===6?2:3);
  }
  const image=api.images(doc)[0].frame;
  const event=api.activate(doc,image[0]+image[2]/2,image[1]+image[3]/2,-1,0);events.push(event);
  assert.equal(api.activationInfo(event).kind,2);
  assert.equal(api.activate(doc,-100,-100,-1,0),null);
  assert.throws(()=>api.activate(doc,NaN,0,-1,0),/status/);
  assert.throws(()=>api.completeActivation(doc,event,3),/status/);
  assert.throws(()=>api.activationInfo(doc),/kind/);
  api.dispose(doc);
  const copied=api.activationInfo(events[0]);assert.equal(copied.url,'https://example.test/event');
  assert.equal(api.completeActivation(next,events[0],0).status,4);
  api.dispose(events[0]);assert.throws(()=>api.activationInfo(events[0]),/Disposed/);
  assert.equal(copied.url,'https://example.test/event');
  console.log('Activation Native API passed: link/image/task, dispositions, target origin, stale events, ownership and invalid input');
 }finally{events.forEach(e=>api.dispose(e));api.dispose(doc);api.dispose(next);api.dispose(engine);}
})().catch(e=>{console.error(e);process.exitCode=1});
