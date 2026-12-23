#!/usr/bin/env python3
"""Real-device whole/stream screenshot convergence; no GPU timing claim."""
import argparse,json,re,subprocess,time
from pathlib import Path
from PIL import Image,ImageChops
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--hdc',required=True);p.add_argument('--target',required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--limit',type=int,default=0)
p.add_argument('--case-ids', default='', help='Comma-separated IDs; other cases are built then skipped')
a=p.parse_args();selected=set(a.case_ids.split(',')) if a.case_ids else set();a.output.mkdir(parents=True,exist_ok=True)
bundle='com.tsuijunxi.markline.harmony.example'
def hdc(*args):
 r=subprocess.run([a.hdc,'-t',a.target,*args],capture_output=True,text=True,timeout=35)
 if r.returncode:raise RuntimeError(r.stdout+r.stderr)
 return r.stdout

def state():
 hdc('shell','uitest','dumpLayout','-p','/data/local/tmp/markline-validation.json','-b',bundle)
 dest=a.output/'layout.json';hdc('file','recv','/data/local/tmp/markline-validation.json',str(dest))
 attrs=[]
 def walk(x):
  if isinstance(x,dict):
   if 'attributes' in x:attrs.append(x['attributes'])
   for k,v in x.items():
    if k!='attributes':walk(v)
  elif isinstance(x,list):
   for y in x:walk(y)
 walk(json.loads(dest.read_text()));return attrs

def bounds(attr):return tuple(int(n) for n in re.findall(r'-?\d+',attr['bounds']))
def tap(text):
 found=[x for x in state() if x.get('text')==text]
 if not found:raise RuntimeError('Missing control '+text)
 b=bounds(found[0]);hdc('shell','uitest','uiInput','click',str((b[0]+b[2])//2),str((b[1]+b[3])//2))

def wait_ready():
 deadline=time.monotonic()+90
 while time.monotonic()<deadline:
  attrs=state();texts=[x.get('text','') for x in attrs]
  for t in texts:
   if t.startswith(('READY ','FAIL ')) or t=='DONE':return t,attrs
  time.sleep(.15)
 raise RuntimeError('Timed out waiting for native publication')

def capture(name,box):
 last=None;matches=0
 for i in range(12):
  path=a.output/(name+'.png');hdc('shell','uitest','screenCap','-p','/data/local/tmp/markline-validation.png');hdc('file','recv','/data/local/tmp/markline-validation.png',str(path))
  im=Image.open(path).convert('RGB').crop(box);data=im.tobytes()
  matches=matches+1 if data==last else 0
  if matches>=1:im.save(a.output/(name+'-viewport.png'));return im
  last=data;time.sleep(.12)
 raise RuntimeError('Viewport never settled '+name)

results=[];whole={};completed=0
hdc('shell','aa','start','-a','EntryAbility','-b',bundle,'--ps','marklineValidation','corpus')
try:
 while True:
  status,attrs=wait_ready();print(status,flush=True)
  if status=='DONE':break
  if status.startswith('FAIL '):
   results.append({'status':'FAIL','error':status});tap('Skip');continue
  _,case,phase=status.split(' ')
  if selected and case not in selected:
   tap('Skip');continue
  viewport=[x for x in attrs if x.get('id')=='validation-viewport']
  if len(viewport)!=1:raise RuntimeError('Validation viewport not identified')
  box=bounds(viewport[0]);row={'id':case,'phase':phase,'status':'PASS','viewport':box,'positions':{}}
  for position in ['Top','Middle','Bottom']:
   tap(position);im=capture(case+'-'+phase+'-'+position.lower(),box)
   if phase=='whole':whole[(case,position)]=im
   else:
    before=whole.pop((case,position));diff=ImageChops.difference(before,im)
    changed=sum(any(pixel) for pixel in diff.get_flattened_data());row['positions'][position]={'changedPixels':changed,'pixels':im.width*im.height}
    if changed:row['status']='FAIL';diff.save(a.output/(case+'-diff-'+position.lower()+'.png'))
  results.append(row)
  (a.output/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
  if phase=='stream':
   completed+=1
   if a.limit and completed>=a.limit:break
  tap('Next')
finally:
 (a.output/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
 (a.output/'native-results.log').write_text(hdc('shell','hilog','-x','-e','MLVALID'))
print('cases',completed,'failures',sum(r['status']=='FAIL' for r in results),flush=True)
if any(r['status']=='FAIL' for r in results):raise SystemExit(1)
