#!/usr/bin/env python3
"""Build the docs site: docs-src/*.md + docs-src/_home.html -> docs/index.html

One static page with a sidebar, no runtime dependencies (works from any static server and
from GitHub Pages with .nojekyll). Needs the `markdown` package: pip install markdown

Usage: python3 tools/build-docs.py [--check]
  --check  exit 1 if docs/index.html is out of date instead of writing it
"""
import html
import os
import re
import sys

import markdown

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "docs-src")
OUT = os.path.join(ROOT, "docs", "index.html")

TEMPLATE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Opxium: a small engine for 2.5D games</title>
<meta name="description" content="Opxium is a lightweight Vulkan game engine written in C, built for tile-based 2.5D games.">
<style>
:root { --bg:#0d0f17; --panel:#151927; --line:#262c42; --text:#e6e9f5; --muted:#9aa3c0;
        --accent:#7aa2ff; --accent2:#b78cff; --side:268px; }
* { box-sizing:border-box; }
html { scroll-behavior:smooth; scroll-padding-top:72px; }
body { margin:0; background:var(--bg); color:var(--text);
       font:16px/1.65 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif; }
a { color:var(--accent); text-decoration:none; } a:hover { text-decoration:underline; }
code,pre { font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace; }
.skip { position:absolute; left:-999px; } .skip:focus { left:8px; top:8px; background:var(--panel); padding:8px; z-index:99; }

.sidebar { position:fixed; inset:0 auto 0 0; width:var(--side); overflow-y:auto; padding:24px 18px;
           background:#0a0c13; border-right:1px solid var(--line); z-index:20; }
.brand { display:block; font-weight:800; font-size:21px; letter-spacing:.5px; color:var(--text); margin:0 8px 22px; }
.brand span { color:var(--accent); } .brand:hover { text-decoration:none; }
.sidebar a.nav { display:block; padding:6px 10px; margin:1px 0; border-radius:6px; color:var(--muted); font-size:14.5px; }
.sidebar a.nav:hover { color:var(--text); background:var(--panel); text-decoration:none; }
.sidebar a.nav.active { color:var(--text); background:var(--panel); box-shadow:inset 2px 0 var(--accent); }
.sidebar .group { margin:18px 10px 6px; font-size:11.5px; letter-spacing:1.4px; text-transform:uppercase; color:#5d6685; }
.sidebar .ext { margin-top:22px; padding-top:14px; border-top:1px solid var(--line); }

.topbar { display:none; position:sticky; top:0; z-index:15; align-items:center; gap:12px; height:52px; padding:0 16px;
          background:rgba(13,15,23,.92); backdrop-filter:blur(8px); border-bottom:1px solid var(--line); }
.topbar button { background:none; border:1px solid var(--line); color:var(--text); border-radius:8px; padding:5px 10px; font-size:18px; cursor:pointer; }
.overlay { display:none; position:fixed; inset:0; background:rgba(0,0,0,.55); z-index:18; }

main { margin-left:var(--side); }
article { max-width:860px; margin:0 auto; padding:0 36px; }
section.page { padding:64px 0 40px; border-bottom:1px solid var(--line); }
section.page:first-child { padding-top:40px; }
h1 { font-size:36px; line-height:1.15; margin:0 0 20px; letter-spacing:-.5px; }
h2 { font-size:25px; margin:40px 0 12px; letter-spacing:-.2px; }
h3 { font-size:19px; margin:28px 0 8px; }
h1,h2,h3 { position:relative; }
.anchor { margin-left:8px; opacity:0; color:var(--muted); font-weight:400; } h1:hover .anchor,h2:hover .anchor,h3:hover .anchor { opacity:1; }
p,li { color:#cdd3ea; } ul,ol { padding-left:24px; } li { margin:4px 0; }
code { background:var(--panel); border:1px solid var(--line); border-radius:5px; padding:1px 6px; font-size:.9em; color:#dfe4f7; }
pre { position:relative; background:var(--panel); border:1px solid var(--line); border-radius:10px; padding:16px 18px; overflow-x:auto; line-height:1.6; font-size:13.5px; }
pre code { background:none; border:0; padding:0; font-size:inherit; }
button.copy { position:absolute; top:8px; right:8px; background:#0d0f17; border:1px solid var(--line); color:var(--muted); border-radius:6px; padding:2px 9px; font-size:12px; cursor:pointer; opacity:0; }
pre:hover button.copy,button.copy:focus { opacity:1; }
.table-wrap { overflow-x:auto; margin:16px 0; border:1px solid var(--line); border-radius:10px; }
table { border-collapse:collapse; width:100%; font-size:14.5px; }
th,td { text-align:left; padding:9px 14px; border-bottom:1px solid var(--line); vertical-align:top; } tr:last-child td { border-bottom:0; }
th { background:var(--panel); color:var(--text); }
.callout { border-left:3px solid var(--accent); background:var(--panel); border-radius:0 8px 8px 0; padding:2px 18px; margin:20px 0; }
.callout.important { border-color:#ff7a90; }
.callout.note::before,.callout.important::before { display:block; margin-top:10px; font-size:12px; font-weight:700; letter-spacing:1.2px; text-transform:uppercase; color:var(--accent); }
.callout.note::before { content:"Note"; } .callout.important::before { content:"Important"; color:#ff7a90; }
hr { border:0; border-top:1px solid var(--line); }

/* Home */
.hero { text-align:center; padding:56px 0 24px; }
.tag { display:inline-block; padding:4px 14px; border:1px solid var(--line); border-radius:999px; color:var(--muted); font-size:13px; margin-bottom:22px; }
.hero-title { font-size:clamp(38px,6vw,64px); line-height:1.05; letter-spacing:-1.5px; margin:0 0 18px; }
.hero-title em { font-style:normal; background:linear-gradient(90deg,var(--accent),var(--accent2)); -webkit-background-clip:text; background-clip:text; color:transparent; }
.lead { max-width:620px; margin:0 auto 28px; color:var(--muted); font-size:18px; }
.buttons { display:flex; gap:12px; justify-content:center; flex-wrap:wrap; }
.btn { padding:11px 24px; border-radius:10px; font-weight:600; border:1px solid var(--line); color:var(--text); } .btn:hover { border-color:var(--accent); text-decoration:none; }
.btn.primary { background:linear-gradient(90deg,var(--accent),var(--accent2)); border:0; color:#0d0f17; }
.terminal { max-width:520px; margin:40px auto 0; text-align:left; background:var(--panel); border:1px solid var(--line); border-radius:12px; overflow:hidden; box-shadow:0 30px 80px rgba(0,0,0,.45); }
.terminal .bar { display:flex; gap:7px; padding:11px 14px; border-bottom:1px solid var(--line); } .terminal .bar i { width:11px; height:11px; border-radius:50%; background:#3a4160; }
.terminal pre { border:0; border-radius:0; margin:0; line-height:1.8; background:none; }
.c { color:#6c7596; } .p { color:var(--accent); }
.home-h { margin-top:56px; } .sub { color:var(--muted); max-width:620px; }
.grid { display:grid; grid-template-columns:repeat(auto-fit,minmax(240px,1fr)); gap:14px; margin:20px 0; }
.card { background:var(--panel); border:1px solid var(--line); border-radius:12px; padding:18px 20px; color:var(--text); transition:border-color .15s,transform .15s; }
a.card:hover { border-color:var(--accent); transform:translateY(-2px); text-decoration:none; }
.card h3 { margin:0 0 6px; font-size:16.5px; } .card p { margin:0; color:var(--muted); font-size:14.5px; }
.split { display:grid; grid-template-columns:1.2fr 1fr; gap:16px; align-items:start; } .split pre { margin:0; }

@media (max-width:900px) {
  .sidebar { transform:translateX(-100%); transition:transform .2s; }
  body.nav-open .sidebar { transform:none; } body.nav-open .overlay { display:block; }
  main { margin-left:0; } .topbar { display:flex; } article { padding:0 20px; } .split { grid-template-columns:1fr; }
}
</style>
</head>
<body>
<a class="skip" href="#content">Skip to content</a>
<div class="topbar"><button id="menuBtn" aria-label="Open navigation" aria-expanded="false">☰</button><strong>Opxium</strong></div>
<div class="overlay" id="overlay"></div>
<nav class="sidebar" id="sidebar" aria-label="Documentation">
  <a class="brand" href="#home">OP<span>X</span>IUM</a>
  <a class="nav" href="#home">Home</a>
@@NAV@@
  <div class="ext">
    <a class="nav" href="https://github.com/gbudjeakp/Opxium">GitHub ↗</a>
  </div>
</nav>
<main id="content"><article>
<section class="page" id="home">
@@HOME@@
</section>
@@PAGES@@
</article></main>
<script>
(function () {
  var body = document.body, btn = document.getElementById('menuBtn');
  function setNav(open) {
    body.classList.toggle('nav-open', open);
    btn.setAttribute('aria-expanded', String(open));
    btn.setAttribute('aria-label', open ? 'Close navigation' : 'Open navigation');
  }
  btn.addEventListener('click', function () { setNav(!body.classList.contains('nav-open')); });
  document.getElementById('overlay').addEventListener('click', function () { setNav(false); });
  document.addEventListener('keydown', function (e) { if (e.key === 'Escape') setNav(false); });
  document.querySelectorAll('.sidebar a').forEach(function (a) { a.addEventListener('click', function () { setNav(false); }); });

  document.querySelectorAll('section.page h1[id], section.page h2[id], section.page h3[id]').forEach(function (h) {
    var a = document.createElement('a');
    a.className = 'anchor'; a.href = '#' + h.id; a.setAttribute('aria-label', 'Link to this section'); a.textContent = '#';
    h.appendChild(a);
  });

  document.querySelectorAll('pre:not(.plain)').forEach(function (pre) {
    var b = document.createElement('button');
    b.className = 'copy'; b.type = 'button'; b.textContent = 'Copy';
    b.addEventListener('click', function () {
      var code = pre.querySelector('code');
      navigator.clipboard.writeText(code ? code.textContent : pre.textContent).then(function () {
        b.textContent = 'Copied'; setTimeout(function () { b.textContent = 'Copy'; }, 1500);
      });
    });
    pre.appendChild(b);
  });

  var links = {};
  document.querySelectorAll('.sidebar a.nav').forEach(function (a) { links[a.getAttribute('href')] = a; });
  var current = null;
  function activate(id) {
    var link = links['#' + id]; if (!link || link === current) return;
    if (current) current.classList.remove('active');
    link.classList.add('active'); current = link;
  }
  if ('IntersectionObserver' in window) {
    var io = new IntersectionObserver(function (entries) {
      entries.forEach(function (e) { if (e.isIntersecting) activate(e.target.id.replace(/-section$/, '')); });
    }, { rootMargin: '-10% 0px -80% 0px' });
    document.querySelectorAll('section.page').forEach(function (s) { io.observe(s); });
  }
  activate('home');
})();
</script>
</body>
</html>
"""


def slugify(text):
    text = re.sub(r"<[^>]+>", "", text)
    text = html.unescape(text).lower()
    text = re.sub(r"[^a-z0-9\s-]", "", text)
    return re.sub(r"[\s]+", "-", text.strip())


def parse_front_matter(text):
    meta = {}
    m = re.match(r"^---\n(.*?)\n---\n", text, re.S)
    if not m:
        return meta, text
    for line in m.group(1).splitlines():
        if ":" in line:
            k, v = line.split(":", 1)
            meta[k.strip()] = v.strip()
    return meta, text[m.end():]


def convert_callouts(body):
    # kramdown style "{: .note }" on its own line before a paragraph
    return re.sub(
        r"^\{: \.(note|important) \}\n(.+?)(?=\n\n|\Z)",
        lambda m: '<div class="callout %s" markdown="1">\n\n%s\n\n</div>' % (m.group(1), m.group(2)),
        body, flags=re.S | re.M)


def rewrite_links(body, page_slug, slugs, errors):
    def fix(m):
        target = m.group(1)
        if re.match(r"^(https?:|mailto:|#)", target):
            return m.group(0)
        page, _, frag = target.partition("#")
        if page not in slugs:
            errors.append("%s: link to unknown page '%s'" % (page_slug, target))
            return m.group(0)
        return 'href="#%s"' % (page + ("-" + frag if frag else ""))
    return re.sub(r'href="([^"]*)"', fix, body)


def render_page(slug, meta, body):
    md = markdown.Markdown(extensions=["tables", "fenced_code", "md_in_html"])
    rendered = md.convert(convert_callouts(body))

    first_h1 = [True]

    def heading(m):
        level, attrs, inner = m.group(1), m.group(2), m.group(3)
        if level == "1" and first_h1[0]:
            first_h1[0] = False
            return '<h1 id="%s">%s</h1>' % (slug, inner)
        return '<h%s id="%s-%s">%s</h%s>' % (level, slug, slugify(inner), inner, level)

    rendered = re.sub(r"<h([1-3])([^>]*)>(.*?)</h\1>", heading, rendered, flags=re.S)
    rendered = re.sub(r"<table>", '<div class="table-wrap"><table>', rendered)
    rendered = rendered.replace("</table>", "</table></div>")
    if first_h1[0]:  # page without an h1: use the front-matter title
        rendered = '<h1 id="%s">%s</h1>\n' % (slug, html.escape(meta["title"])) + rendered
    return '<section class="page" id="%s-section">\n%s\n</section>' % (slug, rendered)


def build():
    pages = []
    for name in sorted(os.listdir(SRC)):
        if not name.endswith(".md"):
            continue
        with open(os.path.join(SRC, name), encoding="utf-8") as f:
            meta, body = parse_front_matter(f.read())
        if "title" not in meta:
            sys.exit("%s: missing 'title' in front matter" % name)
        pages.append((float(meta.get("nav_order", 999)), name[:-3], meta, body))
    pages.sort()
    slugs = {slug for _, slug, _, _ in pages}

    errors = []
    sections = []
    nav = []
    for _, slug, meta, body in pages:
        section = render_page(slug, meta, body)
        sections.append(rewrite_links(section, slug, slugs, errors))
        nav.append('  <a class="nav" href="#%s">%s</a>' % (slug, html.escape(meta["title"])))

    with open(os.path.join(SRC, "_home.html"), encoding="utf-8") as f:
        home = rewrite_links(f.read(), "home", slugs, errors)

    out = (TEMPLATE.replace("@@NAV@@", "\n".join(nav))
           .replace("@@HOME@@", home)
           .replace("@@PAGES@@", "\n".join(sections)))

    # Every in-page link must point at a real id
    ids = set(re.findall(r'\sid="([^"]+)"', out))
    for target in sorted(set(re.findall(r'href="#([^"]+)"', out))):
        if target not in ids and target != "content":
            errors.append("dangling link: #%s" % target)
    if errors:
        sys.exit("docs build failed:\n  " + "\n  ".join(errors))
    return out


def main():
    out = build()
    if "--check" in sys.argv:
        current = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if current != out:
            sys.exit("docs/index.html is out of date. Run: make docs-build")
        print("docs/index.html is up to date")
        return
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(out)
    open(os.path.join(os.path.dirname(OUT), ".nojekyll"), "w").close()
    print("Wrote %s (%d KB)" % (os.path.relpath(OUT, ROOT), len(out) // 1024))


if __name__ == "__main__":
    main()
