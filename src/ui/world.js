// Roads of the game, read by the core from the archives (src/core/game_map.cpp). Close up they come in tiles, from far away as one
// overview of straight pieces. The layer is painted into a picture of its own: a moving map only shifts it.
// The kind of way to look for, one choice for tracks and guiding.
const wayFast = () => !!(S.ui && S.ui.fast);
const WayPick = done => h('select', { style: 'width:auto', 'aria-label': 'Какой путь искать', title: 'Быстрый путь выбирает магистрали, даже если он длиннее', onchange: act(async e => { S.ui.fast = e.target.value === '1'; await rpc('ui.set', { fast: S.ui.fast }); await done(); }) }, h('option', { value: '', selected: !wayFast() }, 'Кратчайший путь'), h('option', { value: '1', selected: wayFast() }, 'Быстрый путь'));
const World = {
  status: 'none', size: 2048, tiles: new Map(), asked: new Set(), wanted: new Set(), blocks: null, asking: false, version: 0,
  reset(w) {
    this.status = (w && w.status) || 'none'; this.size = (w && w.tile) || 2048;
    this.tiles.clear(); this.asked.clear(); this.wanted.clear(); this.blocks = null; this.asking = false; this.version++;
    this.ferries = new Path2D(); const f = (w && w.ferries) || []; for (let i = 0; i + 3 < f.length; i += 4) { this.ferries.moveTo(f[i], f[i + 1]); this.ferries.lineTo(f[i + 2], f[i + 3]); }
    this.cities(w && w.cities); this.repaint();
  },
  // Cities of the game itself take the place of the built-in list, which stays for a computer without the game.
  base: null, labels: [],
  cities(list) {
    this.base ||= [...CITIES];
    CITIES.splice(0, CITIES.length, ...(list && list.length ? list : this.base));
    const by = new Map();
    for (const c of CITIES) { if (!COUNTRY_NAMES[c[1]]) COUNTRY_NAMES[c[1]] = c[1][0].toUpperCase() + c[1].slice(1); if (!by.has(c[1])) by.set(c[1], []); by.get(c[1]).push(c); }
    this.labels = [...by].filter(([k]) => k !== 'russia').map(([k, c]) => ({ name: COUNTRY_NAMES[k], n: c.length, x: c.reduce((s, q) => s + q[2], 0) / c.length, z: c.reduce((s, q) => s + q[3], 0) / c.length })).sort((a, b) => b.n - a.n);
    if (S.view && S.view.cities) S.view.cities();
  },
  repaint() { if (S.view && S.view.map) S.view.map.dirty = true; },
  numbers(text) { const s = atob(text), b = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i); return new Int16Array(b.buffer); },
  key: (x, z) => x + ',' + z,
  // Tiles asked for while the map is painted go out together a moment later.
  want(x, z) {
    const k = this.key(x, z);
    if (this.asked.has(k)) return;
    this.asked.add(k);
    if (!this.wanted.size) setTimeout(() => this.fetch(), 30);
    this.wanted.add(k);
  },
  async fetch() {
    const list = [...this.wanted], version = this.version; this.wanted.clear();
    for (let i = 0; i < list.length; i += 32) {
      const part = list.slice(i, i + 32);
      try {
        const got = await rpc('map.tiles', { tiles: part.map(k => k.split(',').map(Number)) });
        if (this.status !== 'ready') return;
        for (const [x, z, data] of got.tiles) this.tiles.set(this.key(x, z), this.tile(x, z, this.numbers(data)));
        this.version++; this.repaint();
      } catch { for (const k of part) this.asked.delete(k); return; }        // no driver: asked for again with the next picture
    }
  },
  tile(tx, tz, n) {
    const ox = tx * this.size, oz = tz * this.size, groups = new Map(), roads = [];
    for (let i = 0; i + 8 < n.length; i += 9) {
      const w = n[i] / 4, ax = ox + n[i + 1] / 4, az = oz + n[i + 2] / 4, bx = ox + n[i + 3] / 4, bz = oz + n[i + 4] / 4, width = Math.abs(w);
      let g = groups.get(width); if (!g) groups.set(width, g = new Path2D());
      g.moveTo(ax, az);
      if (w < 0) g.lineTo(bx, bz);
      else g.bezierCurveTo(ax + n[i + 5] / 12, az + n[i + 6] / 12, bx - n[i + 7] / 12, bz - n[i + 8] / 12, bx, bz);
      roads.push([w, ax, az, n[i + 5] / 4, n[i + 6] / 4, bx, bz, n[i + 7] / 4, n[i + 8] / 4]);
    }
    return { groups, roads };
  },
  async overview() {
    if (this.asking || this.blocks) return;
    this.asking = true;
    try {
      const n = this.numbers((await rpc('map.overview')).data), blocks = new Map(), side = 16384;
      if (this.status !== 'ready') return;
      for (let i = 0; i + 3 < n.length; i += 4) {
        const ax = n[i] * 4, az = n[i + 1] * 4, k = this.key(Math.floor(ax / side), Math.floor(az / side));
        let b = blocks.get(k); if (!b) blocks.set(k, b = { x: Math.floor(ax / side) * side, z: Math.floor(az / side) * side, path: new Path2D() });
        b.path.moveTo(ax, az); b.path.lineTo(n[i + 2] * 4, n[i + 3] * 4);
      }
      this.blocks = [...blocks.values()]; this.side = side; this.version++; this.repaint();
    } catch { } finally { this.asking = false; }
  },
  // Paints the part of the world x0..x1, z0..z1; the canvas is already in world coordinates.
  paint(g, scale, x0, z0, x1, z1) {
    if (this.ferries) { g.lineCap = 'butt'; g.strokeStyle = '#5b8fb8'; g.lineWidth = 1.5 / scale; g.setLineDash([6 / scale, 5 / scale]); g.stroke(this.ferries); g.setLineDash([]); }
    g.lineCap = g.lineJoin = 'round';
    const near = scale >= .1, s = this.size, list = [];
    let missing = !near;
    if (near) for (let x = Math.floor(x0 / s); x * s < x1; x++) for (let z = Math.floor(z0 / s); z * s < z1; z++) { const t = this.tiles.get(this.key(x, z)); if (t) list.push(t); else { missing = true; this.want(x, z); } }
    if (missing) {
      if (!this.blocks) this.overview();
      else { g.strokeStyle = '#7a8da0'; g.lineWidth = clamp(.5 + scale * 14, .55, 2) / scale; for (const b of this.blocks) if (b.x < x1 + 2000 && b.x + this.side > x0 - 2000 && b.z < z1 + 2000 && b.z + this.side > z0 - 2000) g.stroke(b.path); }
    }
    // The edges of all roads first, then all surfaces: crossings stay open.
    for (const [color, more] of [['#73869a', 1.6], ['#34414e', 0]]) { g.strokeStyle = color; for (const t of list) for (const [w, path] of t.groups) { g.lineWidth = Math.max(w, 2.2 / scale) + more / scale; g.stroke(path); } }
  },
  // Closest road within r metres among the tiles already here.
  near(x, z, r) {
    const t = this.tiles.get(this.key(Math.floor(x / this.size), Math.floor(z / this.size)));
    let best = null;
    if (t) for (const [w, ax, az, px, pz, bx, bz, qx, qz] of t.roads) {
      const m = r + Math.hypot(bx - ax, bz - az);
      if (Math.abs(ax - x) > m || Math.abs(az - z) > m) continue;
      const p = [], n = w < 0 ? 1 : 12;
      for (let i = 0; i <= n; i++) { const f = i / n, b = f * f * (3 - 2 * f), k = f * (1 - f) * (1 - f), q = f * f * (f - 1); p.push([ax * (1 - b) + bx * b + (w < 0 ? 0 : k * px + q * qx), az * (1 - b) + bz * b + (w < 0 ? 0 : k * pz + q * qz)]); }
      const c = nearest(p, x, z);
      if (c && c.off < r && (!best || c.off < best.off)) best = c;
    }
    return best;
  }
};
on('world', w => { S.world = w; World.reset(w); if (S.viewName === 'settings' && S.view) S.view.refresh(); });
