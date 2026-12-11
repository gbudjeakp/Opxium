#!/usr/bin/env node
// Draws the roadmap's isometric factory and writes it into docs/roadmap.html
// between <!-- factory-art:start --> and <!-- factory-art:end -->.
// Run via: make factory-art   (Node only; the page itself needs no build step)
const fs = require('fs');
const path = require('path');

const TW = 44, TH = 22, DZ = 20;           // isometric 2:1 projection
const P = (x, y, z) => [(x - y) * TW / 2, (x + y) * TH / 2 - z * DZ];
const num = (n) => +n.toFixed(1);
const poly = (pts) => pts.map((p) => num(p[0]) + ',' + num(p[1])).join(' ');

// The single source for the roadmap: the factory art and the station tiles are both generated
// from this. status: built | next | planned. prio is the order planned work will be done in.
const LANES_FULL = [
  { id: 'l-render', name: 'Rendering', tag: 'Gets pictures on screen.', st: [
    { sym: 'Vk', status: 'built', title: 'Vulkan core', text: 'Window, swapchain, render pass and frame sync. Runs on MoltenVK too.' },
    { sym: 'Ui', status: 'built', title: '2D UI renderer', text: 'Batched rectangles and text, with Clay layouts and mouse input.' },
    { sym: 'Sp', status: 'built', title: 'Sprite renderer', text: 'PNG sprites, sprite sheets, animation, layer and depth sorting, and a flat, top-down 2.5D or isometric camera. Draws tilemaps with cliff faces.' },
    { sym: 'Rz', status: 'planned', prio: 6, title: 'Resize and depth', text: 'Rebuild the swapchain when the window resizes, and add a depth buffer if the camera needs one.' } ] },
  { id: 'l-map', name: 'Map', tag: 'Makes the world the game happens in.', st: [
    { sym: 'Tm', status: 'built', title: 'Tilemap', text: 'Tiles with an id, a height and flags (blocked, one-way, hazard). JSON load and save.' },
    { sym: 'Tg', status: 'built', title: 'Terrain generator', text: 'Seeded noise islands that come out the same on every platform.' },
    { sym: 'Mg', status: 'planned', prio: 4, title: 'More generators', text: 'Caves and rooms, rivers, and biome rules.' } ] },
  { id: 'l-move', name: 'Movement', tag: 'Gets things across the map.', st: [
    { sym: 'Tc', status: 'built', title: 'Tile collision', text: 'Box movement that slides along walls and respects step height.' },
    { sym: 'Pf', status: 'built', title: 'A* pathfinding', text: 'Height limits, diagonals, and no cutting corners.' },
    { sym: 'Px', status: 'planned', prio: 3, title: 'Pathfinding extras', text: 'Path smoothing, a request queue, and jump-point search for large maps.' },
    { sym: 'Rc', status: 'next', prio: 1, title: 'Tile raycasts', text: 'Line of sight and picking across the grid, in both top-down and side view.' } ] },
  { id: 'l-sim', name: 'Simulation', tag: 'Keeps the game running the same at any frame rate.', st: [
    { sym: 'Ft', status: 'built', title: 'Fixed timestep', text: 'Frame-rate independent updates, with a fixed-update callback.' },
    { sym: 'Ec', status: 'built', title: 'ECS systems', text: 'The engine runs your systems in the update and fixed-update phases.' },
    { sym: 'Ph', status: 'built', title: '3D physics', text: 'Box and sphere colliders with impulse response, plus the math library.' },
    { sym: 'Gb', status: 'built', title: 'Gravity bodies', text: '2.5D bodies that jump and fall off ledges, and side-view platformer bodies with one-way platforms, coyote time and jump buffering.' },
    { sym: 'Sl', status: 'planned', prio: 5, title: 'Slopes and moving platforms', text: 'Slopes, moving platforms, ladders, and 2D shape colliders for bodies.' } ] },
  { id: 'l-plumb', name: 'Plumbing', tag: 'Gets a game from files to a running window.', st: [
    { sym: 'Pl', status: 'built', title: 'Project layout', text: 'Standard folders enforced at startup, plus <code>make project</code>.' },
    { sym: 'Ai', status: 'built', title: 'Action input', text: 'Keyboard, mouse and gamepad buttons mapped by <code>controls.json</code>.' },
    { sym: 'Au', status: 'built', title: 'Audio', text: 'miniaudio playback of WAV, MP3, FLAC and OGG, streaming music and generated tones.' },
    { sym: 'As', status: 'built', title: 'Assets and scenes', text: 'Cached loading from <code>assets/</code> and <code>audio/</code>, and <code>scenes/*.json</code> with entity spawners and scene switching.' },
    { sym: 'Ix', status: 'planned', prio: 2, title: 'Input extras', text: 'Analog sticks and triggers, and rebinding at runtime.' },
    { sym: 'Sv', status: 'planned', prio: 7, title: 'Save data', text: 'Saving and loading game state to disk.' } ] },
];
const LANES = LANES_FULL.map((l) => ({ name: l.name, st: l.st.map((s) => [s.sym, s.status]) }));

const X0 = 6.2, SLOT = 2.6, GAP = 1.9, LANE_GAP = 6.0, BELT_Z = 0.25;
const MAXN = Math.max(...LANES.map((l) => l.st.length));
const X_END = X0 + (MAXN - 1) * (SLOT + GAP) + SLOT + 0.6;
const out = [];

function box(x0, y0, z0, x1, y1, z1, cls) {
  out.push(`<polygon class="${cls}-l" points="${poly([P(x0, y1, z1), P(x1, y1, z1), P(x1, y1, z0), P(x0, y1, z0)])}"/>`);
  out.push(`<polygon class="${cls}-r" points="${poly([P(x1, y0, z1), P(x1, y1, z1), P(x1, y1, z0), P(x1, y0, z0)])}"/>`);
  out.push(`<polygon class="${cls}-t" points="${poly([P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)])}"/>`);
}

function wire(x0, y0, z0, x1, y1, z1) {
  const t = [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)];
  const l = [P(x0, y1, z1), P(x1, y1, z1), P(x1, y1, z0), P(x0, y1, z0)];
  const r = [P(x1, y0, z1), P(x1, y1, z1), P(x1, y1, z0), P(x1, y0, z0)];
  [l, r, t].forEach((f) => out.push(`<polygon class="wire" points="${poly(f)}"/>`));
}

// Text lying on a horizontal plane at height z, reading along +x
function flatText(text, x, y, z, size, cls, anchor) {
  const [sx, sy] = P(x, y, z);
  out.push(`<text class="${cls}" transform="translate(${num(sx)} ${num(sy)}) matrix(22 11 -22 11 0 0)" font-size="${size}" text-anchor="${anchor || 'middle'}" dominant-baseline="central">${text}</text>`);
}

function belt(x0, y0, x1, y1) { box(x0, y0, 0, x1, y1, BELT_Z, 'belt'); }

// Platform the whole line stands on
const LAST_LY = (LANES.length - 1) * LANE_GAP;
const OUT_Y = LAST_LY + SLOT + 1.2;
const PX0 = -1.2, PY0 = -1.6, PX1 = X_END + 3.6, PY1 = OUT_Y + 3.2 + 1.6;
box(PX0, PY0, -0.55, PX1, PY1, 0, 'plate');

LANES.forEach((lane, i) => {
  const ly = i * LANE_GAP;
  flatText('Line ' + (i + 1), 0.4, ly + SLOT / 2, 0, 0.5, 'lane', 'start');

  belt(X0 - 0.9, ly + SLOT / 2 - 0.4, X_END, ly + SLOT / 2 + 0.4);

  // Belt centre line: moving where the line is built, dotted past the last built machine
  const lastBuilt = lane.st.reduce((m, s, k) => (s[1] === 'built' ? k : m), -1);
  const cy = ly + SLOT / 2;
  const builtEnd = lastBuilt < 0 ? X0 : X0 + lastBuilt * (SLOT + GAP) + SLOT;
  const a = P(X0 - 0.9, cy, BELT_Z), b = P(builtEnd, cy, BELT_Z), c = P(X_END, cy, BELT_Z);
  out.push(`<line class="flow" x1="${num(a[0])}" y1="${num(a[1])}" x2="${num(b[0])}" y2="${num(b[1])}"/>`);
  out.push(`<line class="idle" x1="${num(b[0])}" y1="${num(b[1])}" x2="${num(c[0])}" y2="${num(c[1])}"/>`);

  lane.st.forEach(([sym, status], k) => {
    const mx = X0 + k * (SLOT + GAP);
    const z1 = status === 'next' ? 2.8 : 1.5;
    if (status === 'planned') {
      wire(mx, ly, BELT_Z, mx + SLOT, ly + SLOT, z1);
      flatText(sym, mx + SLOT / 2, ly + SLOT / 2, z1, 0.85, 'sym-planned');
      return;
    }
    const cls = status === 'next' ? 'next' : 'built';
    box(mx, ly, BELT_Z, mx + SLOT, ly + SLOT, z1, cls);
    // A smaller unit on the roof; its position varies a little so the line is not uniform
    const dx = 0.25 + ((i * 3 + k * 5) % 3) * 0.3;
    box(mx + dx, ly + 0.3, z1, mx + dx + 0.8, ly + 1.1, z1 + 0.45, cls + '2');
    flatText(sym, mx + SLOT * 0.64, ly + SLOT * 0.64, z1, 0.85, 'sym-' + cls);
  });
});

// Collector belt carrying everything to the output
belt(X_END, SLOT / 2 - 0.4, X_END + 1, OUT_Y);
const g1 = P(X_END + 0.5, SLOT / 2 - 0.4, BELT_Z), g2 = P(X_END + 0.5, OUT_Y, BELT_Z);
out.push(`<line class="idle" x1="${num(g1[0])}" y1="${num(g1[1])}" x2="${num(g2[0])}" y2="${num(g2[1])}"/>`);

// Output: not built yet
wire(X_END - 1.1, OUT_Y, BELT_Z, X_END + 2.1, OUT_Y + 3.2, 2.4);
flatText('Game', X_END + 0.5, OUT_Y + 1.6, 2.4, 0.8, 'sym-planned');

// Extents for the viewBox
let minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
[[PX0, PY0, 0], [PX1, PY0, 0], [PX1, PY1, -0.55], [PX0, PY1, -0.55], [PX0, PY0, 2.9], [PX1, PY0, 0.5]].forEach(([x, y, z]) => {
  const [sx, sy] = P(x, y, z);
  minX = Math.min(minX, sx); maxX = Math.max(maxX, sx); minY = Math.min(minY, sy); maxY = Math.max(maxY, sy);
});
const pad = 16;
const vb = [minX - pad, minY - pad, maxX - minX + 2 * pad, maxY - minY + 2 * pad].map(Math.round).join(' ');

const svg = `<svg class="factory-svg" viewBox="${vb}" role="img" aria-labelledby="factory-title factory-desc">
<title id="factory-title">The Opxium production line</title>
<desc id="factory-desc">An isometric factory with five conveyor lanes: rendering, map, movement, simulation and game plumbing. Solid machines are built, the tall dark one (tile raycasts) is next, and outlined machines are planned. All lanes feed an outlined output block marked Game.</desc>
${out.join('\n')}
</svg>`;

const file = path.join(__dirname, '..', 'docs', 'roadmap.html');
const html = fs.readFileSync(file, 'utf8');
const start = '<!-- factory-art:start -->', end = '<!-- factory-art:end -->';
const i0 = html.indexOf(start), i1 = html.indexOf(end);
if (i0 < 0 || i1 < 0) { console.error('markers not found in docs/roadmap.html'); process.exit(1); }
let out2 = html.slice(0, i0 + start.length) + '\n' + svg + '\n' + html.slice(i1);

// The station tiles, numbered in lane order
let n = 0;
const lanesHtml = LANES_FULL.map((lane, li) => {
  const tiles = lane.st.map((s) => {
    n++;
    const label = s.status === 'built' ? 'Built' : s.status === 'next' ? 'Next up · #' + s.prio : 'Planned · #' + s.prio;
    return '      <li class="st ' + s.status + '" data-status="' + s.status + '"><i>' + String(n).padStart(2, '0') + '</i><b>' + s.sym + '</b><h3>' + s.title + '</h3><p>' + s.text + '</p><div class="state"><span>' + label + '</span></div></li>';
  }).join('\n');
  return '  <section class="lane" aria-labelledby="' + lane.id + '">\n    <div class="lane-head"><span class="line-no">Line ' + (li + 1) + '</span><h2 id="' + lane.id + '">' + lane.name + '</h2><p>' + lane.tag + '</p></div>\n    <ol class="line" style="--n:' + lane.st.length + '">\n' + tiles + '\n    </ol>\n  </section>';
}).join('\n\n');
const ls = '<!-- lanes:start -->', le = '<!-- lanes:end -->';
const j0 = out2.indexOf(ls), j1 = out2.indexOf(le);
if (j0 < 0 || j1 < 0) { console.error('lane markers not found in docs/roadmap.html'); process.exit(1); }
out2 = out2.slice(0, j0 + ls.length) + '\n' + lanesHtml + '\n  ' + out2.slice(j1);
fs.writeFileSync(file, out2);
console.log('Wrote factory art into docs/roadmap.html (' + Math.round(svg.length / 1024) + ' KB, viewBox ' + vb + ')');
