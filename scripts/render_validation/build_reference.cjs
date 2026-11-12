#!/usr/bin/env node
'use strict';

const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const MarkdownIt = require('markdown-it');
const tasks = require('markdown-it-task-lists');

const root = path.resolve(process.argv.slice(2).find(value => value !== '--check') || path.join(__dirname, '../tests/render_corpus'));
const check = process.argv.includes('--check');
const manifestPath = path.join(root, 'manifest.json');
const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
if (manifest.cases.length !== 20) throw new Error('Expected exactly 20 corpus cases');
const md = new MarkdownIt({html: true, linkify: true, typographer: false}).use(tasks);
const image = md.renderer.rules.image;
md.renderer.rules.image = (tokens, index, options, env, renderer) => {
  const alt = renderer.renderInlineAsText(tokens[index].children, options, env);
  // MD4C exposes Markdown image alt text through rawContent, but not HTML img alt.
  return image(tokens, index, options, env, renderer) + '<span hidden data-reference-image-alt>' + md.utils.escapeHtml(alt) + '</span>';
};
const css = `
*{box-sizing:border-box}html,body{margin:0;padding:0;background:#fff;color:#000}
body{width:360px;font:16px/1.35 -apple-system,BlinkMacSystemFont,Roboto,Arial,sans-serif;letter-spacing:0}
article{width:100%;overflow-wrap:break-word}p{margin:0 0 12px}h1,h2,h3,h4,h5,h6{line-height:1.25;margin:20px 0 12px}
h1{font-size:32px}h2{font-size:24px}h3{font-size:20px}h4{font-size:18px}h5{font-size:16px}h6{font-size:14px}
ul,ol{padding-left:24px;margin:8px 0 12px}li>p{margin-bottom:8px}blockquote{margin:12px 0;padding-left:12px;border-left:3px solid #adb5bd;color:#495057}
a{color:#4263eb}img{display:inline-block;max-width:100%}img:not([height]){height:auto}pre{display:block;overflow:auto;white-space:pre;background:#f1f3f5;padding:12px;margin:12px 0}
code{font-family:Menlo,monospace;font-size:14px}table{display:block;overflow:auto;width:max-content;max-width:100%;border-collapse:collapse;margin:12px 0}
th,td{border:1px solid #dee2e6;padding:8px;text-align:left}th{background:#f1f3f5}hr{margin:16px 0;border:0;border-top:1px solid #adb5bd}
.task-list-item{list-style-type:none}.task-list-item-checkbox{margin-right:6px}[hidden]{display:none!important}
`;
const probe = `
window.referenceReady=false;
window.marklineReference=function(){
 const root=document.getElementById('content');
 const list=s=>Array.from(root.querySelectorAll(s));
 const text=e=>e.textContent;
 return {text:text(root),headings:list('h1,h2,h3,h4,h5,h6').map(e=>({title:text(e),level:Number(e.tagName[1])})),
 codes:list('pre>code').map(e=>({language:(e.className.match(/language-(\\S+)/)||[])[1]||'',text:text(e)})),
 links:list('a[href]').map(e=>({text:text(e),url:e.getAttribute('href')})),
 images:list('img').map(e=>({alt:e.alt,complete:e.complete&&e.naturalWidth>0,width:e.getBoundingClientRect().width,height:e.getBoundingClientRect().height})),
 tasks:list('input[type=checkbox]').map(e=>({checked:e.checked})),tables:list('table').length,
 blocks:Array.from(root.children).map(e=>({tag:e.tagName.toLowerCase(),text:text(e),top:e.getBoundingClientRect().top+scrollY,bottom:e.getBoundingClientRect().bottom+scrollY})),
 height:Math.max(root.scrollHeight,document.documentElement.scrollHeight),width:root.getBoundingClientRect().width};
};
Promise.all(Array.from(document.images).map(e=>e.complete?Promise.resolve():new Promise(r=>{e.onload=r;e.onerror=r})))
 .then(()=>document.fonts.ready).then(()=>requestAnimationFrame(()=>requestAnimationFrame(()=>{window.referenceReady=true})));
`;
let count = 0;
const ids = new Set();
for (const entry of manifest.cases) {
  if (ids.has(entry.id)) throw new Error('Duplicate id: ' + entry.id);
  ids.add(entry.id);
  const source = fs.readFileSync(path.join(root, entry.markdown));
  const hash = crypto.createHash('sha256').update(source).digest('hex');
  if (source.length < 8192 || hash !== entry.sha256) throw new Error('Source size/hash mismatch: ' + entry.id);
  for (const sentinel of entry.sentinels) if (!source.includes(sentinel)) throw new Error('Missing sentinel: ' + sentinel);
  const html = '<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=360,initial-scale=1">' +
    '<meta name="referrer" content="no-referrer"><title>' + md.utils.escapeHtml(entry.title) + '</title><style>' + css +
    '</style></head><body><article id="content">' + md.render(source.toString('utf8')) + '</article><script>' + probe + '</script></body></html>\n';
  const destination = path.join(root, entry.html);
  if (check) {
    if (!fs.existsSync(destination) || fs.readFileSync(destination, 'utf8') !== html) throw new Error('Stale reference HTML: ' + entry.id);
  } else fs.writeFileSync(destination, html);
  ++count;
}
console.log(`${check ? 'Verified' : 'Generated'} ${count} offline markdown-it@15.0.3 reference pages`);
