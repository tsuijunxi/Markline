const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI);
const {nativeCard}=require('./custom_element_fixtures.cjs');
(async()=>{
 const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
 const source='Before.\n\n<business-card id="trip">opaque</business-card>\n\nAfter.';
 const initial=nativeCard(api,{markdown:'Inside **body** and [link](https://example.test/card).',chromeInsets:{top:100,left:12,bottom:44,right:12}});
 const changed=nativeCard(api,{markdown:'Updated body.',chromeInsets:{top:160,left:12,right:12}});
 const options={width:240,customElements:[initial]},documents=[];let stream,paint;
 try {
  const doc=await api.build(engine,source,options);documents.push(doc);const card=api.customElementHosts(doc)[0];
  assert.equal(card.markdownRect.x,12);assert.equal(card.markdownRect.y,100);assert.equal(card.markdownRect.width,216);
  const selected=await api.select(doc,0,0,0,0,2,false);assert(selected.text.includes('Inside body'));assert(!selected.text.includes('opaque'));
  const match=(await api.findText(doc,'link',true,1))[0].fragments[0].frame;
  const event=api.activate(doc,match[0]+match[2]/2,match[1]+match[3]/2,-1,0);assert.equal(api.activationInfo(event).url,'https://example.test/card');api.dispose(event);
  const rebuilt=await api.rebuildResources(doc);documents.push(rebuilt);assert.deepEqual(api.customElementHosts(rebuilt)[0].rect,card.rect);
  stream=await api.createStream(engine,options);const first=await api.update(stream,0,source);documents.push(first.document);
  const next=await api.updateCustomElements(stream,[changed]);documents.push(next.document);
  assert.equal(api.customElementHosts(next.document)[0].markdownRect.y,160);assert.equal(api.customElementHosts(first.document)[0].markdownRect.y,100);
  const finish=await api.update(stream,2,'');documents.push(finish.document);assert.equal(api.documentInfo(finish.document,true).text,source);
  paint=await api.preparePaint(doc,-1,false,0xff111111,0);assert(api.paintData(paint).tags.length>0);
  console.log('CustomElement containers: one-document selection/link, stream snapshots and retained painting passed');
 } finally {if(stream)api.dispose(stream);for(const doc of documents)api.dispose(doc);if(paint)api.dispose(paint);api.dispose(engine);}
})().catch(error=>{console.error(error);process.exitCode=1;});
