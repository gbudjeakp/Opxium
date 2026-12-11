#!/usr/bin/env node
// Fills the code and output blocks of docs/learn-c.html from the real lesson files, so the page
// can never show code that does not compile or output that is out of date.
//   node tools/lessons_doc.js           rewrite the page
//   node tools/lessons_doc.js --check   exit 1 if the page is out of date (make test runs this)
// In the page, each lesson has a pair of markers:
//   <!-- lesson-code:03 -->  ...generated...  <!-- /lesson-code:03 -->
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '..');
const pageFile = path.join(root, 'docs', 'learn-c.html');
const check = process.argv.includes('--check');

const esc = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');

function lessonFiles(num) {
  const dir = path.join(root, 'lessons');
  const entry = fs.readdirSync(dir).find((f) => f.startsWith(num + '-'));
  if (!entry) throw new Error('no lesson ' + num);
  const full = path.join(dir, entry);
  if (fs.statSync(full).isDirectory()) {
    // The header first, then the sources, then main.c last: the order a reader wants them
    const files = fs.readdirSync(full).sort((a, b) => {
      const rank = (f) => (f.endsWith('.h') ? 0 : f === 'main.c' ? 2 : 1);
      return rank(a) - rank(b) || a.localeCompare(b);
    });
    return files.map((f) => ({ name: 'lessons/' + entry + '/' + f, text: fs.readFileSync(path.join(full, f), 'utf8') }));
  }
  return [{ name: 'lessons/' + entry, text: fs.readFileSync(full, 'utf8') }];
}

function block(num) {
  const parts = lessonFiles(num).map((f) =>
    '<span class="file">' + f.name + '</span>\n<pre><code class="language-c">' + esc(f.text.replace(/\n+$/, '')) + '\n</code></pre>');
  const out = fs.readFileSync(path.join(root, 'lessons', 'expected', num + '.txt'), 'utf8').replace(/\n+$/, '');
  parts.push('<p><strong>What it prints:</strong></p>\n<pre class="plain"><code>' + esc(out) + '\n</code></pre>');
  return parts.join('\n');
}

let html = fs.readFileSync(pageFile, 'utf8');
const original = html;
const re = /<!-- lesson-code:(\d\d) -->[\s\S]*?<!-- \/lesson-code:\1 -->/g;
let count = 0;
html = html.replace(re, (m, num) => {
  count++;
  return '<!-- lesson-code:' + num + ' -->\n' + block(num) + '\n<!-- /lesson-code:' + num + ' -->';
});

if (count === 0) { console.error('no lesson markers found in docs/learn-c.html'); process.exit(1); }
if (check) {
  if (html !== original) {
    console.error('docs/learn-c.html is out of date with lessons/. Run: make lessons-doc');
    process.exit(1);
  }
  console.log('learn-c.html matches ' + count + ' lessons');
} else {
  fs.writeFileSync(pageFile, html);
  console.log('Updated ' + count + ' lesson blocks in docs/learn-c.html');
}
