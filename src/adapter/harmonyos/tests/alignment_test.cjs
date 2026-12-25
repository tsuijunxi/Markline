// Real shared engine via SDK-transpiled public ArkTS API; no ArkUI rendering claim.
const assert = require('node:assert/strict'), fs = require('node:fs'), os = require('node:os'), path = require('node:path');
(async () => {
 assert(process.argv[2] === '--sdk' && process.argv[3]);
 const ts = require(path.join(path.resolve(process.argv[3]), 'ets/build-tools/ets-loader/node_modules/typescript'));
 const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'markline-alignment-'));
 let engine; const documents = [];
 try {
  const proxy = path.join(temp, 'node_modules/libmarkline.so'); fs.mkdirSync(proxy, {recursive:true});
  fs.writeFileSync(path.join(proxy, 'index.js'), `module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI || '/private/tmp/markline_napi.node')});`);
  const nativeDrawingFile=path.resolve(__dirname,'../src/main/ets/NativeDrawing.ets');
  fs.writeFileSync(path.join(temp,'NativeDrawing.js'),ts.transpileModule(fs.readFileSync(nativeDrawingFile,'utf8'),{
   compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}}).outputText);
  const file = path.resolve(__dirname, '../src/main/ets/Markline.ets');
  const result = ts.transpileModule(fs.readFileSync(file, 'utf8'), {fileName:file, reportDiagnostics:true,
   compilerOptions:{target:ts.ScriptTarget.ES2021, module:ts.ModuleKind.CommonJS, esModuleInterop:true}});
  assert(!result.diagnostics.some(d => d.category === ts.DiagnosticCategory.Error));
  fs.writeFileSync(path.join(temp, 'Markline.js'), result.outputText);
  require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
  const {MarklineEngine, MarklineAlignment} = require(path.join(temp, 'Markline.js'));
  engine = await MarklineEngine.create([{family:'Body',data:fs.readFileSync(path.resolve(__dirname, '../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  const bounds = async doc => (await doc.findText('Short.'))[0].fragments[0].frame;
  for (const alignment of [MarklineAlignment.Natural, MarklineAlignment.Left, MarklineAlignment.Center, MarklineAlignment.Right, MarklineAlignment.Justified]) {
   const options = {width:240, alignment};
   const pending = engine.build('Short.', options); options.alignment = MarklineAlignment.Left;
   const doc = await pending; documents.push(doc); const frame = await bounds(doc);
   const expected = alignment === MarklineAlignment.Right ? 240-frame[2] : alignment === MarklineAlignment.Center ? (240-frame[2])/2 : 0;
   assert(Math.abs(frame[0]-expected)<0.001, `alignment ${alignment}: ${frame}`);
   const rebuilt = await doc.rebuildResources(); documents.push(rebuilt); assert.deepEqual(await bounds(rebuilt), frame);
   const narrow = await doc.relayoutToWidth(180); documents.push(narrow);
   const full = await engine.build('Short.',{width:180,alignment}); documents.push(full);
   assert.deepEqual(await bounds(narrow),await bounds(full));
   const stream = await engine.createStream({width:240,alignment});
   try {const first=await stream.append('Short.');documents.push(first.document);
    const final=await stream.finish();documents.push(final.document);assert.deepEqual(await bounds(final.document),frame);
   } finally {stream.dispose();}
  }
  const C=require(path.join(temp,'CustomElement.js')),card=require('./custom_element_fixtures.cjs').publicCard;
  const cards = await engine.createStream({width:240, alignment:MarklineAlignment.Center,
   customElements:[card(C,{tag:'business-card',key:'trip',markdown:'Body.',chromeInsets:{left:12,right:12}})]});
  try {
   const first = await cards.append('<business-card id="trip">\nopaque\n</business-card>');documents.push(first.document);
   const changed = await cards.updateCustomElements([card(C,{tag:'business-card',key:'trip',markdown:'Updated body.',chromeInsets:{left:12,right:12}})]);documents.push(changed.document);
   const body = changed.document.customElements()[0];
   const line = (await changed.document.findText('Updated body.'))[0].fragments[0].frame;
   assert(Math.abs(line[0]-(body.rect.x+body.markdownRect.x+(body.markdownRect.width-line[2])/2))<0.001);
  } finally {cards.dispose();}
  for (const alignment of [-1,5,1.5,NaN]) await assert.rejects(engine.build('Short.',{width:240,alignment}));
  const natural = await engine.build('Short.',{width:240,rightToLeft:true});documents.push(natural);
  assert.equal((await bounds(natural))[0],0); // Latin first-strong paragraph direction.
  const explicit = await engine.build('Short.',{width:240,rightToLeft:true,alignment:MarklineAlignment.Right});documents.push(explicit);
  const right = await bounds(explicit);assert(Math.abs(right[0]+right[2]-240)<0.001);
  console.log('Public alignment passed: positions, copied input, resource/relayout/stream parity, natural direction and invalid values');
 } finally {for(const doc of documents)doc?.dispose();engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});}
})().catch(error => {console.error(error);process.exitCode=1});
