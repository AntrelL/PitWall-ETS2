// ---- parts shared by the race, telemetry and engineer pages ------------------------------
const TIMING = { purple: '#c67bff', green: '#3ddc84', yellow: '#ffcf40', red: '#ff5449' };
const closedPath = t => t.circuit && t.path.length > 2 ? [...t.path, t.path[0]] : t.path;
const lapCells = t => t.circuit ? [...t.gates.keys()].slice(1).concat(0) : [...t.gates.keys()].slice(1);   // gates that end a sector

// The race on the screen: the current run, otherwise the last one of this track.
function shownRun(l) {
  if (l.race.run) return l.race.run;
  const r = S.lastRun && runById(S.lastRun);
  return r && r.trackId === S.selectedTrack ? r : null;
}
function setText(e, v) { v = L(v); if (e.textContent !== v) e.textContent = v; }

// Pieces of the route between neighbouring gates, used to colour the track by sector.
const sectorCache = new WeakMap();
function sectorPaths(t) {
  if (sectorCache.has(t)) return sectorCache.get(t);
  const out = {}, path = closedPath(t);
  if (path.length > 1 && t.gates.length > 1) {
    const at = [0]; for (let i = 1; i < path.length; i++) at.push(at[i - 1] + Math.hypot(path[i][0] - path[i - 1][0], path[i][1] - path[i - 1][1]));
    const pos = t.gates.map(g => nearest(path, g.x, g.z));
    const piece = (a, b) => [[a.x, a.z], ...path.filter((_, i) => at[i] > a.dist && at[i] < b.dist), [b.x, b.z]];
    lapCells(t).forEach(to => {
      const a = pos[to === 0 ? t.gates.length - 1 : to - 1], b = pos[to];
      if (a.dist <= b.dist) out[to] = piece(a, b);
      else if (t.circuit) out[to] = [...piece(a, { ...nearest(path.slice(-2), ...path[path.length - 1]), dist: Infinity }), ...piece({ x: path[0][0], z: path[0][1], dist: -1 }, b)];
    });
  }
  sectorCache.set(t, out);
  return out;
}
// Colours of the sectors already driven on this lap: [[points, colour], ...]
function sectorTint(t, l) {
  const run = l && l.race.run;
  if (!run) return null;
  const ref = l.race.reference && l.race.reference.passes, parts = sectorPaths(t);
  return run.passes.filter(p => p.lap === run.lap && parts[p.gate] && !(p.gate === 0 && t.circuit)).map(p => [parts[p.gate], TIMING[sectorClass(p, t.gates.length, ref, l.race.bestSectors)]]);
}

// One cell per sector of the current lap: time and colour once driven, the reference time before that.
function SectorBar() {
  const el = h('div.sectors');
  let key = '';
  return { el, update(l) {
    const t = trackById(S.selectedTrack), run = shownRun(l), race = l.race;
    el.classList.toggle('hidden', !t || t.gates.length < 2);
    if (!t || t.gates.length < 2) return;
    const cells = lapCells(t), passes = run ? run.passes : [], ref = race.reference && race.reference.id !== (run && run.id) ? race.reference.passes : null;
    const lap = race.run ? race.run.lap : passes.reduce((m, p) => Math.max(m, p.lap), 0);
    const k = [t.id, t.revision, passes.length, lap, race.run && race.run.nextGate, race.reference && race.reference.id, race.bestSectors].join();
    if (k === key) return;
    key = k;
    fill(el, cells.map((g, i) => {
      const p = passes.find(p => p.lap === lap && p.gate === g), r = ref && (ref.find(q => q.lap === lap && q.gate === g && !q.missed) || ref.find(q => q.gate === g && !q.missed));
      const cls = p ? sectorClass(p, t.gates.length, ref, race.bestSectors) : '', next = race.run && race.run.nextGate === g;
      return h('div.sector', { class: (cls ? 'done ' + cls : '') + (next ? ' next' : ''), title: gateLabel(t.gates[g], g, t.circuit, t.gates.length) },
        cells.length <= 8 && h('span', {}, (Lang.en ? 'S' : 'С') + (i + 1)), h('b', {}, p ? (p.missed ? 'пропуск' : p.segment.toFixed(cells.length > 6 ? 1 : 3)) : r ? r.segment.toFixed(cells.length > 6 ? 1 : 3) : '—'));
    }));
  } };
}

// Numbers of pedals and steering for the eye. A steady hand gives a steady number, a real move shows at once.
// Only the shown number is calmed: bars, charts and recordings keep every measured value.
const calmed = new Map();
function percent(key, v, t = performance.now() / 1000) {
  const now = Math.round(v * 100);
  if (S.ui && S.ui.calm === false) return now;
  let m = calmed.get(key);
  if (!m || t - m.t > 1 || t < m.t) calmed.set(key, m = { v, t, shown: now });
  const far = Math.abs(v - m.v) / .04, k = 1 - Math.exp(-(t - m.t) * (1 + far * far) / .5);
  m.v += (v - m.v) * k; m.t = t;
  if (now === 0 && Math.abs(m.v) < .012 || Math.abs(now) === 100) { m.v = v; m.shown = now; }     // the ends are always exact
  else if (Math.abs(m.v * 100 - m.shown) > .8) m.shown = Math.round(m.v * 100);
  return m.shown;
}

// The rev counter is shared with panels and phones, see panel.js.
const zoneOf = (rpm, z) => rpm >= z[2] ? 'red' : rpm >= z[1] ? 'yellow' : rpm >= z[0] ? 'green' : '';
const { zonesOf, RevBar } = Panels;

// fine: at least this many dots per pixel, for drawings with slanted thin lines
function sizeCanvas(c, fine = 1) {
  const d = Math.max(devicePixelRatio, fine), w = c.clientWidth, hh = c.clientHeight, g = c.getContext('2d');
  if (c.width !== Math.round(w * d) || c.height !== Math.round(hh * d)) { c.width = Math.round(w * d); c.height = Math.round(hh * d); }
  g.setTransform(d, 0, 0, d, 0, 0); g.clearRect(0, 0, w, hh);
  return [g, w, hh];
}

// Load the driver feels: braking pushes forward (up), a left turn pushes to the right.
function GMeter() {
  const c = h('canvas.gmeter', { 'aria-label': 'Перегрузка' });
  return { el: c, update() {
    const [g, w, hh] = sizeCanvas(c), r = Math.min(w, hh) / 2 - 16, x = w / 2, y = hh / 2, top = 1.5;
    if (r < 10) return;
    g.strokeStyle = '#2f3843'; g.lineWidth = 1;
    for (const v of [.5, 1, 1.5]) { g.beginPath(); g.arc(x, y, r * v / top, 0, 7); g.stroke(); }
    g.beginPath(); g.moveTo(x - r, y); g.lineTo(x + r, y); g.moveTo(x, y - r); g.lineTo(x, y + r); g.stroke();
    g.fillStyle = '#77828f'; g.font = '11px Segoe UI Variable Text,Segoe UI'; g.textAlign = 'left'; g.textBaseline = 'alphabetic'; g.fillText('1 g', x + r / top + 3, y - 4);
    const pts = S.hist.slice(-60);
    const P = p => { const k = Math.min(1, top / (Math.hypot(p.gx, p.gz) || 1)); return [x + p.gx * k * r / top, y + p.gz * k * r / top]; };
    pts.forEach((p, i) => { const [a, b] = P(p); g.fillStyle = `rgba(95,179,255,${i / pts.length * .45})`; g.beginPath(); g.arc(a, b, 2.5, 0, 7); g.fill(); });
    const last = pts[pts.length - 1];
    if (last) { const [a, b] = P(last); g.fillStyle = '#eef1f4'; g.beginPath(); g.arc(a, b, 6, 0, 7); g.fill(); }
  } };
}

// The same for the race page: small, with the way of the last two seconds and the number under it.
function ForceView() {
  const c = h('canvas', { 'aria-label': 'Перегрузка' }), label = h('div.sliptext.gforce');
  return { el: h('div.forcebox', { title: 'Куда прижимает пилота. Кольца: 0,5 и 1 g' }, c, label), update(l) {
    const a = l.state.accel || [0, 0, 0], [g, w, hh] = sizeCanvas(c), r = Math.min(w, hh) / 2 - 3, x = w / 2, y = hh / 2, top = 1.25;
    setText(label, `Перегрузка ${(Math.hypot(a[0], a[2]) / 9.81).toFixed(1)} g`); if (r < 10) return;
    g.fillStyle = '#0d1014'; g.strokeStyle = '#3d4855'; g.lineWidth = 1.5; g.beginPath(); g.arc(x, y, r, 0, 7); g.fill(); g.stroke();
    g.strokeStyle = '#2a323c'; g.lineWidth = 1; for (const v of [.5, 1]) { g.beginPath(); g.arc(x, y, r * v / top, 0, 7); g.stroke(); }
    g.beginPath(); g.moveTo(x - r, y); g.lineTo(x + r, y); g.moveTo(x, y - r); g.lineTo(x, y + r); g.stroke();
    const P = (gx, gz) => { const k = Math.min(1, top / (Math.hypot(gx, gz) || 1)) * (r - 6) / top; return [x + gx * k, y + gz * k]; }, end = S.hist.length ? S.hist[S.hist.length - 1].t : 0, way = S.hist.slice(-120).filter(p => end - p.t < 2).map(p => [...P(p.gx, p.gz), (end - p.t) / 2]);
    g.lineCap = 'round'; g.lineWidth = 3; for (let i = 1; i < way.length; i++) { g.strokeStyle = `rgba(95,179,255,${(1 - way[i][2]) * .7})`; g.beginPath(); g.moveTo(way[i - 1][0], way[i - 1][1]); g.lineTo(way[i][0], way[i][1]); g.stroke(); }
    const [px, py] = way.length ? way[way.length - 1] : P(-a[0] / 9.81, -a[2] / 9.81); g.fillStyle = '#5fb3ff'; g.strokeStyle = '#eef1f4'; g.lineWidth = 2; g.beginPath(); g.arc(px, py, 5, 0, 7); g.fill(); g.stroke();
  } };
}

// The last minute of telemetry in lanes with a common time axis.
const HISTORY = 60;
function RollChart() {
  const c = h('canvas', { 'aria-label': 'Телеметрия за минуту' }), el = h('div.roll', {}, c);
  return { el, update() {
    const [g, w, hh] = sizeCanvas(c), H = S.hist, L = 108, R = 64;
    if (w < 200 || hh < 120) return;
    const end = H.length ? H[H.length - 1].t : 0, X = t => w - R - (end - t) / HISTORY * (w - L - R);
    let v = 100; for (const p of H) v = Math.max(v, p.v);
    v = Math.ceil(v / 50) * 50;
    const last = H[H.length - 1], gear = last ? (last.gear < 0 ? 'R' : last.gear || 'N') : '', top = Math.max(6, ...H.map(p => p.gear));
    const lanes = [
      ['Скорость', 'км/ч', .29, [['v', '#5fb3ff', 0, v]], last && Math.round(last.v), v],
      ['Обороты', 'об/мин', .17, [['rpm', '#eef1f4', 0, last && last.limit || 1]], last && [[String(Math.round(last.rpm)), TIMING[S.live && S.live.state ? zoneOf(last.rpm, zonesOf(S.live.state)) : ''] || '#eef1f4']]],
      ['Педали', '%', .18, [['clu', '#77828f', 0, 1], ['thr', '#3ddc84', 0, 1], ['brk', '#ff5449', 0, 1]], last && [['clu', '#a3adb9'], ['thr', '#3ddc84'], ['brk', '#ff5449']].map(([k, color]) => [percent('chart-' + k, last[k]) + '%', color])],
      ['Скольжение', '%', .14, [['slip', '#ffcf40', -1, 1]], last && percent('chart-slip', last.slip) + '%'],
      ['Передача', '', .11, [['gear', '#eef1f4', 0, top]], gear],
      ['Руль', '', .11, [['steer', '#ffcf40', 1, -1]], last && percent('chart-steer', -last.steer) + '%']];
    let y = 12; const bottom = 26, sum = hh - y - bottom;
    g.lineWidth = 1; g.strokeStyle = '#232b34'; g.fillStyle = '#77828f'; g.font = '12px Segoe UI Variable Text,Segoe UI'; g.textBaseline = 'alphabetic';
    for (let s = 0; s <= HISTORY; s += 10) { const x = Math.round(X(end - s)) + .5; g.beginPath(); g.moveTo(x, y); g.lineTo(x, hh - bottom); g.stroke(); g.textAlign = 'center'; g.fillText(s ? `−${s} с` : 'сейчас', x, hh - 8); }
    for (const [name, unit, share, lines, now, max] of lanes) {
      const A = y, B = sum * share - 14; y += sum * share;
      g.strokeStyle = '#2f3843'; g.lineWidth = 1; g.beginPath(); g.moveTo(L, A + B + .5); g.lineTo(w - R, A + B + .5); g.stroke();
      g.textAlign = 'left'; g.fillStyle = '#a3adb9'; g.font = '13px Segoe UI'; g.fillText(name, 14, A + 12); g.fillStyle = '#77828f'; g.font = '12px Segoe UI'; g.fillText(max ? `до ${max} ${unit}` : unit, 14, A + 28);
      for (const [k, color, lo, hi] of lines) {
        g.strokeStyle = color; g.lineWidth = 1.8; g.lineJoin = 'round'; g.beginPath(); let pen = 0;
        for (const p of H) { const x = X(p.t); if (x < L) continue; const q = A + B - (clamp((p[k] - lo) / (hi - lo), 0, 1)) * B; if (!pen || p.t - pen > .5) g.moveTo(x, q); else g.lineTo(x, q); pen = p.t; }
        g.stroke();
      }
      if (now != null && now !== false) { g.fillStyle = '#eef1f4'; g.font = '600 17px Bahnschrift,Segoe UI'; g.textAlign = 'left'; (Array.isArray(now) ? now : [[String(now), '#eef1f4']]).forEach(([text, color], i, all) => { g.fillStyle = color; if (all.length > 1) g.font = '600 14px Segoe UI Variable Text,Segoe UI'; g.fillText(text, w - R + 10, A + B / 2 + 6 + (i - (all.length - 1) / 2) * 17); }); }
    }
  } };
}

// Record, ideal lap and fuel forecast of the selected track.
function Records() {
  const el = h('div.records'), cells = {};
  for (const [k, n, hint] of [['best', 'Рекорд', 'Лучший зачётный заезд'], ['lap', 'Лучший круг', ''], ['ideal', 'Идеальный', 'Сумма лучших секторов'], ['fuel', 'Топлива на', 'По текущему расходу']]) el.append(h('div', { title: hint }, h('span', {}, n), cells[k] = h('b', {}, '—')));
  const lapName = cells.lap.previousSibling;
  return { el, update(l) {
    const t = trackById(S.selectedTrack), best = t && runById(t.bestRun), sectors = l.race.bestSectors || [];
    setText(cells.best, best ? fmtTime(best.total) : '—');
    let lap = Infinity; if (t && t.circuit) for (const r of S.runs) if (r.trackId === t.id && r.trackRevision === t.revision && r.bestLap) lap = Math.min(lap, r.bestLap);
    const stage = t && !t.circuit, run = l.race.run;                    // a rally stage has no laps: show what is left
    setText(lapName, stage ? 'До финиша' : 'Лучший круг');
    setText(cells.lap, stage ? (run && run.left != null ? fmtDist(run.left) : t.path.length > 1 ? fmtDist(pathLength(t.path)) : '—') : isFinite(lap) ? fmtTime(lap) : '—');
    setText(cells.ideal, t && sectors.length && sectors.length === lapCells(t).length && sectors.every(s => s > 0) ? fmtTime(sectors.reduce((a, b) => a + b, 0)) : '—');
    const len = t && t.path.length > 1 ? (t.lengthKm ||= pathLength(closedPath(t)) / 1000) : 0, use = l.state && l.state.fuelAverage;
    setNum(cells.fuel, !l.car || !use ? '—' : len && t.circuit ? plural(Math.floor(l.car.fuel / (use * len)), 'круг', 'круга', 'кругов') : Math.round(l.car.fuel / use) + ' км');
  } };
}

// Top view of the car. A wheel fills upwards when it spins and downwards when it is locked;
// the dashed line shows where the car really moves when it slides sideways.
function SlipView() {
  const c = h('canvas', { 'aria-label': 'Скольжение колёс' }), label = h('div.sliptext'), el = h('div.slip', { title: 'Пунктир — куда машина едет на самом деле, угол от носа — занос. Колёса: жёлтое буксует, красное заблокировано' }, c, label);
  let held = '', mild = false, until = 0, a = 0, seen = 0, on = false, since = 0, before = 0;
  return { el, update(l) {
    const [g, w, hh] = sizeCanvas(c), W = l.state.wheels, rowsN = Math.max(2, Math.ceil(W.length / 2)), x = w / 2, H = hh - 8, bw = Math.min(w * .3, H * .42), wh = Math.min(H / rowsN * .74, 40), ww = Math.max(12, wh * .42);
    if (w < 40 || hh < 40) return;
    g.strokeStyle = '#3d4855'; g.lineWidth = 1.5; g.beginPath(); g.roundRect(x - bw / 2, 4, bw, H, bw * .3); g.stroke();
    g.beginPath(); g.moveTo(x - bw * .36, 4 + H * .3); g.lineTo(x + bw * .36, 4 + H * .3); g.stroke();
    W.forEach((q, i) => {
      const cx = x + (i % 2 ? 1 : -1) * (bw / 2 + ww * .75), k = Math.floor(i / 2), cy = 4 + H * (rowsN === 1 ? .5 : .17 + .66 * k / (rowsN - 1)), s = clamp(q.slip, -1, 1);
      g.globalAlpha = q.ground ? 1 : .35;
      g.fillStyle = '#0d1014'; g.strokeStyle = s > .15 ? TIMING.yellow : s < -.15 ? TIMING.red : '#77828f'; g.beginPath(); g.roundRect(cx - ww / 2, cy - wh / 2, ww, wh, 3); g.fill();
      g.fillStyle = s > 0 ? TIMING.yellow : TIMING.red; const f = Math.min(1, Math.abs(s) * 1.6) * wh / 2; g.fillRect(cx - ww / 2, s > 0 ? cy - f : cy, ww, f); g.stroke();
      g.globalAlpha = 1;
    });
    // The angle wanders around any single limit in a bend, so it is smoothed, comes at 4°, goes below 2° and fades instead of blinking.
    const real = l.car.drift || 0, tick = performance.now(), dt = Math.min(tick - before, 200); before = tick;
    a = Math.abs(real - a) > 180 ? real : a + (real - a) * (1 - Math.exp(-dt / 150));
    if (!on && Math.abs(a) > 4) { on = true; since = tick; } else if (on && Math.abs(a) < 2 && tick - since > 800) on = false;
    seen += ((on ? 1 : 0) - seen) * (1 - Math.exp(-dt / (on ? 120 : 300)));
    // Drift: the car is drawn nose up, the dashed arrow is where it really goes, the angle between them is filled.
    if (seen > .03) {
      const len = H * .47, y = hh / 2 + H * .1, to = a * Math.PI / 180, colour = Math.abs(a) > 9 ? TIMING.yellow : '#5fb3ff';
      g.save(); g.translate(x, y); g.fillStyle = g.strokeStyle = colour;
      g.globalAlpha = .22 * seen; g.beginPath(); g.moveTo(0, 0); g.arc(0, 0, len * .8, Math.min(0, to) - Math.PI / 2, Math.max(0, to) - Math.PI / 2); g.fill();
      g.globalAlpha = .5 * seen; g.lineWidth = 1; g.beginPath(); g.moveTo(0, 0); g.lineTo(0, -len * .8); g.stroke();
      g.globalAlpha = seen; g.rotate(to); g.lineWidth = 2.5; g.setLineDash([5, 4]); g.beginPath(); g.moveTo(0, 0); g.lineTo(0, -len + 7); g.stroke(); g.setLineDash([]);
      g.beginPath(); g.moveTo(-5, -len + 8); g.lineTo(5, -len + 8); g.lineTo(0, -len); g.fill(); g.restore();
    }
    // Short events stay readable for a moment.
    const s = l.car.slip || 0, now = performance.now(), text = Math.abs(a) > 9 ? `Занос ${Math.round(Math.abs(a))}°` : s > .15 ? `Пробуксовка ${Math.round(s * 100)}%` : s < -.15 ? `Блокировка ${Math.round(-s * 100)}%` : on ? `Занос ${Math.round(Math.abs(a))}°` : '';
    if (text) { held = text; mild = Math.abs(a) <= 9 && Math.abs(s) <= .15; until = now + 600; }
    setText(label, now < until ? held : 'Без скольжения');
    label.className = 'sliptext ' + (now >= until ? 'dim' : held.startsWith('Блок') ? 'red' : mild ? 'blue' : 'yellow');
  } };
}
// Lamps of the dashboard in two rows: lights with the indicators together in the middle, warnings below.
function LampRow() {
  const names = { lowBeam: 'Ближний свет', highBeam: 'Дальний свет', hazard: 'Аварийные огни', parkingBrake: 'Ручник', fuelWarning: 'Мало топлива', oilWarning: 'Давление масла', waterWarning: 'Перегрев воды', batteryWarning: 'Аккумулятор' };
  const lamp = k => { const [, c, d] = Panels.Lamps.find(l => l[0] === k); return [k, c, d, names[k]]; };
  const list = [lamp('lowBeam'), ['turnLeft', TIMING.green, Panels.Kinds.turnLeft.d, 'Поворот налево'], lamp('hazard'), ['turnRight', TIMING.green, Panels.Kinds.turnRight.d, 'Поворот направо'], lamp('highBeam'), ...['parkingBrake', 'fuelWarning', 'oilWarning', 'waterWarning', 'batteryWarning'].map(lamp)];
  const make = ([k, c, d, n]) => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'svg'), p = document.createElementNS('http://www.w3.org/2000/svg', 'path'); s.setAttribute('viewBox', '0 0 24 24'); p.setAttribute('d', d); s.append(p); return h('i', { class: k.startsWith('turn') ? 'blink' : '', style: '--c:' + c, title: n, 'data-lamp': k }, s); };
  const all = list.map(make);
  return { el: h('div.lamprow', {}, all), update(l) { list.forEach(([k], i) => all[i].classList.toggle('on', !!(Panels.Kinds[k] ? Panels.Kinds[k].on(l) : l.state[k]))); } };
}
function CarStatus() {
  const slip = SlipView(), rows = {}, el = h('div.carstatus', {}, slip.el, h('div', {}, h('div.kvhead', {}, 'Состояние'), h('div.kv', {}, [['fuel', 'Топливо'], ['avg', 'Расход'], ['oil', 'Масло'], ['water', 'Вода'], ['brakes', 'Тормоза']].map(([k, n]) => [h('span', {}, n), rows[k] = h('b', {}, '—')]))),
    h('div.wear', { title: 'Износ и повреждения частей машины, 0 % — целая' }, h('div.kvhead', {}, 'Повреждения'), h('div.kv', {}, ['Двигатель', 'Коробка', 'Кабина', 'Шасси', 'Колёса'].map((n, i) => [h('span', {}, n), rows['w' + i] = h('b', {}, '—')]))));
  return { el, update(l) {
    const s = l.state, set = (k, v, cls = '') => { setNum(rows[k], v); if (rows[k].className !== cls) rows[k].className = cls; };
    set('fuel', `${l.car.fuel.toFixed(1)} / ${Math.round(s.fuelCapacity)} л`, s.fuelWarning ? 'red' : ''); set('avg', s.fuelAverage ? (s.fuelAverage * 100).toFixed(1) + ' л/100' : '—');
    set('oil', Math.round(s.oilTemp) + ' °C', s.oilWarning ? 'red' : ''); set('water', Math.round(s.waterTemp) + ' °C', s.waterWarning ? 'red' : ''); set('brakes', Math.round(s.brakeTemp) + ' °C');
    s.wear.forEach((w, i) => set('w' + i, (w * 100).toFixed(1) + ' %', w > .5 ? 'red' : w > .15 ? 'yellow' : ''));
    slip.update(l);
  } };
}

// Clock with the gap to the reference and the lap line.
function Clock() {
  const clock = h('div.clock', {}, '0:00.000'), delta = h('div.delta'), lap = h('div.dim.ell');
  return { el: h('div.clockbox', {}, h('div.row.between', { style: 'align-items:flex-end' }, clock, delta), lap), update(l) {
    const race = l.race, run = race.run, t = trackById(S.selectedTrack), last = !run && shownRun(l);
    setText(clock, run ? fmtTime(run.elapsed) : last ? fmtTime(last.total) : '0:00.000');
    setText(delta, run && race.delta != null ? fmtGap(race.delta, 2) : '');
    delta.className = 'delta ' + (race.delta <= 0 ? 'green' : 'yellow');
    setText(lap, run ? (t && t.circuit ? `Круг ${run.lap + 1}${run.plannedLaps ? ' из ' + run.plannedLaps : ''}, ${fmtTime(run.lapTime, 1)}` : 'Пройдено ' + fmtDist(run.distance)) + (run.offRoute ? `, ${Math.round(run.routeOffset)} м от трассы` : run.valid ? '' : ', не в зачёт')
      : last ? 'Последний заезд' + (last.finished ? '' : ': сход') : t ? t.name : 'Трасса не выбрана');
  } };
}
// A line of text into the common log: both sides see the same one.
function logLine() {
  const text = h('input', { maxlength: 120, placeholder: 'Написать в журнал', 'aria-label': 'Написать в журнал' });
  return h('form.logline', { onsubmit: act(async e => { e.preventDefault(); const t = text.value.trim(); if (!t) return; text.value = ''; await rpc('pit.message', { text: t, seconds: 7, from: S.ui.role === 'driver' ? 'driver' : 'engineer' }); }) }, text);
}
const logRow = e => h('div', { class: 'l-' + e.type + (performance.now() - e.at < 300 ? ' new' : '') }, h('span.num', {}, e.time), e.text);
