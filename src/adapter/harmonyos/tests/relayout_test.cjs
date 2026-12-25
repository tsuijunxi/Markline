// Tests the real async NAPI bridge; this does not create an ArkUI component.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
const {nativeCard}=require('./custom_element_fixtures.cjs');
(async()=>{
 const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
 const source='# Heading\n\nA long paragraph with several words that wraps at a smaller width.\n\n<business-card id="trip">\nopaque\n</business-card>\n\n![photo](https://example.test/napi-relayout.png)\n\nAfter.';
 const card={tag:'business-card',key:'trip',markdown:'# Body\n\nBody with a [link](https://example.test/page).',chromeInsets:{top:40,left:12,bottom:24,right:12}};
 const options={width:240,customElements:[nativeCard(api,card)],layoutStyle:{headingFontScales:[2,1.375,1.25,1.125,1,1],paragraphSpacing:2}};
 const owned=[];let original,stream;
 try{
  original=await api.build(engine,source,options);
  api.publishImageSize(original,0,300,100);
  const pending=api.relayout(original,120);
  assert.equal(api.documentInfo(original,false).width,240);
  api.dispose(original);
  const narrow=await pending;owned.push(narrow);
  const whole=await api.build(engine,source,{...options,width:120});owned.push(whole);
  assert.deepEqual(api.documentInfo(narrow,false),api.documentInfo(whole,false));
  assert.equal(api.documentInfo(narrow,true).text,source);
  assert.equal(api.customElementHosts(narrow)[0].markdownRect.width,96);
  const rebuilt=await api.rebuildResources(narrow);owned.push(rebuilt);
  assert.deepEqual(api.documentInfo(rebuilt,false),api.documentInfo(narrow,false));
  for(const width of [0,.5,32769,Infinity,NaN])await assert.rejects(api.relayout(narrow,width),/status/);
  assert.throws(()=>api.relayout(narrow,'120'));
  stream=await api.createStream(engine,options);
  const input=source+'\n\nPending [waiting](https://';
  const update=await api.update(stream,0,input);owned.push(update.document);
  const next=await api.relayout(update.document,120);owned.push(next);
  assert.equal(api.documentInfo(next,true).text,input);
  assert.equal(api.documentInfo(next,false).text,api.documentInfo(update.document,false).text);
  assert(!api.documentInfo(next,false).text.includes('https://'));
  console.log('Relayout Native API passed: target width, captured style/containers, resource rebuild, source boundary, ownership and invalid inputs');
 }finally{if(stream)api.dispose(stream);if(original)api.dispose(original);for(const value of owned)api.dispose(value);api.dispose(engine);}
})().catch(error=>{console.error(error);process.exitCode=1});
