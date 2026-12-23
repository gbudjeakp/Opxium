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
// from this. status: next | planned; finished work leaves the roadmap and is listed under
// "Where things stand" and in the docs. prio is the order planned work will be done in.
const LANES_FULL = [
  { id: 'l-render', name: 'Rendering', tag: 'Gets pictures on screen.', st: [
    { sym: 'Fx', status: 'planned', prio: 12, title: 'Screen effects', text: 'Shaders for the whole screen (bloom, a CRT look, colour grading), and wipes and other changes between levels beyond the fade there is now.' },
    { sym: 'Is', status: 'planned', prio: 8, title: 'Isometric worlds', text: 'Isometric tiles and cliffs from ordinary tile art, isometric maps from Tiled, and clicking, sorting and walking checked on them like the top-down camera.' },
    { sym: 'Lt', status: 'planned', prio: 17, title: 'Lights and shadows', text: 'Lights that glow and flicker, darkness you set per level, shadows cast by solid tiles, and in 2.5D light that falls by height, with cliffs that shade what is below them.' },
    { sym: 'Lc', status: 'planned', prio: 19, title: 'More languages', text: 'Writing that joins its letters or goes from right to left, such as Arabic and Hebrew, and numbers and plurals written the way each language does.' } ] },
  { id: 'l-map', name: 'Map', tag: 'Makes the world the game happens in.', st: [
    { sym: 'Tx', status: 'planned', prio: 13, title: 'More map files', text: 'Tiled XML (<code>.tmx</code>), compressed and infinite maps, flipped and turned tiles, and several tileset pictures in one map.' } ] },
  { id: 'l-move', name: 'Movement', tag: 'Gets things across the map.', st: [
    { sym: 'Eb', status: 'planned', prio: 10, title: 'Enemy behaviours', text: 'Patrol, chase, flee, wander and keep distance, ready to use, built on the state machines there are now.' },
    { sym: 'Ff', status: 'planned', prio: 18, title: 'Flow fields', text: 'Hundreds of units finding their way to one goal at once, for strategy and tower-defence games.' } ] },
  { id: 'l-sim', name: 'Simulation', tag: 'Keeps the game running the same at any frame rate.', st: [
    { sym: 'As', status: 'planned', prio: 11, title: 'Animation states', text: 'Say when to go from idle to run to jump, and the art plays the right clip; events on frames for footsteps and hits.' } ] },
  { id: 'l-story', name: 'Story and menus', tag: 'For games told in words, choices and screens of menus.', st: [
    { sym: 'Rt', status: 'next', prio: 1, title: 'Rich text and logs', text: 'Colours, bold and icons inside a line, text that types itself out, and a scrolling log of what happened.' },
    { sym: 'Iv', status: 'planned', prio: 3, title: 'Items and inventory', text: 'Items described in a file, stacks, carry weight, equipment slots, shops and loot tables with weighted drops.' },
    { sym: 'Tb', status: 'planned', prio: 5, title: 'Turn-based battles', text: 'Turn order by speed, attacks, skills and items, effects that last some turns, and a battle log, for menus or for sprites.' },
    { sym: 'Ct', status: 'planned', prio: 7, title: 'Real-time timers', text: 'Energy that refills and jobs that finish by the clock, even while the game is closed, kept in the save.' } ] },
  { id: 'l-scale', name: 'Speed and scale', tag: 'Keeps a large game fast: big worlds, many things, every core.', st: [
    { sym: 'Jb', status: 'planned', prio: 2, title: 'Worker threads', text: 'A job system, so physics, pathfinding, particles and your own work run on every core of the computer.' },
    { sym: 'Al', status: 'planned', prio: 4, title: 'Loading in the background', text: 'Art, sounds and levels read on another thread while the game runs, with a loading screen or none at all.' },
    { sym: 'Ec', status: 'planned', prio: 6, title: 'ECS for millions', text: 'Entities stored side by side by what they have, so systems run through millions of them without wasting time.' },
    { sym: 'Bw', status: 'planned', prio: 14, title: 'Big worlds', text: 'Maps in chunks that load and unload around the camera, so a world can be far larger than memory.' },
    { sym: 'Mm', status: 'planned', prio: 15, title: 'Memory budgets', text: 'Memory that belongs to a level and goes with it at once, and a report of what each part of the engine uses.' } ] },
  { id: 'l-plumb', name: 'Plumbing', tag: 'Gets a game from files to a running window.', st: [
    { sym: 'Db', status: 'planned', prio: 9, title: 'Debug view', text: 'One key shows the frame times of <code>engine-&gt;stats</code> as a graph, hit boxes, tile flags, paths and areas over the game, and a list of entities to look inside.' },
    { sym: 'Wn', status: 'planned', prio: 16, title: 'Windows', text: 'Build, run and share games on Windows as on macOS and Linux.' } ] },
];
const NEXT = LANES_FULL.flatMap((l) => l.st).find((s) => s.status === 'next');
const LANES = LANES_FULL.map((l) => ({ name: l.name, st: l.st.map((s) => [s.sym, s.status]) }));

const X0 = 6.2, SLOT = 2.6, GAP = 1.9, LANE_GAP = 6.0, BELT_Z = 0.25;
const MAXN = Math.max(...LANES.map((l) => l.st.length));
const X_END = X0 + (MAXN - 1) * (SLOT + GAP) + SLOT + 1.8;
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
const OUT_Y = LAST_LY + SLOT + 4.2;   // far enough that the output never covers the last machine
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
<desc id="factory-desc">An isometric factory with one conveyor lane for each part of the engine: ${LANES_FULL.map((l) => l.name.toLowerCase()).join(', ')}. The tall machine in a contrasting colour is next (${NEXT ? NEXT.title.toLowerCase() : 'nothing'}); outlined ones are planned. All lanes feed an outlined output block marked Game.</desc>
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
  // More than five tiles in a row are too narrow to read, so longer lines wrap onto two rows
  const cols = lane.st.length > 5 ? Math.ceil(lane.st.length / 2) : lane.st.length;
  const tiles = lane.st.map((s, k) => {
    n++;
    const row = k > 0 && k % cols === 0 ? ' row-start' : '';
    const label = s.status === 'built' ? 'Built' : s.status === 'next' ? 'Next up · #' + s.prio : 'Planned · #' + s.prio;
    return '      <li class="st ' + s.status + row + '" data-status="' + s.status + '"><i>' + String(n).padStart(2, '0') + '</i><b>' + s.sym + '</b><h3>' + s.title + '</h3><p>' + s.text + '</p><div class="state"><span>' + label + '</span></div></li>';
  }).join('\n');
  return '  <section class="lane" aria-labelledby="' + lane.id + '">\n    <div class="lane-head"><span class="line-no">Line ' + (li + 1) + '</span><h2 id="' + lane.id + '">' + lane.name + '</h2><p>' + lane.tag + '</p></div>\n    <ol class="line" style="--n:' + cols + '">\n' + tiles + '\n    </ol>\n  </section>';
}).join('\n\n');
const ls = '<!-- lanes:start -->', le = '<!-- lanes:end -->';
const j0 = out2.indexOf(ls), j1 = out2.indexOf(le);
if (j0 < 0 || j1 < 0) { console.error('lane markers not found in docs/roadmap.html'); process.exit(1); }
out2 = out2.slice(0, j0 + ls.length) + '\n' + lanesHtml + '\n  ' + out2.slice(j1);
fs.writeFileSync(file, out2);
console.log('Wrote factory art into docs/roadmap.html (' + Math.round(svg.length / 1024) + ' KB, viewBox ' + vb + ')');
