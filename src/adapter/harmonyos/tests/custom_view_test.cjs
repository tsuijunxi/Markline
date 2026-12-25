// Public SDK-transpiled API plus actual native workers; no ArkUI creation claim.
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
(async()=>{
 assert(process.argv[2]==='--sdk'&&process.argv[3]);
 const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
 const temp=fs.mkdtempSync(path.join(os.tmpdir(),'markline-elements-')),documents=[];let engine,stream;
 try {
  const proxy=path.join(temp,'node_modules/libmarkline.so');fs.mkdirSync(proxy,{recursive:true});fs.writeFileSync(path.join(proxy,'index.js'),`module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI)});`);
  for(const name of ['Markline','NativeDrawing'])fs.writeFileSync(path.join(temp,name+'.js'),ts.transpileModule(fs.readFileSync(path.resolve(__dirname,'../src/main/ets/'+name+'.ets'),'utf8'),{compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}}).outputText);
  require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
  const {MarklineEngine}=require(path.join(temp,'Markline.js')),C=require(path.join(temp,'CustomElement.js'));
  engine=await MarklineEngine.create([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  let fail=false,calls=0;
  const badge=C.CustomElementRegistration.tag('badge',new C.CustomElementProvider((request,context)=>{
   calls++;if(fail)throw Error('Business failure');return new C.CustomElementPreparation(C.CustomElementStatus.Ready,C.PreparedCustomElement.hostedView({width:Math.min(context.layout.maxWidth||80,64),height:18,depth:6},()=>{throw Error('No UI in host test');}));
  }));
  const source='Before <badge title="Offer" alt="Badge"/> after.\n\n| A | B |\n|---|---|\n| Cell | <badge alt="Table"/> |',options={width:240,customElements:[badge]};
  const doc=await engine.build(source,options);documents.push(doc);assert.equal(doc.customElements().length,2);const first=doc.customElements()[0];assert.equal(first.size.height,18);assert.equal(first.rect.height,24);assert.equal(first.request.attributes.title,'Offer');
  const narrow=await doc.relayoutToWidth(120);documents.push(narrow);assert.equal(doc.customElements()[0].rect.width,64);assert(calls>0);
  fail=true;const fallback=await doc.relayoutToWidth(100);documents.push(fallback);assert.equal(fallback.customElements().length,0);assert((await fallback.findText('Badge')).length>0);fail=false;
  stream=await engine.createStream(options);const initial=await stream.append(source);documents.push(initial.document);const updated=await stream.updateCustomElements([badge]);documents.push(updated.document);assert.equal(updated.document.customElements().length,initial.document.customElements().length);const finished=await stream.finish();documents.push(finished.document);assert.equal(finished.document.customElements().length,2);
  console.log('Public CustomElement SDK: provider sizing, baseline, attributes, fallback and stream replacement passed');
 } finally {stream?.dispose();for(const doc of documents)doc.dispose();engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});}
})().catch(error=>{console.error(error);process.exitCode=1;});
