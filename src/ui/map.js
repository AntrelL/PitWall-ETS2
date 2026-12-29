const calm = matchMedia('(prefers-reduced-motion: reduce)');
// ---- smooth lines ----
// Routes and roads are chains of points. They are drawn as curves that pass exactly through every point, so nothing
// moves away from the measured place; a real corner (a turn sharper than ~50 degrees at one point) stays a corner.
function bend(a, b, c) {                                 // direction of the curve in b, null in a corner
  const ux = b[0] - a[0], uy = b[1] - a[1], vx = c[0] - b[0], vy = c[1] - b[1], u = Math.hypot(ux, uy), v = Math.hypot(vx, vy);
  if (!u || !v || (ux * vx + uy * vy) / (u * v) < .64) return null;
  // The shorter neighbour weighs more: it knows the direction better.
  const x = ux / u * v + vx / v * u, y = uy / u * v + vy / v * u, n = Math.hypot(x, y);
  return [x / n, y / n];
}
function curveTo(path, a, b, da, db) {
  const k = Math.hypot(b[0] - a[0], b[1] - a[1]) / 3;
  if (!da && !db) path.lineTo(b[0], b[1]);
  else path.bezierCurveTo(a[0] + (da ? da[0] * k : (b[0] - a[0]) / 3), a[1] + (da ? da[1] * k : (b[1] - a[1]) / 3), b[0] - (db ? db[0] * k : (b[0] - a[0]) / 3), b[1] - (db ? db[1] * k : (b[1] - a[1]) / 3), b[0], b[1]);
}
function curve(p, path = new Path2D()) {
  const n = p.length, closed = n > 3 && p[0][0] === p[n - 1][0] && p[0][1] === p[n - 1][1];
  if (n < 2) return path;
  const seam = closed ? bend(p[n - 2], p[0], p[1]) : null;
  path.moveTo(p[0][0], p[0][1]);
  for (let i = 1, before = seam; i < n; i++) { const after = i < n - 1 ? bend(p[i - 1], p[i], p[i + 1]) : seam; curveTo(path, p[i - 1], p[i], before, after); before = after; }
  if (closed) path.closePath();
  return path;
}

// ---- map canvas: world x to the right, world z down, so north is up ---------------
class Roads {
  constructor(points) { this.path = new Path2D(); this.line = []; this.dir = null; this.last = null; this.count = 0; this.box = null; this.pts = []; this.add(points); }
  add(points) {
    for (const [x, z, start] of points) {
      // The newest piece waits for the next point, which gives its final direction; tail() draws it meanwhile.
      if (start || !this.last) { this.tail(this.path); this.line = [[x, z]]; this.dir = null; this.path.moveTo(x, z); }
      else {
        const l = this.line;
        if (l.length === 2) { const d = bend(l[0], l[1], [x, z]); curveTo(this.path, l[0], l[1], this.dir, d); this.dir = d; l.shift(); }
        l.push([x, z]);
      }
      this.pts.push([x, z, start]);
      this.last = [x, z]; this.count++;
      const b = this.box ||= [x, z, x, z];
      b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], z); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], z);
    }
  }
  tail(path) { const l = this.line; if (l.length === 2) { path.moveTo(l[0][0], l[0][1]); curveTo(path, l[0], l[1], this.dir, null); } }
  // Closest road segment within r metres, used to align new gates.
  near(x, z, r) {
    let best = null;
    for (let i = 1; i < this.pts.length; i++) {
      const a = this.pts[i - 1], b = this.pts[i];
      if (b[2] || Math.abs(b[0] - x) > r + 80 || Math.abs(b[1] - z) > r + 80) continue;
      const n = nearest([a, b], x, z);
      if (n.off < r && (!best || n.off < best.off)) best = n;
    }
    return best;
  }
}

// ---- backdrop: coasts and borders are real geography in the projection of the game, cities are measured in the game
const landPath = (() => { let p = null; return () => {
  if (p) return p;
  p = new Path2D();
  for (const ring of LAND) { const pts = []; let x = 0, z = 0; for (let i = 0; i < ring.length; i += 2) { x += ring[i]; z += ring[i + 1]; pts.push([x * 10, z * 10]); } pts.push([...pts[0]]); curve(pts, p); }
  return p;
}; })();
const countryLabels = Object.entries(COUNTRY_NAMES).filter(([k]) => k !== 'russia').map(([k, name]) => { const c = CITIES.filter(q => q[1] === k); return { name, n: c.length, x: c.reduce((s, q) => s + q[2], 0) / c.length, z: c.reduce((s, q) => s + q[3], 0) / c.length }; }).sort((a, b) => b.n - a.n);
const MapLayers = { pit: true, fuel: true, service: true, danger: true, plain: true, tracks: true, gates: true, gateNames: true, trail: true, names: true, world: true, roads: true, cities: true, modCities: true, land: true, grid: true, compass: true };
// Until 0.9.3 all markers were one layer, "marks".
const loadLayers = saved => { if (!saved) return; for (const k of Object.keys(MapLayers)) MapLayers[k] = saved[k] ?? (['pit', 'fuel', 'service', 'danger', 'plain'].includes(k) ? saved.marks ?? true : true); };
const markLayer = kind => kind || 'plain', markShown = q => MapLayers[markLayer(q.kind)];
// The panel in the corner of a map: groups of layers, each with a name and a drawing 20 x 20.
const LayerGroups = [
  ['Метки', [['pit', 'Питы', 'M7 16V4h4.2a3.6 3.6 0 0 1 0 7.2H7'], ['fuel', 'Заправка', 'M10 3c2.5 3.6 5 6 5 9a5 5 0 0 1-10 0c0-3 2.5-5.400 5-9z'], ['service', 'Сервис', 'M4 16l6.500-6.500M15.800 6.200l-2.600 2.600-2-2 2.600-2.600a4 4 0 1 0 2 2z'], ['danger', 'Опасность', 'M10 3.500l7 13H3zM10 8.500v4M10 14.300v.2'], ['plain', 'Прочие метки', 'M10 17.500c-3.500-4.500-5-6.700-5-9a5 5 0 0 1 10 0c0 2.300-1.500 4.500-5 9zM10 7v3']]],
  ['Трасса', [['tracks', 'Трассы', 'M6 16.500a3 3 0 0 1-3-3V7a3 3 0 0 1 6 0v5a2 2 0 0 0 4 0V6.500a2 2 0 0 1 4 0v10'], ['gates', 'Линии', 'M3 7h14v6H3zM7.700 7v6M12.300 7v6M3 10h14'], ['gateNames', 'Названия линий', 'M3 6h14v8H3zM6 10h8'], ['trail', 'След машины', 'M3 16.500c5 0 3-6 7-6s2-6 7-7'], ['names', 'Имена пилотов', 'M10 9.500a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM4 17c0-3.500 2.500-5 6-5s6 1.500 6 5']]],
  ['Карта', [['world', 'Дороги игры', 'M10 3v14M3 10h14M10 10l5-5'], ['roads', 'Проеханные дороги', 'M7 3L4 17M13 3l3 14M10 4v2.500M10 9v2.500M10 14v2.500'], ['cities', 'Города', 'M3 17V9h5v8M8 17V4h5v13M13 17v-6h4v6M2 17h16'], ['modCities', 'Города ProMods и новых DLC', 'M3 17V9h5v8M8 17V7h4M2 17h16M15 4v6M12 7h6'], ['land', 'Берега и границы', 'M3 7c2-2 3.500-2 5 0s3.500 2 5 0 3-2 4-1M3 13c2-2 3.500-2 5 0s3.500 2 5 0 3-2 4-1'], ['grid', 'Координаты на сетке', 'M3 7.500h14M3 12.500h14M7.500 3v14M12.500 3v14'], ['compass', 'Компас', 'M10 17.500a7.500 7.500 0 1 0 0-15 7.500 7.500 0 0 0 0 15zM10 5.500l2.200 4.500L10 14.500 7.800 10z']]]
];
const drawing = d => { const t = document.createElement('template'); t.innerHTML = `<svg viewBox="0 0 20 20" aria-hidden="true"><path d="${d}"/></svg>`; return t.content.firstChild; };
const setLayer = act(async (k, v) => { MapLayers[k] = v; if (S.view && S.view.map) { S.view.map.dirty = true; S.view.map.paintLayers(); } await rpc('ui.set', { layers: MapLayers }); });
const EUROPE = [[-62000, -78000], [92000, 62000]];

// Places of a standing start, the same as Track::slot() in track.cpp.
const GRID = { slots: 1, first: 4, spacing: 8, tolerance: 1.5, poleRight: false };
const gridOf = t => ({ ...GRID, ...(t && t.grid) });
function gridSlot(t, i) {
  const g = t.gates[0], q = gridOf(t), back = q.first + i * q.spacing, side = q.slots < 2 ? 0 : g.width / 4 * ((i % 2 === 0) === q.poleRight ? 1 : -1), ahead = dirOf(g.heading), right = d => [-d[1], d[0]];
  const place = (x, z, d, s) => { const r = right(d); return { x: x + r[0] * s, z: z + r[1] * s, dir: d }; }, straight = () => place(g.x - ahead[0] * back, g.z - ahead[1] * back, ahead, side);
  if (q.slots < 2 || t.path.length < 2) return straight();
  const road = t.circuit && t.path.length > 2 ? [...t.path, t.path[0]] : t.path, cum = [0];
  let best = { off: Infinity };
  for (let k = 0; k + 1 < road.length; k++) {
    const [ax, az] = road[k], dx = road[k + 1][0] - ax, dz = road[k + 1][1] - az, len = Math.hypot(dx, dz), f = len > 1e-9 ? clamp(((g.x - ax) * dx + (g.z - az) * dz) / (len * len), 0, 1) : 0, off = Math.hypot(g.x - ax - dx * f, g.z - az - dz * f);
    if (off < best.off) best = { off, at: cum[k] + len * f, x: ax + dx * f, z: az + dz * f, dx, dz };
    cum.push(cum[k] + len);
  }
  const total = cum[cum.length - 1], wrap = d => t.circuit ? (d % total + total) % total : d, sign = best.dx * ahead[0] + best.dz * ahead[1] < 0 ? -1 : 1, r0 = right(ahead), middle = (g.x - best.x) * r0[0] + (g.z - best.z) * r0[1], d = wrap(best.at - sign * back);
  if (best.off > g.width || d < 0 || d > total) return straight();
  const on = v => { v = wrap(v); for (let k = 0; k + 1 < road.length; k++) { const len = cum[k + 1] - cum[k]; if (v <= cum[k + 1] && len > 0) { const f = (v - cum[k]) / len; return [road[k][0] + (road[k + 1][0] - road[k][0]) * f, road[k][1] + (road[k + 1][1] - road[k][1]) * f]; } } return road[road.length - 1]; };
  const a = on(d - 3), b = on(d + 3), dx = (b[0] - a[0]) * sign, dz = (b[1] - a[1]) * sign, len = Math.hypot(dx, dz), p = on(d);
  return len < 1 ? straight() : place(p[0], p[1], [dx / len, dz / len], middle + side);
}
// A colour moved towards white (f > 0) or black (f < 0).
function shade(color, f) { const n = [1, 3, 5].map(i => parseInt(color.slice(i, i + 2), 16)), to = f > 0 ? 255 : 0; return `rgb(${n.map(v => Math.round(v + (to - v) * Math.abs(f)))})`; }
// Heading arrow with a ridge: the left half catches the light. Nose up, k: size, 1 = 24 px. Used by the maps and the compass.
function drawArrow(g, color, k) {
  const X = v => v * k, half = s => { g.beginPath(); g.moveTo(0, X(-13)); g.bezierCurveTo(X(s * 2.2), X(-6), X(s * 5.6), X(2.5), X(s * 8.4), X(8.6)); g.quadraticCurveTo(X(s * 8.9), X(10.6), X(s * 6.9), X(10.1)); g.quadraticCurveTo(X(s * 3), X(7.4), 0, X(6.8)); g.closePath(); };
  g.save(); g.lineJoin = 'round';
  g.strokeStyle = '#0a0d11'; g.lineWidth = X(4.2); for (const s of [-1, 1]) { half(s); g.stroke(); }
  g.fillStyle = g.strokeStyle = shade(color, .22); g.lineWidth = .6; half(-1); g.fill(); g.stroke();
  g.fillStyle = g.strokeStyle = shade(color, -.24); half(1); g.fill(); g.stroke();
  g.restore();
}
// Car seen from above, nose up, 4.5 x 1.85 m, in the line style of the slip panel. k: pixels in a metre.
function drawCar(g, k, color) {
  const X = v => v * k, line = clamp(.085 * k, 1.2, 2), path = (...p) => { g.beginPath(); g.moveTo(X(p[0][0]), X(p[0][1])); for (const q of p.slice(1)) q.length === 2 ? g.lineTo(...q.map(X)) : q.length === 4 ? g.quadraticCurveTo(...q.map(X)) : g.bezierCurveTo(...q.map(X)); g.closePath(); }, both = f => { f(1); f(-1); };
  g.save(); g.lineJoin = g.lineCap = 'round';
  both(s => { g.fillStyle = color; for (const y of [-1.42, 1.38]) { g.beginPath(); g.roundRect(X(s * .87 - .11), X(y - .33), X(.22), X(.66), X(.07)); g.fill(); } path([s * .84, -.62], [s * 1.08, -.55], [s * 1.06, -.38], [s * .84, -.44]); g.fill(); });
  path([-.48, -2.2], [0, -2.32, .48, -2.2], [.8, -2.1, .88, -1.85, .9, -1.42], [.85, -.8, .84, .5, .9, 1.2], [.92, 1.8, .85, 2.08, .6, 2.17], [0, 2.25, -.6, 2.17], [-.85, 2.08, -.92, 1.8, -.9, 1.2], [-.84, .5, -.85, -.8, -.9, -1.42], [-.88, -1.85, -.8, -2.1, -.48, -2.2]);
  g.fillStyle = '#2b343e'; g.fill(); g.lineWidth = line; g.strokeStyle = color; g.stroke();
  // Glass, then the roof between the windows.
  g.fillStyle = '#0d1116'; path([-.66, -.72], [0, -.98, .66, -.72], [.72, 0, .7, .8, .62, 1.46], [0, 1.62, -.62, 1.46], [-.7, .8, -.72, 0, -.66, -.72]); g.fill();
  g.fillStyle = '#36414d'; path([-.52, -.12], [0, -.24, .52, -.12], [.56, .3, .55, .7, .5, 1.02], [0, 1.1, -.5, 1.02], [-.55, .7, -.56, .3, -.52, -.12]); g.fill();
  if (k > 11) both(s => { g.lineWidth = line * .8; g.fillStyle = '#eef1f4'; path([s * .5, -2.09], [s * .74, -2.0, s * .79, -1.74], [s * .6, -1.9]); g.fill(); g.fillStyle = '#ff5449'; path([s * .46, 2.1], [s * .76, 2.04, s * .81, 1.82], [s * .62, 1.98]); g.fill(); });
  g.restore();
}

// Positions come about twenty times a second, the screen shows sixty frames. The car is drawn a moment (some 0.1 s) in the past, exactly
// between two known positions: smooth, and never at a place where it has not been. Numbers and timing do not pass through here.
class Glide {
  constructor() { this.list = []; this.off = null; this.late = .06; this.delay = .08; }
  push(c, now = performance.now()) {
    const p = this.list[this.list.length - 1], d = now / 1000 - c.t;
    if (p && c.t === p.t) { this.list[this.list.length - 1] = c; return; }         // the game is paused
    const dt = p ? c.t - p.t : 0;
    if (p && (dt < 0 || dt > 1 || Math.hypot(c.x - p.x, c.z - p.z) > 8 + Math.abs(c.speed) * dt * 2)) this.list = [];      // moved by the game, not driven
    if (this.off === null || !p || Math.abs(d - this.off) > .4) this.off = d;
    else { this.late = Math.max(this.late * .985, d - this.off + dt); this.off += (d - this.off) * .05; this.delay += (clamp(this.late * 1.15, .05, .3) - this.delay) * .1; }
    this.list.push(c); if (this.list.length > 30) this.list.shift();
  }
  at(now = performance.now()) {
    const l = this.list, last = l[l.length - 1];
    if (!last) return null;
    const t = now / 1000 - this.off - this.delay;
    let i = l.length - 1; while (i > 0 && l[i - 1].t > t) i--;
    if (!i || t >= last.t) return i ? last : l[0];
    const a = l[i - 1], b = l[i], f = clamp((t - a.t) / (b.t - a.t), 0, 1), turn = ((b.h - a.h + 1.5) % 1 + 1) % 1 - .5;
    return { ...b, t: a.t + (b.t - a.t) * f, x: a.x + (b.x - a.x) * f, z: a.z + (b.z - a.z) * f, h: a.h + turn * f };
  }
}
const glide = new Glide(), shownCar = () => S.live && S.live.car ? glide.at() || S.live.car : null;

// Drivers have a name and a colour on every map. The link carries one driver so far, the list is ready for more.
const DriverColors = [['Голубой', '#5fb3ff'], ['Оранжевый', '#ff9447'], ['Зелёный', '#5bd68a'], ['Розовый', '#ff7eb6'], ['Фиолетовый', '#b48cff'], ['Жёлтый', '#f2cf4a'], ['Бирюзовый', '#4fd1c5'], ['Белый', '#eef1f4']];
const driverStyle = i => { const d = ((S.ui && S.ui.drivers) || [])[i] || {}; return { name: d.name || '', color: DriverColors.some(c => c[1] === d.color) ? d.color : DriverColors[i % DriverColors.length][1] }; };
const driversNow = () => { const l = S.live; return l && l.car ? [{ ...driverStyle(0), car: shownCar(), live: l.connection === 'live' }] : []; };
// Degrees clockwise from north, as on a compass.
const azimuth = h => Math.round(((1 - h) % 1 + 1) % 1 * 360) % 360;

// Markers of the map. Without a type it is a plain pin.
const MarkerKinds = { '': ['Метка', '#ffcf40'], pit: ['Питы', '#5fb3ff'], fuel: ['Заправка', '#a3adb9'], service: ['Сервис', '#a3adb9'], danger: ['Опасность', '#ffcf40'] };

class MapView {
  // arrows: every line shows its direction, for the editor. layers: the panel of layers, a list of those this map does not have.
  constructor({ draw, onpointer, follow = false, arrows = false, layers }) {
    this.arrows = arrows;
    this.canvas = h('canvas', { 'aria-label': 'Карта' });
    this.followBtn = h('button', { onclick: () => this.setFollow(!this.follow), 'aria-pressed': 'false' }, 'Следить за машиной');
    this.el = h('div.map', {}, this.canvas, h('div.maptools', {},
      this.followBtn,
      h('button', { onclick: () => this.glide(() => this.fit()) }, 'Показать всё'),
      h('button.icon', { onclick: () => this.zoom(1.5), 'aria-label': 'Приблизить' }, '+'),
      h('button.icon', { onclick: () => this.zoom(1 / 1.5), 'aria-label': 'Отдалить' }, '−')));
    if (layers) this.layerPanel(layers);
    this.draw = draw; this.onpointer = onpointer; this.content = null;
    this.cx = 0; this.cz = 0; this.scale = .5; this.anim = null; this.dirty = true; this.fitted = false;
    this.setFollow(follow);
    const c = this.canvas;
    c.addEventListener('wheel', e => { e.preventDefault(); this.zoom(Math.exp(-e.deltaY * .0015), e.offsetX, e.offsetY); }, { passive: false });
    c.addEventListener('pointerdown', e => {
      const p = this.event(e); this.moved = 0; this.anim = null;
      c.setPointerCapture(e.pointerId);
      if (e.button === 0 && this.onpointer && this.onpointer('down', p)) this.drag = 'tool';
      else if (e.button !== 2) this.drag = { x: e.offsetX, y: e.offsetY, cx: this.cx, cz: this.cz };
    });
    c.addEventListener('pointermove', e => {
      if (this.drag && this.drag !== 'tool') {
        const d = this.drag;
        this.moved = Math.max(this.moved, Math.hypot(e.offsetX - d.x, e.offsetY - d.y));
        if (this.moved < 4) return;                      // a shaky click is not a pan
        if (this.follow) this.setFollow(false);
        this.cx = d.cx - (e.offsetX - d.x) / this.scale; this.cz = d.cz - (e.offsetY - d.y) / this.scale; this.dirty = true;
      } else if (this.onpointer) this.onpointer(this.drag ? 'drag' : 'hover', this.event(e));
    });
    const up = e => {
      if (this.drag === 'tool') this.onpointer('up', this.event(e));
      else if (this.drag && this.moved < 4 && e.type === 'pointerup' && this.onpointer) this.onpointer('click', this.event(e));
      this.drag = null;
    };
    c.addEventListener('contextmenu', e => { e.preventDefault(); if (this.onpointer) this.onpointer('context', this.event(e)); });
    c.addEventListener('pointerup', up); c.addEventListener('pointercancel', up);
    c.addEventListener('dblclick', e => this.onpointer && this.onpointer('double', this.event(e)));
    this.observer = new ResizeObserver(() => { this.dirty = true; if (!this.fitted) this.fit(); });
    this.observer.observe(this.el);
    let before = performance.now();
    const loop = now => {
      if (this.dead) return;
      this.animate(Math.min(now - before, 100)); before = now;
      const car = shownCar(), was = this.seen;
      if (car && this.moving && (!was || Math.hypot(car.x - was.x, car.z - was.z) * this.scale > .1 || Math.abs(car.h - was.h) > .0005)) { this.seen = car; this.dirty = true; }
      if (this.follow && car && (Math.abs(car.x - this.cx) > .01 || Math.abs(car.z - this.cz) > .01)) { this.cx = car.x; this.cz = car.z; this.dirty = true; }
      if (this.dirty) { this.dirty = false; this.render(); }
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  }
  layerPanel(without) {
    this.layerButtons = [];
    const panel = h('div.layerpanel.hidden', { id: 'layers' + BOOT.id, role: 'group', 'aria-label': 'Слои карты' }, LayerGroups.map(([name, list]) => [h('h3', {}, name), h('div', {}, list.filter(([k]) => !without.includes(k)).map(([k, n, d]) => {
      const b = h('button', { onclick: () => setLayer(k, !MapLayers[k]) }, drawing(d), h('span', {}, n)); this.layerButtons.push([k, b]); return b;
    }))]));
    const show = on => { panel.classList.toggle('hidden', !on); open.setAttribute('aria-expanded', on); };
    const open = h('button.icon.layerbtn', { title: 'Слои карты', 'aria-label': 'Слои карты', 'aria-expanded': 'false', 'aria-controls': panel.id, onclick: () => show(panel.classList.contains('hidden')) }, drawing('M10 3l7.500 4L10 11 2.500 7zM2.500 10.500l7.500 4 7.500-4M2.500 14l7.500 4 7.500-4'));
    const box = h('div.layerbox', { onkeydown: e => { if (e.key === 'Escape' && open.getAttribute('aria-expanded') === 'true') { e.stopPropagation(); show(false); open.focus(); } } }, open, panel);
    this.canvas.addEventListener('pointerdown', () => show(false)); this.el.append(box); this.paintLayers();
  }
  paintLayers() { for (const [k, b] of this.layerButtons || []) b.setAttribute('aria-pressed', String(MapLayers[k])); }
  destroy() { this.dead = true; this.observer.disconnect(); }
  setFollow(v) { this.follow = v; this.followBtn.setAttribute('aria-pressed', v); this.dirty = true; }
  event(e) { return { x: this.cx + (e.offsetX - this.w / 2) / this.scale, z: this.cz + (e.offsetY - this.h / 2) / this.scale, px: e.offsetX, py: e.offsetY, shift: e.shiftKey }; }
  toScreen(x, z) { return [(x - this.cx) * this.scale + this.w / 2, (z - this.cz) * this.scale + this.h / 2]; }
  // Wheel steps add up in the goal, the view glides after it.
  zoom(k, px = this.w / 2, py = this.h / 2) {
    if (this.follow) { px = this.w / 2; py = this.h / 2; }
    const goal = clamp((this.anim && this.anim.goal || this.scale) * k, .003, 40);
    if (calm.matches) this.zoomTo(goal, px, py); else this.anim = { goal, px, py };
  }
  flyTo(x, z, scale = Math.max(this.scale, .05)) {
    this.setFollow(false); this.fitted = true;
    if (calm.matches) { this.cx = x; this.cz = z; this.scale = scale; this.dirty = true; return; }
    this.anim = { from: [this.cx, this.cz, this.scale], to: [x, z, scale], t: 0 };
  }
  animate(ms) {
    const a = this.anim;
    if (!a) return;
    if (a.goal) {
      const s = this.scale * (a.goal / this.scale) ** (1 - Math.exp(-ms / 60)), done = Math.abs(Math.log(a.goal / s)) < .002;
      this.zoomTo(done ? a.goal : s, a.px, a.py);
      if (done) this.anim = null;
      return;
    }
    a.t = Math.min(1, a.t + ms / 550);
    const e = 1 - (1 - a.t) ** 3, [x0, z0, s0] = a.from, [x1, z1, s1] = a.to;
    this.scale = s0 * (s1 / s0) ** e;
    // The centre moves so that the target approaches evenly on the screen while the scale changes.
    const m = Math.abs(s1 - s0) < 1e-9 ? e : (1 / s0 - 1 / this.scale) / (1 / s0 - 1 / s1);
    this.cx = x0 + (x1 - x0) * m; this.cz = z0 + (z1 - z0) * m; this.dirty = true;
    if (a.t === 1) this.anim = null;
  }
  zoomTo(s, px, py) {
    const wx = this.cx + (px - this.w / 2) / this.scale, wz = this.cz + (py - this.h / 2) / this.scale;
    this.scale = s; this.cx = wx - (px - this.w / 2) / s; this.cz = wz - (py - this.h / 2) / s; this.dirty = true;
  }
  // points: [[x, z], ...]; without arguments shows the content of the view, or all roads, or the car
  // The same change of the view, but as a smooth flight.
  glide(change) {
    const from = [this.cx, this.cz, this.scale];
    this.anim = null; change();
    if (calm.matches) return;
    const to = [this.cx, this.cz, this.scale];
    [this.cx, this.cz, this.scale] = from; this.anim = { from, to, t: 0 };
  }
  fit(points) {
    const w = this.el.clientWidth, hh = this.el.clientHeight;
    if (!w || !hh) return;
    points ||= this.content && this.content();
    let b = null;
    if (points && points.length) { b = [Infinity, Infinity, -Infinity, -Infinity]; for (const [x, z] of points) { b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], z); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], z); } }
    else if (S.roads && S.roads.box) b = S.roads.box;
    else if (S.live && S.live.car) b = [S.live.car.x - 200, S.live.car.z - 200, S.live.car.x + 200, S.live.car.z + 200];
    if (!b) return;
    this.fitted = true; this.anim = null; this.setFollow(false);
    this.cx = (b[0] + b[2]) / 2; this.cz = (b[1] + b[3]) / 2;
    this.scale = clamp(Math.min((w - 110) / Math.max(b[2] - b[0], 60), (hh - 130) / Math.max(b[3] - b[1], 60)), .003, 6);
  }
  render() {
    // Twice as many pixels as the screen has: slanted lines come out even instead of stepped.
    const dpr = devicePixelRatio < 2 ? devicePixelRatio * 2 : devicePixelRatio, w = this.w = this.el.clientWidth, hh = this.h = this.el.clientHeight, c = this.canvas;
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(hh * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(hh * dpr); }
    const g = this.g = c.getContext('2d');
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.clearRect(0, 0, w, hh);
    this.backdrop(g, w, hh);
    this.grid(g, w, hh);
    const world = World.status === 'ready' && MapLayers.world;
    if (world) this.gameRoads(g, w, hh, dpr);
    if (S.roads && MapLayers.roads) this.world(() => {
      // Over the roads of the game the driven ones are only a thin trace.
      if (world) { const tail = new Path2D(); S.roads.tail(tail); g.lineCap = g.lineJoin = 'round'; g.strokeStyle = '#8b9bad'; g.lineWidth = 1.6 / this.scale; g.stroke(S.roads.path); g.stroke(tail); return; }
      const far = this.scale < .05, wide = Math.max(9, (far ? 2 : 4) / this.scale), tail = new Path2D(), paint = (color, width) => { g.strokeStyle = color; g.lineWidth = width; g.stroke(S.roads.path); g.stroke(tail); };
      S.roads.tail(tail); g.lineCap = g.lineJoin = 'round';
      if (far) paint('#7d8d9e', wide); else { paint('#3d4955', wide + 3 / this.scale); paint('#222b35', wide); }
    });
    this.names(g, w, hh);
    this.draw(this);
    if (this.compass && MapLayers.compass) this.rose(g, w);
  }
  // The picture is larger than the view, so following the car mostly moves it. While zooming the old one is stretched.
  gameRoads(g, w, hh, dpr) {
    const L = this.layer ||= { canvas: document.createElement('canvas') }, pad = 1.35, lw = Math.ceil(w * pad), lh = Math.ceil(hh * pad);
    const inside = L.scale && Math.abs(this.cx - L.cx) * this.scale + w / 2 <= L.w * this.scale / L.scale / 2 && Math.abs(this.cz - L.cz) * this.scale + hh / 2 <= L.h * this.scale / L.scale / 2;
    const zooming = this.anim && L.scale && this.scale / L.scale < 2.5 && this.scale / L.scale > .4;
    if (!(L.version === World.version && inside && L.w === lw && L.h === lh && L.scale === this.scale) && !zooming) {
      const c = L.canvas, k = L.k = Math.min(dpr, 2);
      if (c.width !== Math.round(lw * k) || c.height !== Math.round(lh * k)) { c.width = Math.round(lw * k); c.height = Math.round(lh * k); }
      Object.assign(L, { cx: this.cx, cz: this.cz, scale: this.scale, w: lw, h: lh, version: World.version });
      const q = c.getContext('2d'), hx = lw / 2 / this.scale, hz = lh / 2 / this.scale;
      q.setTransform(k, 0, 0, k, 0, 0); q.clearRect(0, 0, lw, lh);
      q.translate(lw / 2, lh / 2); q.scale(this.scale, this.scale); q.translate(-this.cx, -this.cz);
      World.paint(q, this.scale, this.cx - hx, this.cz - hz, this.cx + hx, this.cz + hz);
    }
    const f = this.scale / L.scale, [x, y] = this.toScreen(L.cx, L.cz);
    g.drawImage(L.canvas, x - L.w * f / 2, y - L.h * f / 2, L.w * f, L.h * f);
  }
  backdrop(g, w, hh) {
    g.fillStyle = '#141b22'; g.fillRect(0, 0, w, hh);
    if (!MapLayers.land || this.scale > .12) return;
    // Coasts are only a few hundred metres exact: fade them out before that shows.
    const k = clamp((.12 - this.scale) / .08, 0, 1);
    g.fillStyle = `rgba(8,13,20,${k})`; g.fillRect(0, 0, w, hh);
    this.world(() => {
      // Shallow water along the coast; the land covers the inner half of these lines.
      g.globalAlpha = k; g.lineJoin = 'round';
      for (const [px, a] of [[18, .05], [10, .07], [4, .12]]) { g.strokeStyle = `rgba(95,150,200,${a})`; g.lineWidth = px / this.scale; g.stroke(landPath()); }
      g.fillStyle = '#18202a'; g.fill(landPath()); g.strokeStyle = '#3b4a59'; g.lineWidth = 1.4 / this.scale; g.stroke(landPath());
    });
  }
  // City names, the larger set first; a name that would cover another one waits for a closer zoom.
  names(g, w, hh) {
    this.shown = [];
    if (!MapLayers.cities) return;
    const taken = [], free = (a, b, c, d) => { for (const t of taken) if (a < t[2] && c > t[0] && b < t[3] && d > t[1]) return false; taken.push([a, b, c, d]); return true; };
    g.textAlign = 'center'; g.textBaseline = 'middle'; g.lineJoin = 'round'; g.strokeStyle = '#10161c'; g.lineWidth = 3;
    if (this.scale < .02) for (const c of countryLabels) {
      const [x, y] = this.toScreen(c.x, c.z);
      if (x < -80 || y < -20 || x > w + 80 || y > hh + 20) continue;
      g.font = '600 15px Segoe UI'; const t = g.measureText(c.name).width / 2;
      if (free(x - t, y - 9, x + t, y + 9)) { g.fillStyle = '#5d6b7a'; g.fillText(c.name, x, y); }
    }
    g.textAlign = 'left'; g.font = '13px Segoe UI';
    for (const c of CITIES) {
      if (!c[4] && !MapLayers.modCities) continue;
      const [x, y] = this.toScreen(c[2], c[3]);
      if (x < -60 || y < -20 || x > w + 20 || y > hh + 20) continue;
      const t = c.w ||= g.measureText(c[0]).width;
      if (!free(x - 5, y - 9, x + t + 10, y + 9)) continue;
      this.shown.push(c);
      g.fillStyle = c[4] ? '#a9b6c4' : '#7f8c9a'; g.beginPath(); g.arc(x, y, 2.6, 0, 7); g.fill();
      g.strokeText(c[0], x + 7, y); g.fillText(c[0], x + 7, y);
    }
  }
  world(f) { const g = this.g; g.save(); g.translate(this.w / 2, this.h / 2); g.scale(this.scale, this.scale); g.translate(-this.cx, -this.cz); f(); g.restore(); }
  grid(g, w, hh) {
    const named = this.coords && MapLayers.grid, label = v => String(Math.round(v)).replace('-', '−');
    const step = [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000].find(s => s * this.scale > 90) || 100000;
    const names = [];
    g.strokeStyle = named ? 'rgba(150,170,190,.09)' : 'rgba(150,170,190,.045)'; g.lineWidth = 1; g.beginPath();
    const x0 = this.cx - w / 2 / this.scale, z0 = this.cz - hh / 2 / this.scale;
    for (let x = Math.ceil(x0 / step) * step; (x - x0) * this.scale < w; x += step) { const p = Math.round((x - x0) * this.scale) + .5; g.moveTo(p, 0); g.lineTo(p, hh); if (named) names.push([label(x), p + 4, hh - 1]); }
    for (let z = Math.ceil(z0 / step) * step; (z - z0) * this.scale < hh; z += step) { const p = Math.round((z - z0) * this.scale) + .5; g.moveTo(0, p); g.lineTo(w, p); if (named && p > 64 && p < hh - 76) names.push([label(z), 4, p - 3]); }
    g.stroke();
    if (named) { g.font = '11px Segoe UI Variable Text,Segoe UI'; g.textAlign = 'left'; g.textBaseline = 'alphabetic'; g.fillStyle = 'rgba(150,170,190,.6)'; for (const n of names) g.fillText(...n); }
    const len = step * this.scale, x = w - 16 - len, y = hh - 60;
    g.strokeStyle = g.fillStyle = '#77828f'; g.beginPath(); g.moveTo(x, y - 4); g.lineTo(x, y); g.lineTo(x + len, y); g.lineTo(x + len, y - 4); g.stroke();
    g.font = '12px Segoe UI Variable Text,Segoe UI'; g.textAlign = 'right'; g.fillText(fmtDist(step), x + len, y - 8);
  }
  line(points, color, width, dash) {
    if (!points || points.length < 2) return;
    const g = this.g;
    g.strokeStyle = color; g.lineWidth = width; g.lineCap = g.lineJoin = 'round'; g.setLineDash(dash || []);
    g.stroke(this.path(points)); g.setLineDash([]);
  }
  // The way of the driver to a chosen point: along known roads, otherwise straight.
  guide(target) {
    const c = shownCar(), way = S.guide || [];
    if (!c) return;
    if (way.length < 2) { this.line([[c.x, c.z], [target.x, target.z]], '#5fb3ff', 2, [7, 7]); return; }
    const n = nearest(way, c.x, c.z); let run = 0, i = 1;
    for (; i < way.length - 1; i++) { run += Math.hypot(way[i][0] - way[i - 1][0], way[i][1] - way[i - 1][1]); if (run > n.dist) break; }
    this.line([[c.x, c.z], ...way.slice(i)], '#5fb3ff', 4); this.line([way[way.length - 1], [target.x, target.z]], '#5fb3ff', 2, [7, 7]);
  }
  path(points) { return curve(points.map(p => this.toScreen(p[0], p[1]))); }
  // The way just driven: a ribbon that starts thin and clear and ends full at the drawn car, not at the newest position.
  // It is laid over itself from later and later points, so it fades along the way, also in bends.
  trail(all, color, width) {
    const car = shownCar(), way = all.filter(p => !car || p[2] <= car.t); if (car) way.push([car.x, car.z]);
    const p = []; for (const q of way) { const s = this.toScreen(q[0], q[1]), l = p[p.length - 1]; if (!l || Math.hypot(s[0] - l[0], s[1] - l[1]) > 1.5) p.push(s); }
    if (p.length < 3) return;
    const g = this.g, n = p.length - 1, side = p.map((q, i) => { const a = p[Math.max(0, i - 1)], b = p[Math.min(n, i + 1)], d = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, w = width / 2 * Math.sqrt(i / n); return [-(b[1] - a[1]) / d * w, (b[0] - a[0]) / d * w]; });
    g.save(); g.fillStyle = color; g.globalAlpha = .13;
    for (let k = 0; k < 16; k++) {
      const from = Math.floor(n * k / 17); g.beginPath();
      for (let i = from; i <= n; i++) g.lineTo(p[i][0] + side[i][0], p[i][1] + side[i][1]);
      for (let i = n; i >= from; i--) g.lineTo(p[i][0] - side[i][0], p[i][1] - side[i][1]);
      g.fill();
    }
    g.restore();
  }
  // Racing surface: a soft shadow, solid light edges, asphalt; parts may be tinted by sector results.
  track(points, tint) {
    if (!points || points.length < 2) return;
    const g = this.g, wide = Math.max(16 * this.scale, 5), edge = clamp(wide * .1, 1.1, 1.8), path = this.path(points);
    g.lineCap = g.lineJoin = 'round';
    for (const [color, width] of [['rgba(4,7,10,.4)', wide + edge * 2 + 4], ['#93a1b0', wide + edge * 2], ['#29323c', wide]]) { g.strokeStyle = color; g.lineWidth = width; g.stroke(path); }
    if (tint) for (const [part, color] of tint) this.line(part, color, Math.max(3, wide * .55));
  }
  marks() { for (const q of S.markers || []) if (!markShown(q)) continue; else if (q.kind) this.sign(q); else this.pin(q.x, q.z, this.scale > .004 ? q.name : '', '#ffcf40'); }
  // A square sign with a symbol: pits, fuel, service, danger.
  sign(q) {
    const g = this.g, [x, y] = this.toScreen(q.x, q.z), color = (MarkerKinds[q.kind] || MarkerKinds[''])[1];
    g.save(); g.translate(Math.round(x), Math.round(y)); g.beginPath(); g.roundRect(-10, -10, 20, 20, 4); g.fillStyle = '#12171d'; g.fill(); g.lineWidth = 1.5; g.strokeStyle = color; g.stroke(); g.fillStyle = color; g.lineJoin = 'round';
    if (q.kind === 'fuel') { g.beginPath(); g.moveTo(0, -6.5); g.bezierCurveTo(2, -3, 4.5, -.5, 4.5, 2); g.arc(0, 2, 4.5, 0, Math.PI); g.bezierCurveTo(-4.5, -.5, -2, -3, 0, -6.5); g.fill(); }
    else if (q.kind === 'service') { g.lineWidth = 2.6; g.lineCap = 'round'; g.beginPath(); g.moveTo(-4.5, 4.5); g.lineTo(1, -1); g.stroke(); g.lineWidth = 2.2; g.beginPath(); g.arc(2.8, -2.8, 3, Math.PI * .02, Math.PI * 1.48); g.stroke(); }
    else { g.font = '700 13px Segoe UI'; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(q.kind === 'pit' ? 'P' : '!', 0, .5); }
    g.restore();
    if (this.scale > .004) this.plate(q.name, x + 15, y);
  }
  pin(x, z, name, color = '#eef1f4', big = false) {
    const g = this.g, [a, b] = this.toScreen(x, z), r = big ? 8 : 6;
    g.save(); g.translate(a, b);
    g.beginPath(); g.moveTo(0, 0); g.lineTo(-r * .8, -r * 1.7); g.arc(0, -r * 2.2, r, Math.PI * .8, Math.PI * .2); g.closePath();
    g.lineWidth = 3; g.strokeStyle = '#0c0f12'; g.stroke(); g.fillStyle = color; g.fill();
    g.restore();
    if (name) this.plate(name, a + r + 6, b - r * 2.2);
  }
  // Caption on a small plate. at: which side of the point the plate is on.
  plate(text, x, y, { at = 'right', color = '#d3dae1', edge = 'rgba(150,170,190,.24)' } = {}) {
    const g = this.g; g.save(); g.font = '500 12.5px Segoe UI Variable Text,Segoe UI'; g.textAlign = 'left'; g.textBaseline = 'alphabetic';
    const w = Math.ceil(g.measureText(text).width) + 16, left = Math.round(at === 'right' ? x : at === 'left' ? x - w : x - w / 2), top = Math.round(y) - 11;
    g.beginPath(); g.roundRect(left + .5, top + .5, w - 1, 21, 4); g.fillStyle = 'rgba(17,22,28,.9)'; g.fill(); g.lineWidth = 1; g.strokeStyle = edge; g.stroke();
    g.fillStyle = color; g.fillText(text, left + 8, top + 15); g.restore();
  }
  captionWidth(text) { const g = this.g; g.save(); g.font = '500 12.5px Segoe UI Variable Text,Segoe UI'; const w = Math.ceil(g.measureText(text).width) + 16; g.restore(); return w; }
  gate(gt, { color = '#eef1f4', selected, label, start }) {
    const g = this.g, [x, y] = this.toScreen(gt.x, gt.z), [dx, dz] = dirOf(gt.heading), half = Math.max(gt.width / 2 * this.scale, 9);
    g.save(); g.translate(x, y);
    if (start && this.scale > .9 && start.standingStart) for (let i = 0; i < gridOf(start).slots; i++) {     // places behind the line; start is the track or a run
      const p = gridSlot(start, i), q = this.toScreen(p.x, p.z);
      g.save(); g.translate(q[0] - x, q[1] - y); g.rotate(Math.atan2(p.dir[0], -p.dir[1])); this.place(this.scale, i === (start.slot || 0) ? color : 'rgba(238,241,244,.55)'); g.restore();
    }
    g.rotate(Math.atan2(dx, -dz));                      // from here on the way of driving is up
    const over = half + 4;                              // a line reaches a little beyond the edges of the road, so it reads as a line and not as a stain
    if (start && !selected) {
      const n = Math.max(6, Math.round(over * 2 / 8 / 2) * 2), c = over * 2 / n, rows = 2;
      g.fillStyle = '#0a0d11'; g.fillRect(-over - 1.5, -rows * c / 2 - 1.5, over * 2 + 3, rows * c + 3);
      g.fillStyle = color; for (let i = 0; i < n; i++) for (let k = 0; k < rows; k++) if ((i + k) % 2 === 0) g.fillRect(-over + i * c, (k - rows / 2) * c, c, c);
    } else {
      const w = selected ? 4 : 2.5;
      g.fillStyle = '#0a0d11'; g.fillRect(-over - 1.5, -w / 2 - 1.5, over * 2 + 3, w + 3);
      g.fillStyle = color; g.fillRect(-over, -w / 2, over * 2, w);
    }
    if (this.arrows || selected) {                      // which way it counts
      const at = start && !selected ? -14 : -7; g.lineCap = g.lineJoin = 'round'; g.beginPath(); g.moveTo(-5, at); g.lineTo(0, at - 5); g.lineTo(5, at);
      g.strokeStyle = '#0a0d11'; g.lineWidth = 5; g.stroke(); g.strokeStyle = color; g.lineWidth = 2.2; g.stroke();
    }
    g.restore();
    if (!label) return;
    // The caption sits on the side of the line, away from the road, and changes sides at the edge of the map.
    const side = dz < 0 || (dz === 0 && dx > 0) ? 1 : -1, out = half + 15, lx = -dz * side * out, ly = dx * side * out, tw = this.captionWidth(label);
    if (Math.abs(lx) < 9) { this.plate(label, x + (x + 14 + tw > this.w - 4 ? -14 : 14), y + ly, { at: x + 14 + tw > this.w - 4 ? 'left' : 'right', ...this.tone(color) }); return; }
    const left = lx < 0 ? x + lx - tw > 4 : x + lx + tw > this.w - 4;
    this.plate(label, x + (left ? -Math.abs(lx) : Math.abs(lx)), y + ly, { at: left ? 'left' : 'right', ...this.tone(color) });
  }
  tone(color) { return color === '#eef1f4' ? {} : { color, edge: color + '73' }; }
  // Painted place: a front line with short sides, as on a real grid.
  place(k, color) { const g = this.g; g.strokeStyle = color; g.lineWidth = Math.max(1, .14 * k); g.lineCap = 'butt'; g.beginPath(); g.moveTo(-1.25 * k, -1.7 * k); g.lineTo(-1.25 * k, -2.6 * k); g.lineTo(1.25 * k, -2.6 * k); g.lineTo(1.25 * k, -1.7 * k); g.stroke(); }
  drivers() {
    this.moving = true;                                // redraw while the car moves
    for (const d of driversNow()) {
      this.car(d.car, d.live ? d.color : '#77828f', true);
      if (!d.name || !MapLayers.names) continue;
      const [x, y] = this.toScreen(d.car.x, d.car.z);
      this.plate(d.name, x, y + 36, { at: 'middle', ...this.tone(d.live ? d.color : '#a3adb9') });
    }
  }
  // Compass: a needle for every driver, the azimuth in figures below.
  rose(g, w) {
    const R = 40, x = w - R - 18, y = R + 18, list = driversNow();
    g.save(); g.translate(x, y); g.fillStyle = 'rgba(18,23,29,.9)'; g.strokeStyle = '#2c353f'; g.lineWidth = 1; g.beginPath(); g.arc(0, 0, R, 0, 7); g.fill(); g.stroke();
    g.strokeStyle = '#566273';
    for (let a = 0; a < 360; a += 15) if (a % 90) { const s = Math.sin(a * Math.PI / 180), c = Math.cos(a * Math.PI / 180), r = a % 45 ? R - 4 : R - 7; g.beginPath(); g.moveTo(s * r, -c * r); g.lineTo(s * (R - 1), -c * (R - 1)); g.stroke(); }
    g.font = '600 12px Segoe UI'; g.textAlign = 'center'; g.textBaseline = 'middle';
    [['С', 0, -1], ['В', 1, 0], ['Ю', 0, 1], ['З', -1, 0]].forEach(([n, dx, dy], i) => { g.fillStyle = i ? '#a3adb9' : '#eef1f4'; g.fillText(L(n), dx * (R - 9), dy * (R - 9) + .5); });
    for (const d of list) { g.save(); g.rotate(-d.car.h * 2 * Math.PI); g.translate(0, 1); g.scale(.72, 1.25); drawArrow(g, d.live ? d.color : '#77828f', 1.15); g.restore(); }
    g.textAlign = 'right'; g.font = '600 14px Segoe UI Variable Text,Segoe UI';
    list.forEach((d, i) => { const t = (d.name && list.length > 1 ? d.name + '  ' : '') + azimuth(d.car.h) + '°', at = R + 16 + i * 18; g.textAlign = list.length > 1 ? 'right' : 'center'; const px = list.length > 1 ? R : 0; g.fillStyle = d.live ? d.color : '#a3adb9'; g.fillText(t, px, at); });
    g.restore();
  }
  car(c, color, ring) {
    const g = this.g, [x, y] = this.toScreen(c.x, c.z);
    g.save(); g.translate(x, y); g.rotate(-c.h * 2 * Math.PI);
    if (this.scale > 7) { drawCar(g, this.scale, color); g.restore(); return; }   // close enough for the real size
    drawArrow(g, color, ring ? 1.15 : .95);              // the main car is larger than the one it is compared with
    g.restore();
  }
  // Trace coloured by speed: slow is red, fast is green.
  speedTrace(t, to) {
    const g = this.g; let top = 1; for (const v of t.v) if (v > top) top = v;
    g.lineWidth = 4; g.lineCap = 'round';
    const stepPx = Math.max(1, Math.floor(1.2 / this.scale / 2));
    for (let i = stepPx; i < to; i += stepPx) {
      const [a, b] = this.toScreen(t.x[i - stepPx], t.z[i - stepPx]), [c, d] = this.toScreen(t.x[i], t.z[i]);
      g.strokeStyle = `hsl(${clamp(t.v[i] / top, 0, 1) * 140},85%,58%)`;
      g.beginPath(); g.moveTo(a, b); g.lineTo(c, d); g.stroke();
    }
  }
}
