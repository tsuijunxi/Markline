#!/usr/bin/env python3
#
#  benchmark_text_corpus.py
#  Markline
#
#  Created by tsuijunxi on 12/09/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

import argparse,json,subprocess,time,statistics
from pathlib import Path
parser=argparse.ArgumentParser(description="Run nonrepeating prose batches in the real Release demo; GPU completion is unmeasured.")
parser.add_argument('--device',required=True)
parser.add_argument('--output',type=Path,required=True)
parser.add_argument('--runs',type=int,default=3)
parser.add_argument('--memory-runs',type=int,default=3)
args=parser.parse_args()
if args.runs<1 or args.memory_runs<1:parser.error('run counts must be positive')
ROOT=args.output;ROOT.mkdir(parents=True,exist_ok=True)
(ROOT/'measurement-contract.json').write_text(json.dumps({
    'runsPerFixture':args.runs, 'memoryRunsPerEnginePerFixture':args.memory_runs,
    'roundsPerProcess':6, 'primaryTiming':'fullPreparationMs; ready input to complete document layout',
    'firstExposure':'first document handling in a fresh process; OS/font caches are not reset',
    'memory':'process-wide settled phys_footprint increment after 2 seconds onscreen; not SDK-exclusive heap or peak',
    'corpusResidentBeforeMemoryBaseline':True, 'actualPresentationMeasured':False, 'gpuCompletionMeasured':False,
    'layoutEquality':'text digests are checked; differing document heights are reported, not accepted as identical layout'
},indent=2)+'\n')
DEVICE=args.device;BUNDLE='com.tsuijunxi.markline.example'
FIXTURES=json.loads((Path(__file__).resolve().parents[1]/'sample/resource/markline_text_benchmark_fixtures.json').read_text())['batches']

def cmd(*a):return subprocess.check_output(a,text=True,stderr=subprocess.STDOUT).strip()
def collect(fixture,run,engine=None):
    name=f"{fixture['id']}-{'memory-'+engine if engine else 'timing'}-{run}"
    dest=ROOT/(name+'.json')
    container=Path(cmd('xcrun','simctl','get_app_container',DEVICE,BUNDLE,'data'))
    source=container/'Documents/text-benchmark.json'
    old=json.loads(source.read_text()).get('runID') if source.exists() else None
    args=['--markline-text-benchmark','--benchmark-wait','--benchmark-pairs','6','--benchmark-passive','--benchmark-fixture',fixture['id']]
    if run%2:args+=['--benchmark-native-first']
    if engine:args+=['--benchmark-memory-engine',engine]
    cmd('xcrun','simctl','launch','--terminate-running-process',DEVICE,BUNDLE,*args)
    time.sleep(2)
    cmd('xcrun','simctl','notify_post',DEVICE,'com.markline.start-text-benchmark')
    deadline=time.monotonic()+80
    while time.monotonic()<deadline:
        try:r=json.loads(source.read_text())
        except (OSError,ValueError):time.sleep(.2);continue
        if r.get('complete') and r.get('runID')!=old:
            dest.write_text(json.dumps(r,ensure_ascii=False,indent=2)+'\n')
            assert r['conditions']['configuration']=='Release' and not r['conditions']['drawProbesEnabled']
            assert len(r['rounds'])==(1 if engine else 18)
            for row in r['rounds']:
                assert row['fixtureID']==fixture['id'] and row['valid']
                assert row['inputDigest']==row['renderedTextDigest']==fixture['textDigest']
                assert row['firstScreen']['actualPresentedMs'] is None
                if row['engine']=='YYTextView':assert row['laidOutUTF16Units']==row['inputUTF16UnitsIncludingSeparators']
            if engine:assert r['memoryComparison']['viewReleased']
            dest.write_text(json.dumps(r,ensure_ascii=False,indent=2)+'\n')
            print('saved',name,flush=True);return r
        time.sleep(.2)
    raise RuntimeError('timeout '+name)
def main():
    # Baseline is before per-case inputs, with corpus data already resident.
    # phys_footprint is process-wide settled memory, not exclusive SDK heap/peak.
    # firstExposure means first handling of this document per fresh process,
    # not cold OS/font caches. Timings exclude ready-input construction.

    results={}
    for fixture in FIXTURES:
        timing=[collect(fixture,i) for i in range(args.runs)]
        group={}
        for engine in ['Markline','UITextView','YYTextView']:
            rows=[x for r in timing for x in r['rounds'] if x['engine']==engine]
            memory=[collect(fixture,i,engine) for i in range(args.memory_runs)]
            m={}
            for key in ['afterViewCreationAndFullLayout','afterTwoSecondsOnscreen','afterTwoSecondsReleased']:
                vals=[(r['memoryComparison'][key]['footprint']-r['memoryComparison']['baselineBeforeCaseInputs']['footprint'])/1048576 for r in memory]
                m[key]={'valuesMiB':vals,'medianMiB':statistics.median(vals)}
            group[engine]={'firstExposureMs':[x['fullPreparationMs'] for x in rows if x['firstExposure']], 'repeatMs':[x['fullPreparationMs'] for x in rows if not x['firstExposure']], 'heights':sorted(set(x['height'] for x in rows)), 'memory':m}
            for key in ['firstExposureMs','repeatMs']:group[engine][key+'Median']=statistics.median(group[engine][key])
        results[fixture['id']]={'title':fixture['title'],'utf16':fixture.get('utf16UnitsExcludingSeparators'), 'engines':group}
        (ROOT/'summary.json').write_text(json.dumps(results,ensure_ascii=False,indent=2)+'\n')
        print(json.dumps(results[fixture['id']],ensure_ascii=False),flush=True)
if __name__=='__main__':main()
