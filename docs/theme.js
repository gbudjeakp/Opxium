// Shared by every docs page: builds the sidebar and runs the light/dark switch.
// The saved theme is applied before first paint by a small inline script in each page's <head>.
// With no saved choice the page follows the system setting.
(function () {
  var root = document.documentElement, body = document.body;
  var page = body.getAttribute('data-page') || 'index';

  var NAV = [
    { id: 'home', label: 'Home', sym: 'Op' },
    { group: 'Start here', items: [
      { id: 'overview', label: 'Overview', sym: 'Ov' },
      { id: 'getting-started', label: 'Getting started', sym: 'Gs' },
      { id: 'how-it-works', label: 'How it works', sym: 'Hw' },
      { id: 'project-structure', label: 'Project structure', sym: 'Ps' } ] },
    { group: 'Engine', items: [
      { id: 'architecture', label: 'Architecture', sym: 'Ar' },
      { id: 'input', label: 'Input', sym: 'In' },
      { id: 'renderer', label: 'Renderer', sym: 'Rd' },
      { id: 'ui', label: 'UI (Clay)', sym: 'Ui' },
      { id: 'audio', label: 'Audio', sym: 'Au' },
      { id: 'world', label: 'World', sym: 'Wo' },
      { id: 'ecs', label: 'ECS', sym: 'Ec' },
      { id: 'physics', label: 'Physics', sym: 'Ph' },
      { id: 'math', label: 'Math', sym: 'Ma' } ] },
    { group: 'Planning', items: [
      { id: 'roadmap', label: 'Roadmap', sym: 'Rm', page: 'roadmap.html' } ] }
  ];

  function link(item) {
    var href = item.page ? item.page : (page === 'index' ? '' : 'index.html') + '#' + item.id;
    var current = page === 'roadmap' && item.page === 'roadmap.html';
    return '<a class="nav" data-nav href="' + href + '"' + (current ? ' aria-current="page"' : '') + '>' +
      '<span class="sym">' + item.sym + '</span><span class="lbl">' + item.label + '</span></a>';
  }

  var links = NAV.map(function (n) {
    return n.group ? '<p class="grp">' + n.group + '</p>' + n.items.map(link).join('') : link(n);
  }).join('');

  var brand = '<a class="brand" href="' + (page === 'index' ? '#home' : 'index.html') + '">' +
    '<span class="mark" aria-hidden="true"><i>2.5</i><b>Opx</b><small>Opxium</small></span>Opxium</a>';

  var html =
    '<div class="topbar"><button type="button" id="menuBtn" aria-label="Open menu" aria-expanded="false">\u2630</button>' + brand + '</div>' +
    '<div class="overlay" id="overlay"></div>' +
    '<aside class="side" id="side"><div class="side-top">' + brand + '</div>' +
    '<nav aria-label="Documentation">' + links + '</nav>' +
    '<div class="side-foot"><span class="theme-row"><button class="switch" id="themeBtn" type="button" role="switch" aria-checked="false" aria-label="Dark mode">' +
    '<span class="knob">' +
    '<svg class="sun" viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="3.2" fill="currentColor"/><g stroke="currentColor" stroke-width="1.6" stroke-linecap="round"><path d="M8 1v2M8 13v2M1 8h2M13 8h2M3 3l1.4 1.4M11.6 11.6L13 13M3 13l1.4-1.4M11.6 4.4L13 3"/></g></svg>' +
    '<svg class="moon" viewBox="0 0 16 16" aria-hidden="true"><path d="M13.5 9.6A5.8 5.8 0 0 1 6.4 2.5a5.8 5.8 0 1 0 7.1 7.1z" fill="currentColor"/></svg>' +
    '</span></button><span id="themeLabel">Dark mode</span></span>' +
    '<a href="https://github.com/gbudjeakp/Opxium">GitHub</a></div></aside>';

  var holder = document.createElement('div');
  holder.innerHTML = html;
  var ref = document.currentScript; // insert before this script, in order
  while (holder.firstChild) body.insertBefore(holder.firstChild, ref);
  body.classList.add('has-side');

  // Phone menu
  var menuBtn = document.getElementById('menuBtn');
  function setNav(open) {
    body.classList.toggle('nav-open', open);
    menuBtn.setAttribute('aria-expanded', String(open));
    menuBtn.setAttribute('aria-label', open ? 'Close menu' : 'Open menu');
  }
  menuBtn.addEventListener('click', function () { setNav(!body.classList.contains('nav-open')); });
  document.getElementById('overlay').addEventListener('click', function () { setNav(false); });
  document.addEventListener('keydown', function (e) { if (e.key === 'Escape') setNav(false); });
  document.getElementById('side').addEventListener('click', function (e) { if (e.target.closest('a')) setNav(false); });

  // Light / dark switch
  var btn = document.getElementById('themeBtn');
  var dark = window.matchMedia('(prefers-color-scheme: dark)');
  function theme() { return root.getAttribute('data-theme') || (dark.matches ? 'dark' : 'light'); }
  function paint() { btn.setAttribute('aria-checked', String(theme() === 'dark')); }
  btn.addEventListener('click', function () {
    var next = theme() === 'dark' ? 'light' : 'dark';
    root.setAttribute('data-theme', next);
    try { localStorage.setItem('opx-theme', next); } catch (e) {}
    paint();
  });
  if (dark.addEventListener) dark.addEventListener('change', paint);
  paint();
})();
