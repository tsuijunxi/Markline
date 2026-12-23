#!/usr/bin/env python3
#
#  generate_text_benchmark_fixtures.py
#  Markline
#
#  Created by tsuijunxi on 12/09/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Extract distinct plain-prose inputs from the production Markdown corpus.

This deliberately removes Markdown structure for text-engine comparisons.
Source provenance, counts and deduplication rules remain in the output JSON.
"""
from pathlib import Path
import re,json,html,hashlib,unicodedata
r=Path(__file__).resolve().parents[1];out=r/'sample/resource/markline_text_benchmark_fixtures.json'
groups=[('editorial-cjk','编辑与沿岸观察',['01-latin','02-cjk','05-headings']),('field-notes','交接、口述与修复记录',['06-nested-tasks','07-quotations','08-inline-html','10-links']),('unicode-exhibits','节庆、校样与展陈记录',['03-graphemes','09-entities','11-images','12-wide-table']),('engineering-prose','不同语言的工程说明',['14-c','15-cpp','16-javascript','17-typescript','18-python','19-json','20-finish-fallback'])]
seen=set();allrows=[];dropped=0
for key,title,names in groups:
 paragraphs=[];sources=[]
 for name in names:
  f=r/'scripts/tests/render_corpus'/f'{name}.md';s=f.read_text();sources.append(str(f.relative_to(r)))
  s=re.sub(r'^\s*(```|~~~)[\s\S]*?^\s*\1[^\n]*$', '', s,flags=re.M)
  lines=[];fenced=False
  for line in s.splitlines():
   if re.match(r'^\s*(```|~~~)',line):fenced=not fenced;continue
   if fenced:continue
   if re.match(r'^\s*(?:#{1,6}\s|(?:START|MIDDLE|END)_\d+\b|\|)',line):lines.append('');continue
   line=re.sub(r'^\s*>\s?','',line)
   line=re.sub(r'^\s*(?:[-+*]\s+(?:\[[ xX]\]\s*)?|\d+[.)]\s+)','',line)
   lines.append(line)
  s='\n'.join(lines)
  for paragraph in re.split(r'\n\s*\n',s):
   t=' '.join(paragraph.split())
   t=re.sub(r'^.{0,60}?\s/\s\d+\.\s*','',t)
   t=re.sub(r'!\[([^\]]*)\]\([^)]*\)',r'\1',t)
   t=re.sub(r'\[([^\]]+)\]\([^)]*\)',r'\1',t)
   t=re.sub(r'<[^>]+>','',t)
   t=html.unescape(t)
   t=re.sub(r'https?://[^\s，。；）)]+','相关网址',t)
   t=t.translate(str.maketrans({'*':'','`':'','_':'＿','[':'［',']':'］','<':'＜','>':'＞','~':'～','\\':'＼'}))
   t=re.sub(r'^\d+[.)]\s+', '',t)
   t=' '.join(t.split())
   if len(t)<65:continue
   normalized=re.sub(r'\d+','0',unicodedata.normalize('NFKC',t)).lower()
   digest=hashlib.sha256(normalized.encode()).hexdigest()
   if digest in seen:dropped+=1;continue
   seen.add(digest);paragraphs.append(t)
  # No filler/looping; every retained paragraph comes from a distinct corpus body.
 row={'id':key,'title':title,'paragraphs':paragraphs,'sourceFiles':sources,'utf16UnitsExcludingSeparators':sum(len(x.encode('utf-16-le'))//2 for x in paragraphs),'paragraphCount':len(paragraphs),'textDigest':hashlib.sha256(''.join(paragraphs).encode()).hexdigest()};allrows.append(row)
report={'schemaVersion':1,'normalization':'Plain prose only. Remove Markdown structure/code/table syntax; retain readable text and visible Unicode. Strip indexed boilerplate labels and deduplicate NFKC/lowercase/digit-normalized whole paragraphs globally. No repeated padding.','duplicateParagraphsRemoved':dropped,'retainedParagraphDuplicates':0,'batches':allrows}
out.write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n');print(json.dumps([{k:v for k,v in x.items() if k not in ['paragraphs','sourceFiles']} for x in allrows],ensure_ascii=False,indent=2));print('Dropped duplicates',dropped)
