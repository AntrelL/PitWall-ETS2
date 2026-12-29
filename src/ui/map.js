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

class MapView {
  constructor({ draw, onpointer, follow = false }) {
    this.canvas = h('canvas', { 'aria-label': 'Карта' });
    this.followBtn = h('button', { onclick: () => this.setFollow(!this.follow), 'aria-pressed': 'false' }, 'За машиной');
    this.el = h('div.map', {}, this.canvas, h('div.maptools', {},
      this.followBtn,
      h('button', { onclick: () => this.fit() }, 'Вся трасса'),
      h('button.icon', { onclick: () => this.zoom(1.5), 'aria-label': 'Приблизить' }, '+'),
      h('button.icon', { onclick: () => this.zoom(1 / 1.5), 'aria-label': 'Отдалить' }, '−')));
    this.draw = draw; this.onpointer = onpointer; this.content = null;
    this.cx = 0; this.cz = 0; this.scale = .5; this.dirty = true; this.fitted = false;
    this.setFollow(follow);
    const c = this.canvas;
    c.addEventListener('wheel', e => { e.preventDefault(); this.zoom(Math.exp(-e.deltaY * .0015), e.offsetX, e.offsetY); }, { passive: false });
    c.addEventListener('pointerdown', e => {
      const p = this.event(e);
      c.setPointerCapture(e.pointerId);
      if (e.button === 0 && this.onpointer && this.onpointer('down', p)) this.drag = 'tool';
      else this.drag = { x: e.offsetX, y: e.offsetY, cx: this.cx, cz: this.cz };
    });
    c.addEventListener('pointermove', e => {
      if (this.drag && this.drag !== 'tool') {
        const d = this.drag;
        if (Math.hypot(e.offsetX - d.x, e.offsetY - d.y) > 3 && this.follow) this.setFollow(false);
        this.cx = d.cx - (e.offsetX - d.x) / this.scale; this.cz = d.cz - (e.offsetY - d.y) / this.scale; this.dirty = true;
      } else if (this.onpointer) this.onpointer(this.drag ? 'drag' : 'hover', this.event(e));
    });
    const up = e => { if (this.drag === 'tool') this.onpointer('up', this.event(e)); this.drag = null; };
    c.addEventListener('pointerup', up); c.addEventListener('pointercancel', up);
    c.addEventListener('dblclick', e => this.onpointer && this.onpointer('double', this.event(e)));
    this.observer = new ResizeObserver(() => { this.dirty = true; if (!this.fitted) this.fit(); });
    this.observer.observe(this.el);
    const loop = () => {
      if (this.dead) return;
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
  zoom(k, px = this.w / 2, py = this.h / 2) {
    if (this.follow) { px = this.w / 2; py = this.h / 2; }
    const s = clamp(this.scale * k, .002, 40), wx = this.cx + (px - this.w / 2) / this.scale, wz = this.cz + (py - this.h / 2) / this.scale;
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
    this.fitted = true; this.setFollow(false);
    this.cx = (b[0] + b[2]) / 2; this.cz = (b[1] + b[3]) / 2;
    this.scale = clamp(Math.min((w - 110) / Math.max(b[2] - b[0], 60), (hh - 130) / Math.max(b[3] - b[1], 60)), .002, 6);
  }
  render() {
    const dpr = devicePixelRatio, w = this.w = this.el.clientWidth, hh = this.h = this.el.clientHeight, c = this.canvas;
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(hh * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(hh * dpr); }
    const g = this.g = c.getContext('2d');
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.clearRect(0, 0, w, hh);
    this.grid(g, w, hh);
    if (S.roads) this.world(() => { g.lineCap = g.lineJoin = 'round'; g.strokeStyle = '#2b343f'; g.lineWidth = Math.max(9, 3 / this.scale); g.stroke(S.roads.path); });
    this.draw(this);
  }
  world(f) { const g = this.g; g.save(); g.translate(this.w / 2, this.h / 2); g.scale(this.scale, this.scale); g.translate(-this.cx, -this.cz); f(); g.restore(); }
  grid(g, w, hh) {
    const step = [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000].find(s => s * this.scale > 90) || 100000;
    g.strokeStyle = '#171c22'; g.lineWidth = 1; g.beginPath();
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
