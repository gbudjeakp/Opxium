// Light / dark toggle shared by every docs page.
// The saved choice is applied before first paint by a small inline script in each page's <head>.
// With no saved choice the page follows the system setting.
(function () {
  var root = document.documentElement;
  var btn = document.getElementById('themeBtn'), label = document.getElementById('themeLabel');
  if (!btn || !label) return;
  var dark = window.matchMedia('(prefers-color-scheme: dark)');
  function theme() { return root.getAttribute('data-theme') || (dark.matches ? 'dark' : 'light'); }
  function paint() {
    var t = theme();
    label.textContent = t === 'dark' ? 'Light mode' : 'Dark mode';
    btn.setAttribute('aria-label', 'Switch to ' + (t === 'dark' ? 'light' : 'dark') + ' mode');
  }
  btn.addEventListener('click', function () {
    var next = theme() === 'dark' ? 'light' : 'dark';
    root.setAttribute('data-theme', next);
    try { localStorage.setItem('opx-theme', next); } catch (e) {}
    paint();
  });
  if (dark.addEventListener) dark.addEventListener('change', paint);
  paint();
})();
