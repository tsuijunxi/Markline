// Test data builders, not SDK compatibility entry points.
exports.nativeCard=(api,{tag='business-card',key='trip',markdown='',chromeInsets={}})=>{
 const captured=String(markdown),insets={top:0,left:0,bottom:0,right:0,...chromeInsets};
 const pending=new Map();let next=1,product=1;
 return {kind:0,structure:2,tag,flags:1,dispatch:(handle,event)=>{
  if(event.operation===3)return;
  if(event.operation===0){api.completeCustomElement(handle,0,{handled:event.request.attributes.id===key?1:0,markdownIdentifier:'body',markdownSource:captured});return;}
  if(event.operation===1){const id=next++;const width=event.context.maxWidth||240;pending.set(id,{handle,width});api.measureCustomElement(handle,id,width-insets.left-insets.right);return;}
  const entry=pending.get(event.measureId);pending.delete(event.measureId);
  api.completeCustomElement(entry.handle,event.measureStatus,{status:0,presentation:1,productToken:product++,size:{width:entry.width,height:insets.top+event.measureHeight+insets.bottom,depth:0},markdownRect:{x:insets.left,y:insets.top,width:entry.width-insets.left-insets.right,height:event.measureHeight}});
 }};
};
exports.publicCard=(sdk,{tag='business-card',key='trip',markdown='',chromeInsets={}})=>{
 const captured=String(markdown),insets={top:0,left:0,bottom:0,right:0,...chromeInsets};
 return sdk.CustomElementRegistration.tag(tag,new sdk.CustomElementProvider(async(request,context)=>{
  const width=context.layout.maxWidth||240,height=await context.measureMarkdown(width-insets.left-insets.right);
  return new sdk.CustomElementPreparation(sdk.CustomElementStatus.Ready,sdk.PreparedCustomElement.hostedView({width,height:insets.top+height+insets.bottom,depth:0},()=>{throw Error('Host test must not create ArkUI');},{x:insets.left,y:insets.top,width:width-insets.left-insets.right,height}));
 },request=>new sdk.CustomElementDeclaration(request.attributes.id===key,'body',captured)),sdk.CustomElementStructure.MarkdownContainer);
};
exports.transpileElements=(ts,temp)=>{
 const fs=require('node:fs'),path=require('node:path');
 fs.writeFileSync(path.join(temp,'CustomElement.js'),ts.transpileModule(fs.readFileSync(path.resolve(__dirname,'../src/main/ets/CustomElement.ets'),'utf8'),{compilerOptions:{target:ts.ScriptTarget.ES2021,module:ts.ModuleKind.CommonJS,esModuleInterop:true}}).outputText);
};
