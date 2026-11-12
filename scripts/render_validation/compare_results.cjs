#!/usr/bin/env node
'use strict';

const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const [corpusArg, outputArg] = process.argv.slice(2);
if (!corpusArg || !outputArg) throw new Error('Usage: node compare_results.cjs CORPUS_DIR RESULTS_DIR');
const corpus = path.resolve(corpusArg);
const output = path.resolve(outputArg);
const manifest = JSON.parse(fs.readFileSync(path.join(corpus, 'manifest.json'), 'utf8'));
const normalize = value => String(value ?? '').normalize('NFC').replace(/\s/g, '');
const escape = value => String(value).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const rows = [];
const issues = [];
function read(file, errors) {
  try { return JSON.parse(fs.readFileSync(file, 'utf8')); }
  catch (error) { errors.push(`Missing/invalid ${path.relative(output,file)}: ${error.message}`); return null; }
}
function mismatch(label, a, b, errors) {
  if (JSON.stringify(a) === JSON.stringify(b)) return;
  const left = typeof a === 'string' ? a : JSON.stringify(a);
  const right = typeof b === 'string' ? b : JSON.stringify(b);
  let index = 0;
  while (index < left.length && left[index] === right[index]) ++index;
  errors.push(`${label}: differs at ${index}; left=${JSON.stringify(left.slice(Math.max(0,index-25),index+80))}; right=${JSON.stringify(right.slice(Math.max(0,index-25),index+80))}`);
}
function semantics(snapshot) {
  return {
    text: normalize(snapshot.text),
    headings: (snapshot.headings || []).map(h => [h.level,normalize(h.title)]),
    codes: (snapshot.codes || []).map(c => [c.language,String(c.text).normalize('NFC').replace(/\r\n?/g,'\n')]),
    links: (snapshot.links || []).map(l => [normalize(l.text),l.url]),
    tasks: (snapshot.tasks || []).map(t => !!t.checked),
    images: (snapshot.images || []).map(i => i.alt)
  };
}
function png(file, errors) {
  try {
    const data = fs.readFileSync(file);
    if (!data.subarray(0,8).equals(Buffer.from([137,80,78,71,13,10,26,10]))) throw new Error('Not a PNG');
    if (data.readUInt32BE(16)<100 || data.readUInt32BE(20)<100) throw new Error('Empty viewport dimensions');
  } catch (error) { errors.push(`${path.relative(output,file)}: ${error.message}`); }
}
for (const entry of manifest.cases) {
  const errors = [];
  const current = {id:entry.id,title:entry.title,errors,platforms:{}};
  const hash = crypto.createHash('sha256').update(fs.readFileSync(path.join(corpus,entry.markdown))).digest('hex');
  if (hash !== entry.sha256) errors.push('Fixture source no longer matches its manifest');
  for (const platform of ['ios','android']) {
    const dir = path.join(output,platform,'static',entry.id);
    const native = read(path.join(dir,'native.json'), errors);
    const web = read(path.join(dir,'web.json'), errors);
    if (!native || !web) continue;
    current.platforms[platform] = {native,web};
    if (native.sourceSha256 !== hash || web.sourceSha256 !== hash) errors.push(`${platform}: fixture hash mismatch`);
    for (const message of new Set([...(native.errors || []),...(web.errors || [])])) errors.push(`${platform}: ${message}`);
    const left = semantics(native), right = semantics(web);
    for (const field of Object.keys(left)) mismatch(`${platform} vs WebView ${field}`,left[field],right[field],errors);
    if (!(Number.isFinite(native.height) && native.height>600 && Number.isFinite(native.width) && native.width>0)) errors.push(`${platform}: invalid or not-long native geometry`);
    for (const sentinel of entry.sentinels) if (!normalize(native.text).includes(normalize(sentinel))) errors.push(`${platform}: missing ${sentinel}`);
    for (const position of ['top','middle','bottom']) for (const renderer of ['native','web']) png(path.join(dir,`${renderer}-${position}.png`),errors);
  }
  if (current.platforms.ios && current.platforms.android) {
    const a = semantics(current.platforms.ios.native), b = semantics(current.platforms.android.native);
    for (const field of Object.keys(a)) mismatch(`iOS vs Android ${field}`,a[field],b[field],errors);
  }
  rows.push(current);
  issues.push(...errors.map(message => ({id:entry.id,message})));
}
const result = {schemaVersion:1,createdAt:new Date().toISOString(),cases:manifest.cases.length,passed:rows.filter(r=>!r.errors.length).length,issues};
fs.mkdirSync(output,{recursive:true});
fs.writeFileSync(path.join(output,'comparison.json'),JSON.stringify(result,null,2)+'\n');
const sections = rows.map(row => {
  const visuals = ['top','middle','bottom'].map(position => `<details><summary>${position}</summary><div class="grid">${['ios','android'].flatMap(platform=>['native','web'].map(renderer=>`<figure><figcaption>${platform} ${renderer}</figcaption><img loading="lazy" src="${platform}/static/${row.id}/${renderer}-${position}.png" alt="${platform} ${renderer} ${position}"></figure>`)).join('')}</div></details>`).join('');
  return `<section><h2>${escape(row.id)}: ${escape(row.title)} <span>${row.errors.length ? 'FAIL':'PASS'}</span></h2><pre>${escape(row.errors.join('\n') || 'Semantic checks passed. Visual review is still required; pixel equality is not asserted.')}</pre>${visuals}</section>`;
}).join('\n');
fs.writeFileSync(path.join(output,'comparison.html'),`<!doctype html><html><head><meta charset="utf-8"><title>Markline long-document verification</title><style>body{font:14px system-ui;margin:24px;background:#fff;color:#212529}h1{font-size:24px}h2{font-size:18px}section{border-top:1px solid #adb5bd;padding:12px 0}pre{white-space:pre-wrap;overflow-wrap:anywhere}.grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px}figure{margin:0}img{display:block;width:100%;border:1px solid #dee2e6}details{margin:12px 0}span{font-size:14px}@media(max-width:900px){.grid{grid-template-columns:repeat(2,minmax(0,1fr))}}</style></head><body><h1>Markline: ${result.passed}/${result.cases} semantic checks passed</h1><p>Same source bytes, 360 logical units, 16-point base text. Independent markdown-it@15.0.3 reference in WKWebView / Android WebView. Font rasterization and line-break differences require visual review, not exact cross-platform pixel matching.</p>${sections}</body></html>\n`);
console.log(JSON.stringify({cases:result.cases,passed:result.passed,issues:issues.length,report:path.join(output,'comparison.html')}));
for (const issue of issues.slice(0,30)) console.error(`${issue.id}: ${issue.message}`);
process.exitCode = issues.length ? 1 : 0;
