const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
assert(process.argv[2]==='--sdk'&&process.argv[3]);
const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'markline-mount-'));
try {
 const proxy=path.join(temp,'node_modules/libmarkline.so');fs.mkdirSync(proxy,{recursive:true});fs.writeFileSync(path.join(proxy,'index.js'),'module.exports={};');
 require('./custom_element_fixtures.cjs').transpileElements(ts,temp);
 const C=require(path.join(temp,'CustomElement.js'));
 const provider=new C.CustomElementProvider(()=>{throw Error('No preparation during mount comparison');});
 const layout={minWidth:0,maxWidth:240,minHeight:0,maxHeight:0,fontFamily:'Body',fontSize:16,fontStyle:0,rasterScale:2,foreground:0xff111111,background:0,canMeasure:0};
 const mount=new C.CustomElementMountInfo(provider,layout,()=>{throw Error('No factory during mount comparison');});
 const host={request:{kind:0,structure:0,tag:'badge',identifier:'same',body:'Ready',attributes:{id:'sku'},sourceStart:0,sourceEnd:20,displayMath:false},size:{width:64,height:18,depth:6},rect:{x:10,y:20,width:64,height:24},markdownRect:{x:0,y:0,width:0,height:0},revision:0,productToken:1,baseline:38,blockIdentifier:''};
 const next={...host,rect:{...host.rect,y:80},baseline:98,productToken:2};
 assert(C.canReuseCustomElementHost(host,next,mount,mount));
 assert(!C.canReuseCustomElementHost(host,{...next,request:{...next.request,body:'Changed'}},mount,mount));
 assert(!C.canReuseCustomElementHost(host,{...next,revision:1},mount,mount));
 assert(!C.canReuseCustomElementHost(host,next,mount,new C.CustomElementMountInfo(provider,{...layout,foreground:0xffeeeeee},mount.factory)));
 assert(!C.canReuseCustomElementHost(host,next,mount,new C.CustomElementMountInfo(new C.CustomElementProvider(provider.prepare),layout,mount.factory)));
 console.log('CustomElement mount identity: position updates reuse; content, provider, revision and theme changes replace');
} finally {fs.rmSync(temp,{recursive:true,force:true});}
