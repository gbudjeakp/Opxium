// Shared by every docs page: builds the sidebar and runs the theme control.
// The saved theme is applied before first paint by a small inline script in each page's <head>.
// Until a theme is picked nothing is saved and the page follows the system setting.
(function () {
  var root = document.documentElement, body = document.body;
  var page = body.getAttribute('data-page') || 'index';

  var NAV = [
    { id: 'home', label: 'Home', sym: 'Op', skip: true },
    { group: 'Learn', items: [
      { id: 'learn-c', label: 'Learn C', sym: 'C', page: 'learn-c.html', skip: true },
      { id: 'tutorial', label: 'Tutorial', sym: 'Tu', page: 'tutorial.html', skip: true } ] },
    { group: 'Start here', items: [
      { id: 'overview', label: 'Overview', sym: 'Ov' },
      { id: 'getting-started', label: 'Getting started', sym: 'Gs' },
      { id: 'how-it-works', label: 'How it works', sym: 'Hw' },
      { id: 'project-structure', label: 'Project structure', sym: 'Ps' } ] },
    { group: 'Engine', items: [
      { id: 'architecture', label: 'Architecture', sym: 'Ar' },
      { id: 'input', label: 'Input', sym: 'In' },
      { id: 'renderer', label: 'Renderer', sym: 'Rd' },
      { id: 'scenes', label: 'Assets and levels', sym: 'As' },
      { id: 'mapfiles', label: 'Tiled and LDtk', sym: 'Mi' },
      { id: 'art', label: 'Art and animation', sym: 'An' },
      { id: 'shaders', label: 'Shaders', sym: 'Sh' },
      { id: 'particles', label: 'Particles', sym: 'Pt' },
      { id: 'sprites', label: 'Sprites and camera', sym: 'Sp' },
      { id: 'ui', label: 'UI (Clay)', sym: 'Ui' },
      { id: 'widgets', label: 'Controls', sym: 'Wd' },
      { id: 'audio', label: 'Audio', sym: 'Au' },
      { id: 'saves', label: 'Saves', sym: 'Sv' },
      { id: 'world', label: 'World', sym: 'Wo' },
      { id: 'tiletools', label: 'Tile tools', sym: 'Tt' },
      { id: 'ecs', label: 'ECS', sym: 'Ec' },
      { id: 'physics', label: 'Physics', sym: 'Ph' },
      { id: 'gravity', label: 'Gravity modes', sym: 'Gm' },
      { id: 'movers', label: 'Movers', sym: 'Mv' },
      { id: 'math', label: 'Maths', sym: 'Ma' },
      { id: 'story', label: 'Stories and stats', sym: 'St' },
      { id: 'gameplay', label: 'Gameplay helpers', sym: 'Gp' },
      { id: 'translate', label: 'Languages', sym: 'Tr' },
      { id: 'together', label: 'Playing together', sym: 'Pl' },
      { id: 'workshop', label: 'Editor and tests', sym: 'Ed' } ] },
    { group: 'Planning', items: [
      { id: 'roadmap', label: 'Roadmap', sym: 'Rm', page: 'roadmap.html' } ] }
  ];

  function link(item) {
    var href = item.page ? item.page : (page === 'index' ? '' : 'index.html') + '#' + item.id;
    var current = item.page === page + '.html';
    return '<a class="nav" data-nav' + (item.skip ? ' data-skip' : '') + ' href="' + href + '"' + (current ? ' aria-current="page"' : '') + '>' +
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
    '<div class="side-foot"><span data-theme-control></span><a href="https://github.com/gbudjeakp/Opxium">GitHub</a></div></aside>';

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

  // Theme control: Light / Dark (follows the system until one is picked). Any element with data-theme-control gets one.
  var ICONS = {
    light: '<svg viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="3" fill="currentColor"/><path d="M8 1v2M8 13v2M1 8h2M13 8h2M3 3l1.4 1.4M11.6 11.6L13 13M3 13l1.4-1.4M11.6 4.4L13 3" stroke="currentColor" stroke-width="1.6" stroke-linecap="round"/></svg>',
    dark: '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M13.5 9.6A5.8 5.8 0 0 1 6.4 2.5a5.8 5.8 0 1 0 7.1 7.1z" fill="currentColor"/></svg>'
  };
  var LABELS = { light: 'Light', dark: 'Dark' };
  var systemDark = window.matchMedia('(prefers-color-scheme: dark)');
  // Placeholders further down the page are not parsed yet, so mount again once the document is ready
  function mount() {
    document.querySelectorAll('[data-theme-control]').forEach(function (host) {
      if (host.firstChild) return;
      host.innerHTML = '<span class="seg" role="radiogroup" aria-label="Colour theme">' +
        ['light', 'dark'].map(function (m) {
          return '<button type="button" role="radio" aria-checked="false" data-mode="' + m + '" aria-label="' + LABELS[m] + '" title="' + LABELS[m] + '">' + ICONS[m] + '</button>';
        }).join('') + '</span>';
    });
    paint();
  }

  function mode() { var t = root.getAttribute('data-theme'); return t === 'light' || t === 'dark' ? t : (systemDark.matches ? 'dark' : 'light'); }
  function paint() {
    var m = mode();
    document.querySelectorAll('.seg button').forEach(function (b) { b.setAttribute('aria-checked', String(b.getAttribute('data-mode') === m)); });
  }
  function setMode(m) {
    root.setAttribute('data-theme', m);
    try { localStorage.setItem('opx-theme', m); } catch (e) {}
    paint();
  }
  document.addEventListener('click', function (e) {
    var b = e.target.closest && e.target.closest('.seg button');
    if (b) setMode(b.getAttribute('data-mode'));
  });
  if (systemDark.addEventListener) systemDark.addEventListener('change', paint);
  mount();
  document.addEventListener('DOMContentLoaded', mount);
})();
