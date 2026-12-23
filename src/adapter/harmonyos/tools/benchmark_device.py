#!/usr/bin/env python3
import subprocess,time,json,re,pathlib,sys,argparse
parser=argparse.ArgumentParser(description='Measure explicit Release sample benchmark routes; frame callbacks are not GPU completion.')
parser.add_argument('--platform', choices=['android','harmony'], required=True)
parser.add_argument('--tool', required=True, help='adb or hdc executable')
parser.add_argument('--target', required=True)
parser.add_argument('--output', type=pathlib.Path, required=True)
args=parser.parse_args();platform=args.platform;out=args.output;out.mkdir(parents=True,exist_ok=True)
base=[args.tool,'-t' if platform=='harmony' else '-s',args.target]
def run(*args):return subprocess.run(base+list(args),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=25).stdout
bundle='com.tsuijunxi.markline.harmony.example' if platform=='harmony' else 'com.tsuijunxi.markline'
run('shell','aa','force-stop',bundle) if platform=='harmony' else run('shell','am','force-stop',bundle)
if platform=='android':run('logcat','-c')
else:run('shell','hilog','-r')
if platform=='harmony':run('shell','aa','start','-a','EntryAbility','-b',bundle,'--ps','marklineValidation','performance')
else:run('shell','am','start','-n',bundle+'/.MarklineDeviceBenchmarkActivity')
for attempt in range(30):
 ids=run('shell','pidof',bundle).strip().split()
 if ids:break
 time.sleep(.1)
pid=ids[0]
baseline=run('shell','hidumper','--mem',pid) if platform=='harmony' else run('shell','dumpsys','meminfo',pid)
(out/'baseline-memory.txt').write_text(baseline+'\n'+run('shell','cat','/proc/'+pid+'/status'))
seen=set();rows=[];deadline=time.monotonic()+240
while time.monotonic()<deadline:
 logs=run('shell','hilog','-x','-e','MLPERF') if platform=='harmony' else run('logcat','-d','-s','MLPERF:I')
 (out/'events.log').write_text(logs)
 done=False
 for line in logs.splitlines():
  if 'MLPERF' not in line or '{' not in line:continue
  try:row=json.loads(line[line.index('{'):])
  except:continue
  if row.get('status')=='DONE':done=True;continue
  key=(row.get('id'),row.get('iteration'))
  if key in seen:continue
  seen.add(key);pid=run('shell','pidof',bundle).strip().split()[0]
  memory=run('shell','hidumper','--mem',pid) if platform=='harmony' else run('shell','dumpsys','meminfo',pid)
  proc=run('shell','cat','/proc/'+pid+'/status')
  (out/(str(key[0])+'-'+str(key[1])+'-memory.txt')).write_text(memory+'\n'+proc)
  if platform=='harmony':
   m=re.search(r'^\s*Total\s+(\d+)\s+\d+\s+\d+\s+\d+\s+\d+\s+\d+\s+(\d+)',memory,re.M)
   if m:row.update(pssKiB=int(m[1]),swapPssKiB=int(m[2]))
  else:
   m=re.search(r'TOTAL PSS:\s*(\d+)',memory)
   if m:row['pssKiB']=int(m[1])
   m=re.search(r'TOTAL SWAP PSS:\s*(\d+)',memory)
   if m:row['swapPssKiB']=int(m[1])
  m=re.search(r'VmRSS:\s*(\d+)',proc)
  if m:row['rssKiB']=int(m[1])
  rows.append(row);print(json.dumps(row),flush=True)
  (out/'results.json').write_text(json.dumps(rows,indent=2))
 if done:
  time.sleep(.5)
  released=run('shell','hidumper','--mem',pid) if platform=='harmony' else run('shell','dumpsys','meminfo',pid)
  (out/'released-memory.txt').write_text(released+'\n'+run('shell','cat','/proc/'+pid+'/status'))
  break
 time.sleep(.3)
print('done',done,'rows',len(rows),flush=True)
if not done or len(rows)!=24:raise SystemExit(1)
