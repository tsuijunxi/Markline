#!/usr/bin/env python3
#
#  subset_portable_demo_fonts.py
#  Markline
#
#  Created by tsuijunxi on 12/22/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Build sample-only, renamed font subsets; requires fonttools==4.61.1.

Input fonts must be legally redistributable. The checked-in demo NOTICE records
source metadata and modifications. SDK artifacts do not include these samples.
"""
import argparse
import json
import shutil
from pathlib import Path
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from sync_portable_demos import catalog

ROOT = Path(__file__).resolve().parents[1]
SOURCES = [
 ('Roboto-Regular.ttf', 0, 'MarklineDemoBody', 'ttf'),
 ('DroidSansMono.ttf', 0, 'monospace', 'ttf'),
 ('NotoSansCJK-Regular.ttc', 2, 'MarklineDemoCJK', 'otf'),
 ('NotoNaskhArabic-Regular.ttf', 0, 'MarklineDemoArabic', 'ttf'),
 ('NotoSansHebrew-Regular.ttf', 0, 'MarklineDemoHebrew', 'ttf'),
 ('NotoSansDevanagari-VF.ttf', 0, 'MarklineDemoDevanagari', 'ttf'),
 ('NotoSansBengali-VF.ttf', 0, 'MarklineDemoBengali', 'ttf'),
 ('NotoSansTamil-VF.ttf', 0, 'MarklineDemoTamil', 'ttf'),
 ('NotoSansTelugu-VF.ttf', 0, 'MarklineDemoTelugu', 'ttf'),
 ('NotoSansMalayalam-VF.ttf', 0, 'MarklineDemoMalayalam', 'ttf'),
 ('NotoSansThai-Regular.ttf', 0, 'MarklineDemoThai', 'ttf'),
 ('NotoColorEmojiLegacy.ttf', 0, 'MarklineDemoEmoji', 'ttf'),
 ('NotoColorEmojiFlags.ttf', 0, 'MarklineDemoFlags', 'ttf'),
 ('NotoSansSymbols-Regular-Subsetted.ttf', 0, 'MarklineDemoSymbols', 'ttf'),
 ('NotoSansSymbols-Regular-Subsetted2.ttf', 0, 'MarklineDemoSymbolsExtra', 'ttf'),
]

def main():
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--source-dir',type=Path,required=True)
 parser.add_argument('--output-dir',type=Path,default=ROOT/'sample/resource/portable_demo_fonts')
 args=parser.parse_args();args.output_dir.mkdir(parents=True,exist_ok=True)
 text=json.dumps(catalog(),ensure_ascii=False)
 chars=set(map(ord,text))|set(range(32,0x250))|set(range(0x300,0x370))|{0x25cf,0x2610,0x2611,0xfffd}
 records=[];notices=['Sample fonts only; not part of the Markline SDK.\n',
   'Derived from Android Open Source Project font assets. Subset and renamed with fonttools 4.61.1, except unmodified DroidSansMono.ttf.\n']
 for filename,index,family,suffix in SOURCES:
  source=args.source_dir/filename
  font=TTFont(source,fontNumber=index)
  if 'fvar' in font:
   axes={axis.axisTag:axis.defaultValue for axis in font['fvar'].axes}
   if 'wght' in axes:axes['wght']=400
   font=instantiateVariableFont(font,axes,inplace=True)
  name=font['name'];copyright=name.getDebugName(0) or '';license_text=name.getDebugName(13) or ''
  notices.append(f'\n{family}.{suffix}\nOriginal: {filename}, face {index}\n{copyright}\n{license_text}\n')
  if family == 'monospace':
   output=args.output_dir/filename;shutil.copyfile(source,output);font.close()
   records.append({'family':family,'file':output.name,'faceIndex':0,'style':0})
   continue
  options=subset.Options();options.name_IDs=['*'];options.name_languages=['*'];options.name_legacy=True
  options.layout_features=['*'];options.hinting=False
  # Legacy exposes boxed regional letters; only the dedicated flag face should claim them.
  coverage = chars - set(range(0x1f1e6,0x1f200)) if filename == 'NotoColorEmojiLegacy.ttf' else chars
  worker=subset.Subsetter(options=options);worker.populate(unicodes=coverage);worker.subset(font)
  for record in font['name'].names:
   if record.nameID in (1,4,6,16): value=family
   elif record.nameID==3:value=family+';MarklineDemoSubset'
   elif record.nameID in (2,17):value='Regular'
   else:continue
   record.string=value.encode(record.getEncoding(),errors='replace')
  if 'CFF ' in font:
   cff=font['CFF '].cff;cff.fontNames=[family]
   for top in cff.topDictIndex:
    top.FamilyName=family;top.FullName=family
    if hasattr(top,'FDArray'):
     for index,fd in enumerate(top.FDArray):fd.FontName=family+'-'+str(index)
  output=args.output_dir/(family+'.'+suffix);font.save(output);font.close()
  records.append({'family':family,'file':output.name,'faceIndex':0,'style':0})
  print(output.name,output.stat().st_size)
 (args.output_dir/'fonts.json').write_text(json.dumps(records,indent=2)+'\n')
 (args.output_dir/'NOTICE.txt').write_text(''.join(notices))
 shutil.copyfile(ROOT/'sample/android/src/main/assets/fonts/LICENSE',args.output_dir/'APACHE-2.0.txt')
 if not (args.output_dir/'OFL-1.1.txt').is_file():raise SystemExit('Provide the source OFL-1.1.txt before distributing subsets')

if __name__=='__main__':main()
