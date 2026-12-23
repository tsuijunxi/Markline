// Real Native API configuration snapshots and layouts; not an ArkUI painting test.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const api=require(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node');
(async()=>{
 const engine=await api.createEngine([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
 const source='# Heading\n\nFirst paragraph.\n\nSecond paragraph.\n\n```txt\nlong code line long code line long code line\n```\n\n> Quoted text.\n\n| A | B |\n|---|---|\n| Cell | Value |\n';
 const style={headingFontScales:[2,1.375,1.25,1.125,1,1],paragraphSpacing:3,
  codeLineNumbers:false,codeLanguage:true,codeCopyButton:true,codeBackgroundColor:0xff123456,codePlainColor:0xffe21357,quoteRuleWidth:8,quoteContentInsets:{left:24,top:12,bottom:12},
  tableCellInsets:{top:12,left:16,bottom:12,right:16},codeContentInsets:{top:12,left:20,bottom:13,right:20}};
 const options={width:240,fontFamily:'Body',layoutStyle:style};
 let doc,baseline,rebuilt,stream,streamed;
 try{
  const pending=api.build(engine,source,options);
  // No borrowed JS property/array may be read by the worker after submission.
  style.headingFontScales[0]=1;style.paragraphSpacing=0;
  doc=await pending;
  baseline=await api.build(engine,source,{width:240,fontFamily:'Body'});
  const info=api.documentInfo(doc,false);
  assert(info.height>api.documentInfo(baseline,false).height);
  const customQuote=(await api.findText(doc,'Quoted',true,1))[0].fragments[0].frame;
  const defaultQuote=(await api.findText(baseline,'Quoted',true,1))[0].fragments[0].frame;
  assert(customQuote[0]>defaultQuote[0]);
  const block=api.blocks(doc).find(b=>b.language==='txt');assert.equal(block.pinnedWidth,0);assert(block.showLanguage&&block.showCopy);
  const paint=await api.preparePaint(doc,0,false,0xff111111,0);
  const tags=api.paintData(paint).tags;const colors=[];
  for(let i=1;i<tags.length;i+=3)colors.push(tags[i]);
  assert(colors.includes(0xff123456)&&colors.includes(0xffe21357));api.dispose(paint);
  assert.throws(()=>api.build(engine,source,{width:240,layoutStyle:{codeBackgroundColor:-1}}),/range/);
  assert.throws(()=>api.build(engine,source,{width:240,layoutStyle:{codePlainColor:0x100000000}}),/range/);
  const transparent=await api.build(engine,'```txt\nTransparent\n```',{width:240,layoutStyle:{codeBackgroundColor:0}});
  const transparentPaint=await api.preparePaint(transparent,0,false,0xff111111,0);
  const transparentTags=api.paintData(transparentPaint).tags;
  for(let i=0;i<transparentTags.length;i+=3)if(transparentTags[i]===0)assert.notEqual(transparentTags[i+1],0xffdfe2e5);
  api.dispose(transparentPaint);api.dispose(transparent);
  rebuilt=await api.rebuildResources(doc);assert.equal(api.documentInfo(rebuilt,false).height,info.height);
  style.headingFontScales[0]=2;style.paragraphSpacing=3;
  const pendingStream=api.createStream(engine,options);
  style.headingFontScales[0]=1;style.paragraphSpacing=0;
  stream=await pendingStream;
  const update=await api.update(stream,0,source);api.dispose(update.document);
  streamed=(await api.update(stream,2,'')).document;
  assert.deepEqual(api.documentInfo(streamed,false),info);
  assert.throws(()=>api.build(engine,source,{width:240,layoutStyle:{headingFontScales:[1]}}),/Six heading/);
  assert.throws(()=>api.build(engine,source,{width:240,layoutStyle:{codeCopyButton:1}}),/Native API/);
  await assert.rejects(api.build(engine,source,{width:240,layoutStyle:{codeFontScale:NaN}}),/status/);
  await assert.rejects(api.createStream(engine,{width:240,layoutStyle:{paragraphSpacing:-1}}),/status/);
  await assert.rejects(api.build(engine,source,{width:240,layoutStyle:{tableCellInsets:{top:NaN}}}),/status/);
  console.log('Layout style Native API passed: caller mutation, geometry/chrome, default isolation, stream/full/rebuild parity and invalid input');
 }finally{for(const value of [doc,baseline,rebuilt,stream,streamed,engine])if(value)api.dispose(value);}
})().catch(error=>{console.error(error);process.exitCode=1});
