const calm = matchMedia('(prefers-reduced-motion: reduce)');
// ---- map canvas: world x to the right, world z down, so north is up ---------------
class Roads {
  constructor(points) { this.path = new Path2D(); this.last = null; this.count = 0; this.box = null; this.pts = []; this.add(points); }
  add(points) {
    for (const [x, z, start] of points) {
      if (start || !this.last) this.path.moveTo(x, z); else this.path.lineTo(x, z);
      this.pts.push([x, z, start]);
      this.last = [x, z]; this.count++;
      const b = this.box ||= [x, z, x, z];
      b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], z); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], z);
    }
  }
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
  for (const ring of LAND) { let x = 0, z = 0; for (let i = 0; i < ring.length; i += 2) { x += ring[i]; z += ring[i + 1]; i ? p.lineTo(x * 10, z * 10) : p.moveTo(x * 10, z * 10); } p.closePath(); }
  return p;
}; })();
const countryLabels = Object.entries(COUNTRY_NAMES).filter(([k]) => k !== 'russia').map(([k, name]) => { const c = CITIES.filter(q => q[1] === k); return { name, n: c.length, x: c.reduce((s, q) => s + q[2], 0) / c.length, z: c.reduce((s, q) => s + q[3], 0) / c.length }; }).sort((a, b) => b.n - a.n);
const MapLayers = { land: true, cities: true, modCities: true, roads: true };
const setLayer = act(async (k, v) => { MapLayers[k] = v; if (S.view && S.view.map) S.view.map.dirty = true; await rpc('ui.set', { layers: MapLayers }); });
const EUROPE = [[-62000, -78000], [92000, 62000]];

class MapView {
  constructor({ draw, onpointer, follow = false }) {
    this.canvas = h('canvas', { 'aria-label': 'Карта' });
    this.followBtn = h('button', { onclick: () => this.setFollow(!this.follow), 'aria-pressed': 'false' }, 'За машиной');
    this.el = h('div.map', {}, this.canvas, h('div.maptools', {},
      this.followBtn,
      h('button', { onclick: () => this.fit() }, 'Показать всё'),
      h('button.icon', { onclick: () => this.zoom(1.5), 'aria-label': 'Приблизить' }, '+'),
      h('button.icon', { onclick: () => this.zoom(1 / 1.5), 'aria-label': 'Отдалить' }, '−')));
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
      const car = S.live && S.live.car;
      if (this.follow && car && (Math.abs(car.x - this.cx) > .01 || Math.abs(car.z - this.cz) > .01)) { this.cx = car.x; this.cz = car.z; this.dirty = true; }
      if (this.dirty) { this.dirty = false; this.render(); }
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  }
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
    const dpr = devicePixelRatio, w = this.w = this.el.clientWidth, hh = this.h = this.el.clientHeight, c = this.canvas;
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(hh * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(hh * dpr); }
    const g = this.g = c.getContext('2d');
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.clearRect(0, 0, w, hh);
    this.backdrop(g, w, hh);
    this.grid(g, w, hh);
    if (S.roads && MapLayers.roads) this.world(() => { g.lineCap = g.lineJoin = 'round'; g.strokeStyle = this.scale < .05 ? '#6b7a8a' : '#303b47'; g.lineWidth = Math.max(9, (this.scale < .05 ? 1.6 : 3) / this.scale); g.stroke(S.roads.path); });
    this.names(g, w, hh);
    this.draw(this);
  }
  backdrop(g, w, hh) {
    g.fillStyle = '#131920'; g.fillRect(0, 0, w, hh);
    if (!MapLayers.land || this.scale > .12) return;
    // Coasts are only a few hundred metres exact: fade them out before that shows.
    const k = clamp((.12 - this.scale) / .08, 0, 1);
    g.fillStyle = `rgba(9,13,18,${k})`; g.fillRect(0, 0, w, hh);
    this.world(() => {
      g.globalAlpha = k; g.fillStyle = '#161d25'; g.fill(landPath()); g.strokeStyle = '#33404d'; g.lineWidth = 1 / this.scale; g.lineJoin = 'round'; g.stroke(landPath());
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
    const step = [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000].find(s => s * this.scale > 90) || 100000;
    g.strokeStyle = 'rgba(150,170,190,.055)'; g.lineWidth = 1; g.beginPath();
    const x0 = this.cx - w / 2 / this.scale, z0 = this.cz - hh / 2 / this.scale;
    for (let x = Math.ceil(x0 / step) * step; (x - x0) * this.scale < w; x += step) { const p = Math.round((x - x0) * this.scale) + .5; g.moveTo(p, 0); g.lineTo(p, hh); }
    for (let z = Math.ceil(z0 / step) * step; (z - z0) * this.scale < hh; z += step) { const p = Math.round((z - z0) * this.scale) + .5; g.moveTo(0, p); g.lineTo(w, p); }
    g.stroke();
    const len = step * this.scale, x = w - 16 - len, y = hh - 60;
    g.strokeStyle = g.fillStyle = '#77828f'; g.beginPath(); g.moveTo(x, y - 4); g.lineTo(x, y); g.lineTo(x + len, y); g.lineTo(x + len, y - 4); g.stroke();
    g.font = '12px Bahnschrift,Segoe UI'; g.textAlign = 'right'; g.fillText(fmtDist(step), x + len, y - 8);
  }
  line(points, color, width, dash) {
    if (!points || points.length < 2) return;
    const g = this.g;
    g.strokeStyle = color; g.lineWidth = width; g.lineCap = g.lineJoin = 'round'; g.setLineDash(dash || []);
    g.beginPath();
    points.forEach(([x, z], i) => { const [a, b] = this.toScreen(x, z); i ? g.lineTo(a, b) : g.moveTo(a, b); });
    g.stroke(); g.setLineDash([]);
  }
  // Racing surface: dark asphalt with light edges; parts may be tinted by sector results.
  track(points, tint) {
    const wide = clamp(16 * this.scale, 5, 22);
    this.line(points, '#5a6877', wide + 2.5); this.line(points, '#28313b', wide);
    if (tint) for (const [part, color] of tint) this.line(part, color, Math.max(3, wide * .55));
  }
  pin(x, z, name, color = '#eef1f4', big = false) {
    const g = this.g, [a, b] = this.toScreen(x, z), r = big ? 8 : 6;
    g.save(); g.translate(a, b);
    g.beginPath(); g.moveTo(0, 0); g.lineTo(-r * .8, -r * 1.7); g.arc(0, -r * 2.2, r, Math.PI * .8, Math.PI * .2); g.closePath();
    g.lineWidth = 3; g.strokeStyle = '#0c0f12'; g.stroke(); g.fillStyle = color; g.fill();
    if (name) { g.font = '600 13px Segoe UI'; g.textAlign = 'left'; g.textBaseline = 'middle'; g.lineWidth = 4; g.lineJoin = 'round'; g.strokeText(name, r + 5, -r * 2.2); g.fillText(name, r + 5, -r * 2.2); }
    g.restore();
  }
  gate(gt, { color = '#eef1f4', selected, label, start }) {
    const g = this.g, [x, y] = this.toScreen(gt.x, gt.z), [dx, dz] = dirOf(gt.heading), half = Math.max(gt.width / 2 * this.scale, 9);
    g.save(); g.translate(x, y);
    g.strokeStyle = color; g.lineWidth = selected ? 5 : 3; g.lineCap = 'butt';
    if (start) {                                        // start box behind the line
      g.save(); g.strokeStyle = 'rgba(238,241,244,.5)'; g.lineWidth = 1; const b = 8 * this.scale;
      if (b > 6) { g.beginPath(); g.moveTo(-dz * half, dx * half); g.lineTo(-dz * half - dx * b, dx * half - dz * b); g.lineTo(dz * half - dx * b, -dx * half - dz * b); g.lineTo(dz * half, -dx * half); g.stroke(); }
      g.restore();
    }
    g.beginPath(); g.moveTo(-dz * half, dx * half); g.lineTo(dz * half, -dx * half); g.stroke();
    g.fillStyle = color; g.beginPath();                 // direction tick
    g.moveTo(dx * 11, dz * 11); g.lineTo(-dz * 5 + dx * 2, dx * 5 + dz * 2); g.lineTo(dz * 5 + dx * 2, -dx * 5 + dz * 2); g.fill();
    if (label) {
      g.font = '600 13px Segoe UI'; g.textAlign = 'left'; g.textBaseline = 'middle';
      // The label sits on the side of the line, away from the road.
      const side = dz < 0 || (dz === 0 && dx > 0) ? 1 : -1, lx = -dz * side * (half + 9), ly = dx * side * (half + 9);
      const tw = g.measureText(label).width, left = lx < -4 ? x + lx - tw > 4 : x + lx + tw > this.w - 4, ox = left ? -Math.abs(lx) - tw - (Math.abs(lx) < 9 ? 14 : 0) : Math.abs(lx) + (Math.abs(lx) < 9 ? 14 : 0);
      g.lineWidth = 4; g.strokeStyle = '#0c0f12'; g.lineJoin = 'round'; g.strokeText(label, ox, ly); g.fillStyle = color; g.fillText(label, ox, ly);
    }
    g.restore();
  }
  car(c, color, ring) {
    const g = this.g, [x, y] = this.toScreen(c.x, c.z);
    g.save(); g.translate(x, y); g.rotate(-c.h * 2 * Math.PI);
    g.beginPath(); g.moveTo(0, -13); g.lineTo(9, 10); g.lineTo(0, 5); g.lineTo(-9, 10); g.closePath();
    g.lineWidth = 4; g.strokeStyle = '#0c0f12'; g.lineJoin = 'round'; g.stroke(); g.fillStyle = color; g.fill();
    if (ring) { g.beginPath(); g.arc(0, 0, 19, 0, 7); g.lineWidth = 1.5; g.strokeStyle = color; g.stroke(); }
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
