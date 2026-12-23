// Native transport/geometry verification; does not create an ArkUI widget.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
(async()=>{
 const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
 const source='Before.\n\n<business-card id="trip">\nopaque business content\n</business-card>\n\nAfter.';
 const definition={tag:'business-card',key:'trip',region:'description',markdown:'Inside **body** and [link](https://example.test/card).',chromeInsets:{top:100,left:12,bottom:44,right:12}};
 const original=definition.markdown,options={width:240,fontFamily:'Body',customContainers:[definition]};
 let doc,rebuilt,stream,streamed,paint,event;
 try{
  const pending=api.build(engine,source,options);definition.markdown='Changed after submission';definition.chromeInsets.top=0;
  doc=await pending;
  const card=api.containers(doc)[0];assert(card);assert.equal(card.key,'trip');assert(card.region.endsWith('/description'));
  assert.equal(card.bodyFrame[0],12);assert.equal(card.bodyFrame[1],100);assert.equal(card.bodyFrame[2],216);
  assert.equal(card.frame[3],card.bodyFrame[1]+card.bodyFrame[3]+44);
  const selected=await api.select(doc,0,0,0,0,2,false);
  assert(selected.text.includes('Before.')&&selected.text.includes('Inside body')&&selected.text.includes('After.'));
  assert(!selected.text.includes('opaque business')&&!selected.text.includes('Changed after submission'));
  const match=(await api.findText(doc,'link',true,1))[0].fragments[0].frame;
  event=api.activate(doc,match[0]+match[2]/2,match[1]+match[3]/2,-1,0);
  assert.equal(api.activationInfo(event).url,'https://example.test/card');
  paint=await api.preparePaint(doc,-1,false,0xff111111,0);assert(api.paintData(paint).tags.length>0);
  rebuilt=await api.rebuildResources(doc);assert.deepEqual(api.containers(rebuilt)[0].frame,card.frame);
  definition.markdown=original;definition.chromeInsets.top=100;
  const pendingStream=api.createStream(engine,options);definition.markdown='Changed stream source';
  stream=await pendingStream;const update=await api.update(stream,0,source);api.dispose(update.document);
  const changed={...definition,markdown:'# Updated body\n\nSecond paragraph.',chromeInsets:{top:160,left:12,bottom:44,right:12}};
  const updatePending=api.updateContainers(stream,[changed]);changed.markdown='Mutated after submission';changed.chromeInsets.top=0;
  const updated=await updatePending;
  try {
   assert.equal(updated.finalUpdate,false);assert(updated.revision>update.revision);
   assert.equal(api.containers(updated.document)[0].bodyFrame[1],160);
   assert(api.documentInfo(updated.document,false).text.includes('Updated body'));
   assert.equal(api.documentInfo(updated.document,true).text,source);
   assert.equal(api.containers(doc)[0].bodyFrame[1],100);
   await assert.rejects(api.updateContainers(stream,[{...definition,chromeInsets:{top:-1}}]),/status/);
   await assert.rejects(api.updateContainers(stream,[{...definition,key:'missing'}]),/status/);
   // A rejected update must preserve the previous declarations, and release busy.
   const next=await api.update(stream,0,'\n\nTail.');
   assert(api.documentInfo(next.document,false).text.includes('Updated body'));
   api.dispose(next.document);
  } finally {api.dispose(updated.document);}
  // Restore the original declaration and source before the original parity checks.
  definition.markdown=original;definition.chromeInsets.top=100;
  const restored=await api.updateContainers(stream,[definition]);api.dispose(restored.document);
  const replaced=await api.update(stream,1,source);api.dispose(replaced.document);
  streamed=(await api.update(stream,2,'')).document;
  await assert.rejects(api.updateContainers(stream,[definition]),/status/);
  assert.deepEqual(api.containers(streamed)[0].frame,card.frame);
  assert.deepEqual(api.documentInfo(streamed,false),api.documentInfo(doc,false));
  await assert.rejects(api.build(engine,source,{width:240,customContainers:[definition,definition]}),/status/);
  assert.throws(()=>api.build(engine,source,{width:240,customContainers:[{...definition,key:'bad\0key'}]}),/zero byte/);
  await assert.rejects(api.build(engine,source,{width:240,customContainers:[{...definition,chromeInsets:{left:-1}}]}),/status/);
  api.dispose(doc);assert.equal(card.key,'trip');assert(card.frame[3]>144);
  // Ordinary append can reuse chrome after image dimensions change. Old views
  // must stay frozen across later layouts. Deferred-first-query is also tested in Dart.
  const snapshotStream=await api.createStream(engine,{width:240,customContainers:[{...definition,
   markdown:'Before image.\n\n![photo](https://example.test/card-snapshot-napi.png)\n\nAfter image.'}]});
  let firstSnapshot,nextSnapshot;
  try {
   firstSnapshot=(await api.update(snapshotStream,0,source)).document;
   const oldCard=api.containers(firstSnapshot)[0];
   api.publishImageSize(firstSnapshot,0,300,100);
   nextSnapshot=(await api.update(snapshotStream,0,'\n\nTail.')).document;
   assert.notDeepEqual(api.containers(nextSnapshot)[0].bodyFrame,oldCard.bodyFrame);
   assert.deepEqual(api.containers(firstSnapshot)[0],oldCard);
  } finally {for(const handle of [nextSnapshot,firstSnapshot,snapshotStream])if(handle)api.dispose(handle);}
  console.log('Container Native API passed: copied declarations, mounting geometry, same-document text/link, paint, stream and rebuild parity');
 }finally{for(const value of [event,paint,doc,rebuilt,stream,streamed,engine])if(value)api.dispose(value);}
})().catch(error=>{console.error(error);process.exitCode=1});
