const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI);
const root=path.resolve(__dirname,'../../../..');
(async()=>{
  const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.join(root,'sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  let next=1,prepares=0;
  const tokens=new Set(),pending=new Map();
  function finish(event,size,markdownRect) {
    const token=next++;tokens.add(token);
    api.completeCustomElement(event,0,{status:0,presentation:1,productToken:token,size,markdownRect});
  }
  let measurement=1;
  function dispatch(handle,event) {
    if(event.operation===3){assert(tokens.delete(event.productToken));return;}
    if(event.operation===2){const value=pending.get(event.measureId);assert(value);pending.delete(event.measureId);assert.equal(event.measureStatus,0);
      finish(value.handle,{width:value.width,height:event.measureHeight+20,depth:0},{x:10,y:10,width:value.width-20,height:event.measureHeight});return;}
    if(event.operation===0){api.completeCustomElement(handle,0,{handled:1,markdownIdentifier:'body',markdownSource:'Nested **body** <badge alt="Nested"/>'});return;}
    prepares++;
    assert.equal(event.context.rasterScale,2);assert.equal(event.context.foreground,0xff123456);
    if(event.request.structure===2){const id=measurement++;pending.set(id,{handle,width:event.context.maxWidth});api.measureCustomElement(handle,id,event.context.maxWidth-20);}
    else finish(handle,{width:32,height:12,depth:4});
  }
  const options={width:240,rasterScale:2,foregroundColor:0xff123456,customElements:[
    {kind:0,structure:2,tag:'card',flags:1,dispatch},
    {kind:0,structure:0,tag:'badge',flags:0,dispatch},
  ]};
  // Malformed products still release an already-transferred factory token.
  let failedReleased=false;
  const failed=await api.build(engine,'Before <broken alt="Readable"/> after',{width:240,customElements:[{
    kind:0,structure:0,tag:'broken',flags:0,dispatch:(handle,event)=>{
      if(event.operation===3){failedReleased=true;return;}
      assert.throws(()=>api.completeCustomElement(handle,0,{status:0,presentation:1,productToken:991,size:{width:NaN,height:20,depth:0}}),/finite/);
    }
  }]});
  assert.equal(api.customElementHosts(failed).length,0);api.dispose(failed);
  for(let i=0;i<100&&!failedReleased;i++)await new Promise(r=>setTimeout(r,10));
  assert(failedReleased);
  const doc=await api.build(engine,'Before\n\n<card>opaque</card>\n\nAfter',options);
  assert.equal(api.customElementHosts(doc).length,2);
  assert(api.documentInfo(doc,false).text.includes('Nested body'));
  const narrow=await api.relayout(doc,180);
  const card=api.customElementHosts(narrow).find(v=>v.request.tag==='card');
  assert.equal(card.rect.width,180);assert.equal(card.markdownRect.width,160);
  assert.equal(api.customElementHosts(doc).find(v=>v.request.tag==='card').rect.width,240);
  const plan=await api.preparePaint(narrow,-1,false,0xff123456,0);
  api.dispose(engine);api.dispose(doc);api.dispose(narrow);
  assert(tokens.size>0);api.dispose(plan);
  for(let i=0;i<100&&tokens.size;i++)await new Promise(r=>setTimeout(r,10));
  assert.equal(tokens.size,0);assert(prepares>=4);
  console.log('CustomElement Native API: nested async measurement, frozen geometry, retained plan and product release passed');
})().catch(error=>{console.error(error);process.exitCode=1;});
