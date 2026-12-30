// ---- track editor -------------------------------------------------------------------
const Draft = { track: null, dirty: false, undo: [], redo: [] };
const uid = () => 'g' + Math.random().toString(36).slice(2, 9);
const newTrack = () => ({ id: '', name: L('Новая трасса'), notes: '', circuit: true, standingStart: true, grid: { ...GRID }, laps: 3, gates: [], path: [], points: [] });

function TracksView() {
  let mode = 'select', sel = -1, grab = null, ghost = null, drawing = null;
  let pts = null, asked = 0, gaps = [], ferry = false, gone = false;                // points of the route while the way is being found; pieces without a known road
  const list = h('div.list.grow.scroll'), inspector = h('div.pad.stack.grow.scroll'), foot = h('div.pad.row.wrap', { style: 'border-top:1px solid var(--line)' });
  const hint = h('div.maphint'), bar = h('div.mapbar');

  const map = new MapView({
    arrows: true,
    draw(m) {
      const t = Draft.track;
      if (t) {
        const path = t.circuit && t.path.length > 2 && !drawing ? [...t.path, t.path[0]] : t.path;
        if (!drawing) m.track(path);
        m.line(path, '#5fb3ff', drawing ? 4 : 2);
        if (drawing && ghost && t.path.length) m.line([t.path[t.path.length - 1], [ghost.x, ghost.z]], '#5fb3ff', 2, [6, 6]);
        t.gates.forEach((g, i) => m.gate(g, { start: i === 0 && t, selected: i === sel, color: i === sel ? '#5fb3ff' : '#eef1f4', label: gateLabel(g, i, t.circuit, t.gates.length) }));
        if (sel >= 0 && mode === 'select') { const [x, y] = handle(m, t.gates[sel]); m.g.beginPath(); m.g.arc(x, y, 7, 0, 7); m.g.fillStyle = '#5fb3ff'; m.g.fill(); }
        if (mode === 'points') {
          for (const g of gaps) m.line(g, '#ffcf40', 3, [8, 7]);
          (pts || t.points || []).forEach(([x, z], i) => { const [a, b] = m.toScreen(x, z), g = m.g; g.beginPath(); g.arc(a, b, 10, 0, 7); g.fillStyle = '#12171d'; g.fill(); g.lineWidth = 2; g.strokeStyle = '#5fb3ff'; g.stroke(); g.fillStyle = '#eef1f4'; g.font = '600 12px Segoe UI'; g.textAlign = 'center'; g.textBaseline = 'middle'; g.fillText(String(i + 1), a, b + .5); });
        }
        if (mode === 'gate' && ghost) m.gate(ghost, { color: 'rgba(95,179,255,.8)' });
      }
      const l = S.live;
      if (l && l.car) { m.moving = true; m.car(shownCar(), '#ffcf40', false); }
    },
    onpointer
  });
  map.content = () => Draft.track && (Draft.track.path.length || Draft.track.gates.length) ? [...Draft.track.path, ...Draft.track.gates.map(g => [g.x, g.z])] : null;
  map.el.append(bar, hint);
  // Rotation handle floats in front of the selected line.
  const handle = (m, g) => { const [x, y] = m.toScreen(g.x, g.z), [dx, dz] = dirOf(g.heading); return [x + dx * 46, y + dz * 46]; };

  function change(f, { merge } = {}) {
    const before = JSON.stringify(Draft.track);
    f(Draft.track);
    if (JSON.stringify(Draft.track) === before) return;
    if (!merge || Draft.merge !== merge) { Draft.undo.push(before); if (Draft.undo.length > 100) Draft.undo.shift(); }
    Draft.merge = merge || null; Draft.redo.length = 0; Draft.dirty = true;
    render(merge);
  }
  function step(from, to) {
    if (!from.length) return;
    to.push(JSON.stringify(Draft.track)); Draft.track = JSON.parse(from.pop()); Draft.dirty = true; Draft.merge = null; asked++; pts = null; gaps = []; ferry = false;
    sel = Math.min(sel, Draft.track.gates.length - 1); render();
  }
  function snapped(p) {
    const r = Math.max(12, 18 / map.scale), t = Draft.track;
    const path = t.circuit && t.path.length > 2 ? [...t.path, t.path[0]] : t.path;
    const n = nearest(path, p.x, p.z);
    return n && n.off < r ? n : World.near(p.x, p.z, r) || (S.roads ? S.roads.near(p.x, p.z, r) : null);
  }
  // The place of a new gate follows the route; without a route it goes last (before the finish of a sprint).
  function insertAt(t, g) {
    if (!t.gates.length) return 0;
    if (t.path.length > 1) {
      const path = t.circuit ? [...t.path, t.path[0]] : t.path, len = pathLength(path), s0 = nearest(path, t.gates[0].x, t.gates[0].z).dist;
      const pos = q => { const d = nearest(path, q.x, q.z).dist - s0; return t.circuit ? (d + len) % len : d; }, mine = pos(g);
      for (let i = 1; i < t.gates.length; i++) if (pos(t.gates[i]) > mine) return i;
      return t.gates.length;
    }
    return !t.circuit && t.gates.length > 1 ? t.gates.length - 1 : t.gates.length;
  }
  function addGate(g) {
    change(t => { const i = insertAt(t, g); t.gates.splice(i, 0, { id: uid(), name: '', y: 0, hasHeight: false, width: t.gates.length ? t.gates[0].width : 14, ...g }); sel = i; });
    render();
  }

  // The way through the points along known roads. An answer that comes after a newer question is dropped.
  const findWay = act(async points => {
    const t = Draft.track, run = ++asked;
    pts = points; map.dirty = true;
    try {
      const legs = points.length > 1 ? (await rpc('roads.route', { points, closed: t.circuit, fast: wayFast() })).legs : [];
      if (run !== asked || Draft.track !== t || gone) return;
      const path = [];
      for (const l of legs) for (const q of l.path) { const p = path[path.length - 1]; if (!p || Math.hypot(p[0] - q[0], p[1] - q[1]) > .5) path.push(q); }
      if (t.circuit && path.length > 2 && Math.hypot(path[0][0] - path[path.length - 1][0], path[0][1] - path[path.length - 1][1]) < .5) path.pop();
      const way = simplify(path, 1);
      gaps = legs.filter(l => !l.onRoad).map(l => l.path); ferry = legs.some(l => l.ferry);
      change(t => { t.points = points; t.path = way; });
    } finally { if (run === asked) { pts = null; map.dirty = true; } }
  });
  const pointAt = p => (pts || Draft.track.points || []).findIndex(([x, z]) => { const [a, b] = map.toScreen(x, z); return Math.hypot(a - p.px, b - p.py) < 14; });
  // A click on the found way puts the new point between its neighbours, elsewhere it goes to the end.
  function addPoint(p) {
    const t = Draft.track, all = [...(pts || t.points || [])], way = closedPath(t), n = all.length > 1 && !pts && nearest(way, p.x, p.z);
    let at = all.length;
    if (n && n.off * map.scale < 9) { const later = all.findIndex((q, i) => i && nearest(way, q[0], q[1]).dist > n.dist); if (later > 0) at = later; }
    all.splice(at, 0, [p.x, p.z]); findWay(all);
  }

  function onpointer(type, p) {
    const t = Draft.track;
    if (!t) return false;
    if (mode === 'points') {
      if (type === 'down') { const i = pointAt(p); if (i >= 0) { grab = { point: i, px: p.px, py: p.py }; return true; } return false; }
      if (type === 'drag' && grab) { if (grab.on || Math.hypot(p.px - grab.px, p.py - grab.py) > 4) { grab.on = true; pts = (pts || t.points).map((q, i) => i === grab.point ? [p.x, p.z] : q); map.dirty = true; } return true; }
      if (type === 'up') { const g = grab; grab = null; if (g && g.on) findWay(pts); return true; }
      if (type === 'context') { const i = pointAt(p); if (i >= 0) findWay((pts || t.points).filter((_, k) => k !== i)); }
      if (type === 'click') addPoint(p);
      return false;
    }
    if (mode === 'path') {
      if (type === 'hover') { ghost = p; map.dirty = true; }
      if (type === 'down') { const last = t.path[t.path.length - 1]; if (!last || Math.hypot(last[0] - p.x, last[1] - p.z) * map.scale > 4) change(t => { t.path.push([p.x, p.z]); t.points = []; }); return true; }
      if (type === 'double') setMode('select');
      return false;
    }
    if (mode === 'gate') {
      if (type === 'hover') { const n = snapped(p); ghost = { x: n ? n.x : p.x, z: n ? n.z : p.z, heading: n ? n.heading : ghost ? ghost.heading : 0, width: t.gates.length ? t.gates[0].width : 14 }; map.dirty = true; }
      if (type === 'down') { if (!ghost) onpointer('hover', p); grab = { p }; return true; }
      if (type === 'drag' && Math.hypot(p.px - grab.p.px, p.py - grab.p.py) > 8) { ghost.heading = headingOf(p.x - ghost.x, p.z - ghost.z); map.dirty = true; }
      if (type === 'up') { const { x, z, heading } = ghost; grab = null; addGate({ x, z, heading }); }
      return false;
    }
    if (type === 'down') {
      if (sel >= 0) { const [x, y] = handle(map, t.gates[sel]); if (Math.hypot(p.px - x, p.py - y) < 13) { grab = { rotate: sel }; return true; } }
      let hit = -1, best = 20;
      t.gates.forEach((g, i) => { const [x, y] = map.toScreen(g.x, g.z), d = Math.hypot(p.px - x, p.py - y); if (d < best) { best = d; hit = i; } });
      if (hit !== sel) { sel = hit; render(); }
      if (hit >= 0) { grab = { move: hit, dx: t.gates[hit].x - p.x, dz: t.gates[hit].z - p.z, id: Math.random() }; return true; }
      return false;
    }
    if (type === 'drag' && grab) {
      if (grab.rotate != null) change(t => { const g = t.gates[grab.rotate]; g.heading = headingOf(p.x - g.x, p.z - g.z); }, { merge: 'rotate' + grab.rotate });
      else change(t => { const g = t.gates[grab.move]; g.x = p.x + grab.dx; g.z = p.z + grab.dz; g.hasHeight = false; }, { merge: grab.id });
    }
    if (type === 'up') { grab = null; Draft.merge = null; }
    return false;
  }

  const hints = { points: 'Отмечайте точки щелчками, путь между ними найдётся по дорогам. Точку можно перетащить, правая кнопка убирает её.', select: '', gate: 'Щёлкните по дороге, чтобы поставить линию. Потяните, чтобы задать направление.', path: 'Отмечайте маршрут щелчками по ходу движения. Двойной щелчок или Enter завершает рисование.' };
  function setMode(m) { mode = m; drawing = m === 'path'; ghost = null; render(); }
  async function leave() {
    if (!Draft.dirty) return true;
    return await ask({ title: 'Закрыть без сохранения?', text: `Изменения трассы «${Draft.track.name}» пропадут.`, ok: 'Не сохранять', danger: true });
  }
  async function open(t) {
    if (Draft.track && t && Draft.track.id === t.id && t.id) return;
    if (!await leave()) return;
    load(t); map.fitted = false; map.fit();
  }
  function load(t) { Draft.track = t ? JSON.parse(JSON.stringify(t)) : null; Draft.dirty = !!t && !t.id; Draft.undo = []; Draft.redo = []; Draft.merge = null; sel = -1; asked++; pts = null; gaps = []; setMode('select'); }
  const save = act(async () => {
    const t = Draft.track;
    if (!t.name.trim()) throw new Error('Введите название трассы');
    const old = trackById(t.id), runs = old ? S.runs.filter(r => r.trackId === t.id && r.trackRevision === old.revision).length : 0;
    const res = await rpc('tracks.save', { track: t });
    S.tracks = res.tracks;
    load(trackById(res.id));
    if (!S.selectedTrack) await selectTrack(res.id);
    updateTop();
    const now = trackById(res.id);
    toast(runs && old.revision !== now.revision ? 'Трасса сохранена. Линии изменились, поэтому рекорды начнутся заново' : 'Трасса сохранена');
  });
  const remove = act(async () => {
    const t = Draft.track;
    if (!await ask({ title: `Удалить трассу «${t.name}»?`, text: 'Записи заездов останутся в архиве.', ok: 'Удалить', danger: true })) return;
    if (t.id) { S.tracks = (await rpc('tracks.delete', { id: t.id })).tracks; if (S.selectedTrack === t.id) S.selectedTrack = ''; }
    load(S.tracks[0] || null); updateTop();
  });
  const toggleRecord = act(async () => {
    if (S.live && S.live.recording) {
      const p = await rpc('record.stop');
      if (p.length < 5) { toast('Маршрут слишком короткий, запись отброшена'); return; }
      let path = simplify(p, 1.2);
      const [a, b] = [path[0], path[path.length - 1]], closes = pathLength(path) > 300 && Math.hypot(a[0] - b[0], a[1] - b[1]) < 60;
      change(t => { t.path = path; t.points = []; if (!t.gates.length) t.circuit = closes; });
      map.fit(); toast(`Маршрут записан: ${fmtDist(pathLength(path))}`);
    } else {
      if (!S.live || S.live.connection !== 'live') throw new Error('Нет связи с игрой');
      await rpc('record.start'); toast('Запись идёт. Проедьте трассу и нажмите «Закончить запись»');
    }
    render();
  });
  const here = act(() => {
    const c = S.live && S.live.car;
    if (!c) throw new Error('Нет связи с игрой');
    addGate({ x: c.x, y: c.y, z: c.z, heading: c.h, hasHeight: true });
  });
  const split = act(async () => {
    const t = Draft.track;
    if (t.path.length < 2) throw new Error('Сначала запишите или нарисуйте маршрут');
    const n = Number(await ask({ title: 'На сколько секторов разделить маршрут?', text: t.gates.length ? 'Текущие линии будут заменены.' : '', ok: 'Разделить', input: '4' }));
    if (!n) return;
    if (!(n >= 1 && n <= 50 && Number.isInteger(n))) throw new Error('Введите целое число от 1 до 50');
    change(t => {
      const path = t.circuit ? [...t.path, t.path[0]] : t.path, len = pathLength(path), out = [];
      // On a sprint keep the lines a little inside the route, so they are crossed for sure.
      const from = t.circuit ? 0 : Math.min(15, len * .05), span = len - from * 2;
      for (let i = 0; i < (t.circuit ? n : n + 1); i++) {
        let left = from + span * i / n, k = 0;
        for (; k + 2 < path.length; k++) { const d = Math.hypot(path[k + 1][0] - path[k][0], path[k + 1][1] - path[k][1]); if (left <= d) break; left -= d; }
        const [ax, az] = path[k], dx = path[k + 1][0] - ax, dz = path[k + 1][1] - az, d = Math.hypot(dx, dz) || 1, f = clamp(left / d, 0, 1);
        out.push({ id: uid(), name: '', x: ax + dx * f, y: 0, z: az + dz * f, heading: headingOf(dx, dz), width: t.gates.length ? t.gates[0].width : 14, hasHeight: false });
      }
      t.gates = out; sel = -1;
    });
  });
  // The same road driven the other way. The start line of a circuit stays first.
  const reverse = () => change(t => {
    t.path.reverse(); t.gates.reverse(); (t.points || []).reverse();
    if (t.circuit) t.gates.unshift(t.gates.pop());
    for (const g of t.gates) g.heading = (g.heading + .5) % 1;
    sel = -1;
  });
  const exportTrack = act(async () => { if (await rpc('file.save', { name: Draft.track.name.replace(/[\\/:*?"<>|]/g, '_') + '.pitwall.json', text: JSON.stringify(Draft.track, null, 1) })) toast('Трасса сохранена в файл'); });
  const importTrack = act(async () => {
    const text = await rpc('file.open');
    if (!text) return;
    let t; try { t = JSON.parse(text); } catch { t = null; }
    if (!t || !Array.isArray(t.gates) || !Array.isArray(t.path)) throw new Error('Это не файл трассы PitWall');
    if (!await leave()) return;
    load({ ...newTrack(), ...t, id: '' }); map.fit();
  });

  let barKey = '';
  function renderBar(live) {
    const rec = S.live && S.live.recording, connected = S.live && S.live.connection === 'live';
    const key = [mode, rec, connected, !!Draft.track, Draft.undo.length > 0, Draft.redo.length > 0].join();
    setText(hint, rec ? `Идёт запись маршрута, точек: ${S.live.recordedPoints}` : Draft.track ? (mode === 'points' && ferry ? 'Часть маршрута идёт на пароме или поезде. Для заезда добавьте точки так, чтобы он остался на дорогах.' : mode === 'points' && gaps.length ? 'Жёлтым отмечены участки без известной дороги: там маршрут идёт напрямую.' : hints[mode]) : '');
    if (live && key === barKey) return;
    barKey = key;
    fill(bar, Draft.track && [
      h('button', { 'aria-pressed': String(mode === 'select'), onclick: () => setMode('select') }, 'Выбор'),
      h('button', { 'aria-pressed': String(mode === 'gate'), onclick: () => setMode('gate') }, 'Поставить линию'),
      h('button', { 'aria-pressed': String(mode === 'path'), title: 'Нарисовать маршрут', onclick: () => setMode('path') }, 'Нарисовать'),
      h('button', { 'aria-pressed': String(mode === 'points'), title: 'Найти путь по дорогам', onclick: () => setMode('points') }, 'По точкам'),
      h('button', { class: rec ? 'primary' : '', disabled: !connected && !rec, onclick: toggleRecord }, rec ? 'Закончить запись' : 'Записать проезд'),
      h('button', { disabled: !connected, onclick: here }, 'Линия у машины'),
      h('button', { onclick: () => step(Draft.undo, Draft.redo), disabled: !Draft.undo.length, title: 'Отменить (Ctrl+Z)', 'aria-label': 'Отменить', class: 'icon' }, '↶'),
      h('button', { onclick: () => step(Draft.redo, Draft.undo), disabled: !Draft.redo.length, title: 'Вернуть (Ctrl+Y)', 'aria-label': 'Вернуть', class: 'icon' }, '↷')]);
  }
  function renderInspector() {
    const t = Draft.track;
    if (!t) {
      fill(inspector, h('h2', {}, 'Трассы пока нет'), h('p.dim', {}, 'Создайте трассу, затем проедьте её в игре с записью или нарисуйте маршрут на карте.'), h('div', {}, h('button.primary', { onclick: () => open(newTrack()) }, 'Создать трассу')));
      fill(foot); return;
    }
    const field = (label, input) => h('label.field', {}, label, input);
    const g = t.gates[sel];
    const n = t.gates.length;
    fill(inspector,
      field('Название', h('input', { value: t.name, maxlength: 80, oninput: e => change(t => { t.name = e.target.value; }, { merge: 'name' }) })),
      h('div.row.trackrow', {}, field('Тип', h('select', { onchange: e => { change(t => { t.circuit = e.target.value === '1'; }); if ((t.points || []).length > 1) findWay(t.points); } }, h('option', { value: '1', selected: t.circuit }, 'Кольцо'), h('option', { value: '0', selected: !t.circuit }, 'Из А в Б (ралли)'))),
        field('Старт', h('select', { onchange: e => change(t => { t.standingStart = e.target.value === '1'; }) }, h('option', { value: '1', selected: t.standingStart }, 'С места'), h('option', { value: '0', selected: !t.standingStart }, 'С хода'))),
        t.circuit && field('Кругов', h('input', { type: 'number', min: 0, max: 999, value: t.laps, title: '0 — без ограничения', onchange: e => change(t => { t.laps = clamp(Math.round(+e.target.value || 0), 0, 999); }) }))),
      mode === 'points' && field('Путь между точками', WayPick(() => { if ((Draft.track.points || []).length > 1) return findWay(Draft.track.points); })),
      t.circuit && t.laps === 0 && h('p.dim', {}, '0 кругов: заезд идёт, пока инженер его не остановит.'),
      t.standingStart && h('div.stack', { style: 'gap:8px' }, h('h3', {}, 'Стартовая решётка'), (() => {
        const q = gridOf(t), num = (name, key, min, max, step, hint) => field(name, h('input', { type: 'number', min, max, step, title: hint, value: q[key], onchange: e => change(t => { const v = clamp(+e.target.value || GRID[key], min, max); t.grid = { ...gridOf(t), [key]: key === 'slots' ? Math.round(v) : v }; if (t.grid.first < t.grid.tolerance + .1) t.grid.first = +(t.grid.tolerance + .1).toFixed(1); }) }));
        return [h('div.row', {}, num('Мест', 'slots', 1, 20, 1, 'Для одиночных заездов достаточно одного, по центру дороги'), num('До линии, м', 'first', .4, 40, .5, 'От линии старта до середины машины на первом месте'), num('Точность ±, м', 'tolerance', .3, 4, .1, 'Насколько машина может отстоять от места')),
          q.slots > 1 && h('div.row', {}, num('Шаг, м', 'spacing', 4, 30, .5, 'Расстояние вдоль дороги между соседними местами'), field('Первое место', h('select', { onchange: e => change(t => { t.grid = { ...gridOf(t), poleRight: e.target.value === '1' }; }) }, h('option', { value: '0', selected: !q.poleRight }, 'Слева'), h('option', { value: '1', selected: q.poleRight }, 'Справа'))))];
      })()),
      h('div.dim', {}, t.path.length > 1 ? 'Длина маршрута ' + fmtDist(pathLength(t.path)) : 'Маршрут не задан. Он не обязателен, но помогает расставить линии.'),
      h('div.row.wrap', {}, h('button', { onclick: split }, 'Разделить на секторы'), n > 0 && h('button', { title: 'Те же линии в обратном направлении', onclick: reverse }, 'Развернуть трассу'), t.path.length > 0 && h('button.quiet', { onclick: () => { asked++; pts = null; gaps = []; change(t => { t.path = []; t.points = []; }); } }, 'Стереть маршрут')),
      h('h3', {}, 'Линии по порядку проезда'),
      n ? h('div.gates', {}, t.gates.map((q, i) => h('div.gate', { class: i === sel ? 'sel' : '', onclick: () => { sel = i; render(); } },
        h('span.n', {}, String(i + 1)), h('span.grow.ell', {}, gateLabel(q, i, t.circuit, n)),
        h('button.quiet.icon', { 'aria-label': 'Выше', disabled: i === 0, onclick: e => { e.stopPropagation(); change(t => { t.gates.splice(i - 1, 0, t.gates.splice(i, 1)[0]); sel = i - 1; }); } }, '↑'),
        h('button.quiet.icon', { 'aria-label': 'Ниже', disabled: i === n - 1, onclick: e => { e.stopPropagation(); change(t => { t.gates.splice(i + 1, 0, t.gates.splice(i, 1)[0]); sel = i + 1; }); } }, '↓')))) : h('p.dim', {}, 'Линий ещё нет. Первая станет стартом.'),
      g && h('div.stack', {}, h('h3', {}, gateLabel(g, sel, t.circuit, n)),
        field('Имя линии', h('input', { value: g.name, maxlength: 40, placeholder: gateLabel({}, sel, t.circuit, n), oninput: e => change(t => { t.gates[sel].name = e.target.value; }, { merge: 'gate' + g.id }) })),
        h('div.row', {}, field('Ширина, м', h('input', { type: 'number', min: 3, max: 200, value: Math.round(g.width * 10) / 10, onchange: e => change(t => { t.gates[sel].width = clamp(+e.target.value || 14, 3, 200); }) })),
          field('Курс, °', h('input', { type: 'number', value: Math.round((1 - g.heading) % 1 * 360), title: '0 — север, 90 — восток', onchange: e => change(t => { const v = 1 - (+e.target.value || 0) / 360; t.gates[sel].heading = v - Math.floor(v); }) }))),
        h('div.row', {}, h('button', { onclick: () => change(t => { const q = t.gates[sel]; q.heading = (q.heading + .5) % 1; }) }, 'Развернуть'), h('button.danger', { onclick: dropGate }, 'Удалить линию'))),
      field('Заметки', h('textarea', { value: t.notes, oninput: e => change(t => { t.notes = e.target.value; }, { merge: 'notes' }) })));
    renderFoot();
  }
  function renderFoot() {
    fill(foot, h('button.primary', { disabled: !Draft.dirty, onclick: save }, 'Сохранить'), h('button', { onclick: exportTrack }, 'В файл'), h('span.grow'), h('button.danger', { onclick: remove }, 'Удалить'));
  }
  const dropGate = () => { if (sel >= 0) { change(t => { t.gates.splice(sel, 1); }); sel = -1; render(); } };
  function render(typing) {
    renderBar(); map.dirty = true;
    // While typing keep the focused input alive.
    if (typeof typing === 'string' && !typing.startsWith('rotate')) renderFoot(); else renderInspector();
    fill(list, S.tracks.map(t => h('button.item', { 'aria-current': String(!!Draft.track && Draft.track.id === t.id), onclick: () => open(t) }, h('div', {}, t.name),
      h('div.dim', {}, (t.circuit ? 'Кольцо' : 'Из А в Б') + ', ' + plural(t.gates.length, 'линия', 'линии', 'линий')), t.problem && h('div.yellow', {}, t.problem))),
      Draft.track && !Draft.track.id && h('button.item', { 'aria-current': 'true' }, Draft.track.name, h('div.dim', {}, 'Не сохранена')));
  }
  const keys = e => {
    if ($('#dialog').open || !Draft.track) return;
    const typing = /INPUT|TEXTAREA|SELECT/.test(document.activeElement.tagName);
    if (e.ctrlKey && e.code === 'KeyS') { e.preventDefault(); if (Draft.dirty) save(); }
    else if (typing) return;
    else if (e.ctrlKey && e.code === 'KeyZ') step(Draft.undo, Draft.redo);
    else if (e.ctrlKey && e.code === 'KeyY') step(Draft.redo, Draft.undo);
    else if (e.key === 'Delete') dropGate();
    else if (e.key === 'Escape' || e.key === 'Enter' && (mode === 'path' || mode === 'points')) setMode('select');
  };
  document.addEventListener('keydown', keys);
  const el = h('div.tracks', {}, h('aside.panel', {}, h('div.pad.row.wrap', { style: 'border-bottom:1px solid var(--line)' }, h('button.primary', { onclick: () => open(newTrack()) }, 'Новая'), h('button', { onclick: importTrack }, 'Из файла')), list), map.el, h('aside.panel', {}, inspector, foot));
  if (!Draft.track && S.tracks.length) load(trackById(S.selectedTrack) || S.tracks[0]); else render();
  return { el, map, live() { renderBar(true); map.dirty = true; if (!map.fitted) map.fit(); }, refresh() { const now = Draft.track && trackById(Draft.track.id); if (now && !Draft.dirty && now.updatedAt !== Draft.track.updatedAt) load(now); else render(); }, destroy() { gone = true; document.removeEventListener('keydown', keys); map.destroy(); }, api: { findWay, addPoint, setMode, addGate, save, open, change, onpointer, step, sel: () => sel } };
}
