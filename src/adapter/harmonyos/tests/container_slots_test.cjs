// SDK-transpiled geometry used by ArkUI builders; not a target hit-test result.
const assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
assert(process.argv[2]==='--sdk'&&process.argv[3]);
const ts=require(path.join(path.resolve(process.argv[3]),'ets/build-tools/ets-loader/node_modules/typescript'));
const source=fs.readFileSync(path.resolve(__dirname,'../src/main/ets/ContainerSlots.ets'),'utf8');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'markline-container-slots-'));
try{
 const file=path.join(dir,'slots.js');
 fs.writeFileSync(file,ts.transpileModule(source,{compilerOptions:{module:ts.ModuleKind.CommonJS,target:ts.ScriptTarget.ES2021}}).outputText);
 const {containerSlotFrame,ContainerSlot}=require(file);
 const area=r=>Math.max(0,r[2])*Math.max(0,r[3]);
 const overlap=(a,b)=>Math.max(0,Math.min(a[0]+a[2],b[0]+b[2])-Math.max(a[0],b[0]))*
   Math.max(0,Math.min(a[1]+a[3],b[1]+b[3])-Math.max(a[1],b[1]));
 for(const [w,h,b] of [[320,286,[12,140,296,90]],[240,80,[0,0,240,80]],
   [100,100,[10,10,80,80]],[100,200,[0,120,100,50]],[256,128,[8,0,240,128]]]){
  const info={frame:new Float64Array([50,600,w,h]),bodyFrame:new Float64Array(b)};
  const slots=[ContainerSlot.Top,ContainerSlot.Bottom,ContainerSlot.Left,ContainerSlot.Right].map(s=>containerSlotFrame(info,s));
  for(const r of slots){assert(Array.from(r).every(Number.isFinite));assert(r[0]>=0&&r[1]>=0&&r[2]>=0&&r[3]>=0);
   assert(r[0]+r[2]<=w&&r[1]+r[3]<=h);assert.equal(overlap(r,b),0);}
  for(let i=0;i<slots.length;i++)for(let j=i+1;j<slots.length;j++)assert.equal(overlap(slots[i],slots[j]),0);
  assert.equal(slots.reduce((sum,r)=>sum+area(r),0)+area(b),w*h);
 }
 console.log('Container slots passed: card-local geometry, no body/slot overlap, complete coverage including zero insets');
}finally{fs.rmSync(dir,{recursive:true,force:true});}
