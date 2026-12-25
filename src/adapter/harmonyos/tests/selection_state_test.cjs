// SDK-transpiled selection state + real native documents. This is not an ArkUI
// gesture, clipboard or target-painting test.
const assert=require('node:assert/strict');
const fs=require('node:fs'),os=require('node:os'),path=require('node:path');
async function until(ready){const deadline=Date.now()+5000;while(!ready()&&Date.now()<deadline)await new Promise(r=>setTimeout(r,2));assert(ready(),'Native selection state did not settle');}
async function main(){
 assert(process.argv[2]==='--sdk'&&process.argv[3]);assert(process.env.MARKLINE_TEST_NAPI);
 const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
 const temp=fs.mkdtempSync(path.join(os.tmpdir(),'markline-selection-state-'));
 let engine,doc,next,paint;
 try{
  const proxy=path.join(temp,'node_modules/libmarkline.so');fs.mkdirSync(proxy,{recursive:true});
  fs.writeFileSync(path.join(proxy,'index.js'),`module.exports=require(${JSON.stringify(process.env.MARKLINE_TEST_NAPI)});`);
  for(const name of ['Markline','NativeDrawing','SelectionState','MarklineSelectionController']){
   const file=path.resolve(__dirname,`../src/main/ets/${name}.ets`);
   const out=ts.transpileModule(fs.readFileSync(file,'utf8'),{fileName:file,reportDiagnostics:true,
    compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}});
   assert(!out.diagnostics.some(d=>d.category===ts.DiagnosticCategory.Error));fs.writeFileSync(path.join(temp,name+'.js'),out.outputText);
  }
  require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
  const {MarklineEngine,SelectionMode,MarklineSelectionAction,uniqueSelectionActions}=require(path.join(temp,'Markline.js'));
  const {SelectionState,selectionContentPoint,selectionCaretFrame}=require(path.join(temp,'SelectionState.js'));
  engine=await MarklineEngine.create([{family:'Body',data:fs.readFileSync(path.resolve(__dirname,'../../../../sample/android/src/main/assets/fonts/Roboto-Regular.ttf'))}]);
  doc=await engine.build('Alpha plain.\n\n```txt\n'+'prefix '.repeat(40)+'targetword\n```\n',{width:240,fontFamily:'Body'});
  next=await engine.build('Replacement final.',{width:240,fontFamily:'Body'});
  paint=await doc.preparePaint();
  const alpha=(await doc.findText('Alpha'))[0].fragments[0].frame;
  const target=(await doc.findText('targetword'))[0].fragments[0].frame;
  const replacement=(await next.findText('Replacement'))[0].fragments[0].frame;
  const events=[],errors=[];
  const state=new SelectionState(value=>events.push(value),error=>errors.push(error));state.bind(doc);
  state.resolve(alpha[0]+alpha[2]/2,alpha[1]+alpha[3]/2,alpha[0]+alpha[2]/2,alpha[1]+alpha[3]/2);
  for(let i=0;i<10;i++)state.resolve(target[0]+target[2]/2,target[1]+target[3]/2,target[0]+target[2]/2,target[1]+target[3]/2);
  await until(()=>state.value?.text==='targetword');assert.equal(events.length,1,'Only latest pending drag should publish');
  const block=paint.blocks[0].info;assert(block.pinnedWidth>0);const offsets=new Map([[block.id,200]]);
  const localX=block.frame[0]+block.pinnedWidth+4,localY=block.frame[1]+block.headerHeight+5;
  assert.deepEqual(Array.from(selectionContentPoint(localX,localY,paint.blocks,offsets)),[localX+200,localY]);
  assert.equal(selectionContentPoint(block.frame[0]+1,localY,paint.blocks,offsets),null);
  assert.equal(selectionContentPoint(NaN,0,paint.blocks,offsets),null);
  const right=selectionContentPoint(block.frame[0]+block.frame[2]+40,localY,paint.blocks,offsets,true);
  assert.deepEqual(Array.from(right),[block.frame[0]+block.frame[2]+200,localY],'Active right-edge drag lost hosted offset');
  const left=selectionContentPoint(block.frame[0]-40,localY,paint.blocks,offsets,true);
  assert.deepEqual(Array.from(left),[block.frame[0]+block.pinnedWidth+200,localY],'Active left-edge drag entered a hidden prefix');
  const caret=state.value.start;const original=Array.from(caret.frame);
  assert.equal(selectionCaretFrame(caret,paint.blocks,new Map()),null);
  const shifted=new Map([[block.id,caret.frame[0]-block.frame[0]-50]]);
  const projected=selectionCaretFrame(caret,paint.blocks,shifted);assert(projected);assert.equal(projected[0],block.frame[0]+50);
  assert.deepEqual(Array.from(caret.frame),original,'Projection must not mutate shared native geometry');
  const review=new MarklineSelectionAction('review','Review');
  const actions=[review,new MarklineSelectionAction('review','Duplicate')];
  assert.deepEqual(uniqueSelectionActions(actions),[review]);
  assert.throws(()=>new MarklineSelectionAction('markline.copy','Fake copy'),/nonreserved/);
  assert.throws(()=>new MarklineSelectionAction('','Empty'),/identifier/);
  const priorRevision=state.actionRevision;
  state.resolve(target[0]+target[2]/2,target[1]+target[3]/2,target[0]+target[2]/2,target[1]+target[3]/2);
  assert.equal(state.invokeAction('review',actions,priorRevision,()=>assert.fail('Pending selection action')),false);
  await until(()=>state.actionRevision!==priorRevision);
  const actionRevision=state.actionRevision,calls=[];
  assert.equal(state.invokeAction('missing',actions,actionRevision,()=>assert.fail('Unknown action')),false);
  assert.equal(state.invokeAction('review',[],actionRevision,()=>assert.fail('Removed action')),false);
  assert.equal(state.value.text,'targetword');
  assert.equal(state.invokeAction('review',actions,actionRevision,(id,text)=>{
   assert.equal(state.value,null);assert.equal(events.at(-1),null);
   calls.push([id,text]);
  }),true);
  assert.deepEqual(calls,[['review','targetword']]);
  assert.equal(state.invokeAction('review',actions,actionRevision,()=>assert.fail('Stale action')),false);
  const {MarklineSelectionController,attachSelectionController,detachSelectionController}=require(path.join(temp,'MarklineSelectionController.js'));
  const controller=new MarklineSelectionController();
  assert.equal(controller.isAttached,false);assert.equal(controller.selectedText,'');assert.equal(await controller.selectAllText(),false);
  const controlled=new SelectionState(()=>{},error=>errors.push(error));controlled.bind(next);
  const binding={selectedText:()=>controlled.value?.text??'',selectAllText:()=>controlled.selectAllText(),clearSelection:()=>controlled.clear()};
  const otherBinding={...binding};
  attachSelectionController(controller,binding);assert.equal(controller.isAttached,true);
  assert.throws(()=>attachSelectionController(controller,otherBinding),/only one view/);
  assert.equal(await controller.selectAllText(),true);assert.equal(controller.selectedText,'Replacement final.');
  const cancelled=controller.selectAllText();controller.clearSelection();assert.equal(await cancelled,false);assert.equal(controller.selectedText,'');
  const obsolete=controller.selectAllText();controlled.bind(doc);assert.equal(await obsolete,false);
  const older=controller.selectAllText(),newer=controller.selectAllText();assert.equal(await older,false);assert.equal(await newer,true);
  assert(controller.selectedText.includes('targetword'));assert(!controller.selectedText.includes('```'));
  detachSelectionController(controller,binding);assert.equal(controller.isAttached,false);assert.equal(controlled.value,null);
  attachSelectionController(controller,otherBinding);assert.equal(await controller.selectAllText(),true);
  detachSelectionController(controller,binding);assert(controller.selectedText.includes('targetword'),'Old detach cleared a new owner');
  const disposed=controller.selectAllText();controller.dispose();assert.equal(await disposed,false);
  assert.equal(controller.isAttached,false);assert.throws(()=>controller.selectAllText(),/disposed/);assert.throws(()=>controller.selectedText,/disposed/);
  assert.throws(()=>attachSelectionController(controller,binding),/disposed/);controller.dispose();controlled.bind(null);
  state.resolve(0,0,0,0,SelectionMode.All);state.clear();state.bind(next);
  state.resolve(replacement[0]+replacement[2]/2,replacement[1]+replacement[3]/2,replacement[0]+replacement[2]/2,replacement[1]+replacement[3]/2);
  doc.dispose();doc=null;
  await until(()=>state.value?.text==='Replacement');
  assert.equal(state.invokeAction('review',actions,actionRevision,()=>assert.fail('Replaced publication action')),false);
  assert(!events.some(v=>v?.text.includes('prefix')),'Old all-selection reappeared after replacement');
  const detached=state.value;state.bind(null);next.dispose();next=null;engine.dispose();engine=null;
  assert.equal(state.value,null);assert.equal(detached.text,'Replacement');assert(detached.start.frame[3]>0);assert.equal(errors.length,0);
  console.log('Selection state passed: real native latest-query coalescing, clear/replacement/disposal, hosted offsets/gutters and detached caret geometry');
 }finally{paint?.dispose();doc?.dispose();next?.dispose();engine?.dispose();fs.rmSync(temp,{recursive:true,force:true});}
}
main().catch(error=>{console.error(error);process.exitCode=1;});
