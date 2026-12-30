// ---- full map: search, markers, distances, sending the driver to a point ----------------------------
function AtlasView() {
  let sel = null, ruler = null, query = '';            // sel: {kind, name, x, z, id?, country?}
  let moving = null;
  const cursorAt = h('div'), carAt = h('div'), cursor = h('div.maphint.num', {}, cursorAt, carAt), bar = h('div.mapbar'), info = h('div.pad.stack.placeinfo'), results = h('div.list.grow.scroll');
  const near = (p, x, z, r) => { const [a, b] = map.toScreen(x, z); return Math.hypot(a - p.px, b - p.py) < r; };
  const car = () => S.live && S.live.car;
  const search = h('input', { type: 'search', placeholder: 'Город, метка или трасса', 'aria-label': 'Поиск на карте', oninput: () => { query = search.value.trim().toLowerCase(); list(); } });

  const map = new MapView({
    layers: ['trail'],
    draw(m) {
      const l = S.live;
      if (MapLayers.tracks || MapLayers.gates) for (const t of S.tracks) {
        const on = t.id === S.selectedTrack;
        if (m.scale > .05) { if (MapLayers.tracks) m.track(closedPath(t), on ? sectorTint(t, l) : null); if (m.scale > .15 && MapLayers.gates) t.gates.forEach((g, i) => m.gate(g, { start: i === 0 && t, label: MapLayers.gateNames && gateLabel(g, i, t.circuit, t.gates.length) })); }
        else if (t.gates.length && MapLayers.tracks) m.pin(t.gates[0].x, t.gates[0].z, t.name, on ? '#5fb3ff' : '#8fa0b2');
      }
      m.marks();
      if (sel && (sel.kind !== 'marker' || !MapLayers[markLayer(sel.type)])) { const [x, y] = m.toScreen(sel.x, sel.z); m.g.strokeStyle = '#eef1f4'; m.g.lineWidth = 2; m.g.beginPath(); m.g.arc(x, y, 10, 0, 7); m.g.stroke(); }
      if (l && l.target) { m.guide(l.target); m.pin(l.target.x, l.target.z, l.target.name, '#5fb3ff', true); }
      if (ruler) { m.line(ruler, '#eef1f4', 2, [2, 6]); for (const [x, z] of ruler) { const [a, b] = m.toScreen(x, z); m.g.fillStyle = '#eef1f4'; m.g.beginPath(); m.g.arc(a, b, 4, 0, 7); m.g.fill(); } }
      m.drivers();
    },
    onpointer(type, p) {
      // A selected marker can be dragged. Selecting comes first, so moving the map does not take a marker along.
      if (type === 'down') {
        const m = !ruler && sel && sel.kind === 'marker' && markAt(p); if (!m || m.id !== sel.id) return false;
        moving = { id: m.id, px: p.px, py: p.py, dx: m.x - p.x, dz: m.z - p.z, old: S.markers }; return true;
      }
      if (moving && type === 'drag') {
        if (!moving.on && Math.hypot(p.px - moving.px, p.py - moving.py) < 5) return true;
        moving.on = true; S.markers = S.markers.map(m => m.id === moving.id ? { ...m, x: p.x + moving.dx, z: p.z + moving.dz } : m); map.dirty = true; return true;
      }
      if (moving && type === 'up') {
        const { on, old, id } = moving; moving = null; if (!on) return true;
        saveMarkers(S.markers); select(markPlace(S.markers.find(m => m.id === id)));
        toast('Метка перенесена', { action: 'Вернуть', onaction: () => { sel = null; saveMarkers(old); } }); return true;
      }
      if (type === 'hover') { setText(cursorAt, `Курсор   x ${Math.round(p.x)}   z ${Math.round(p.z)}`); return false; }
      if (type === 'context') { addMarker(p.x, p.z); return false; }
      if (type !== 'click') return false;
      if (ruler) { ruler.push([p.x, p.z]); map.dirty = true; showInfo(); return false; }
      const mark = markAt(p), city = !mark && (map.shown || []).find(c => near(p, c[2], c[3], 14));
      select(mark ? markPlace(mark) : city ? cityPlace(city) : { kind: 'point', name: 'Точка на карте', x: p.x, z: p.z });
      return false;
    }
  });
  const markAt = p => S.markers.find(q => markShown(q) && (near(p, q.x, q.z, 20) || near({ px: p.px, py: p.py + 14 }, q.x, q.z, 14)));
  const markPlace = q => ({ ...q, kind: 'marker', type: q.kind || '' });
  const cityPlace = c => ({ kind: 'city', name: c[0], country: COUNTRY_NAMES[c[1]], x: c[2], z: c[3], mod: !c[4] });
  map.coords = map.compass = true;
  map.content = () => car() ? null : EUROPE;
  map.el.append(bar, cursor);

  const saveMarkers = act(async m => { S.markers = m; list(); showInfo(); map.dirty = true; await rpc('markers.save', { markers: m }); });
  const addMarker = act(async (x, z, name = '') => {
    name = await ask({ title: 'Новая метка', ok: 'Поставить', input: name });
    if (!name) return;
    const q = { id: uid(), name: name.slice(0, 60), x, z };
    if (!MapLayers.plain) setLayer('plain', true);       // a new marker must not be invisible
    await saveMarkers([...S.markers, q]); select(markPlace(q));
  });
  const guide = act(async q => { await rpc('pit.target', q ? { x: q.x, z: q.z, name: q.name, fast: wayFast() } : {}); toast(q ? 'Пилот направлен к точке: ' + q.name + (S.hud || !S.hudAvailable ? '' : '. Чтобы стрелка была видна, включите HUD в разделе «Инженер»') : 'Наведение выключено'); });
  function select(q, fly) { sel = q; showInfo(); if (q && fly) map.flyTo(q.x, q.z, q.kind === 'city' ? .06 : Math.max(map.scale, .3)); map.dirty = true; }

  let infoKey = '';
  function showInfo(live) {
    const l = S.live, target = l && l.target, c = car(), q = sel;
    const dist = q && c ? fmtDist(Math.hypot(q.x - c.x, q.z - c.z)) : '';
    const key = JSON.stringify([q, target && { ...target, left: target.left && fmtDist(target.left) }, ruler, dist]);
    if (live && key === infoKey) return;
    infoKey = key;
    fill(info,
      target && h('div.guiding', {}, h('div.grow', {}, h('div.dim', {}, 'Пилот едет к точке'), h('b', {}, target.name), target.left && h('div.num', {}, `По дороге ${fmtDist(target.left)}${target.ferry ? ', есть паром' : ''}`)), h('button', { onclick: () => guide(null) }, 'Отменить')),
      ruler ? [h('h3', {}, 'Линейка'), h('div.num.dist', {}, fmtDist(pathLength(ruler))), h('p.dim', {}, 'Щёлкайте по карте, чтобы добавить точки. Расстояние считается по прямой.'), h('div.row', {}, h('button', { disabled: !ruler.length, onclick: () => { ruler.pop(); map.dirty = true; showInfo(); } }, 'Убрать точку'), h('button', { onclick: () => setRuler(false) }, 'Готово'))]
      : q ? [h('div', {}, h('h2', {}, q.name), h('div.dim', {}, [q.country, q.mod && 'из ProMods или нового DLC'].filter(Boolean).join(', ') || `x ${Math.round(q.x)}, z ${Math.round(q.z)}`)),
        q.kind === 'track' && trackById(q.id) && (() => { const t = trackById(q.id), best = runById(t.bestRun); return h('div.kv', { style: 'grid-template-columns:auto 1fr' }, t.path.length > 1 && [h('span', {}, 'Длина'), h('b', {}, fmtDist(pathLength(closedPath(t))))], h('span', {}, 'Тип'), h('b', {}, t.circuit ? 'Кольцо' : 'Из А в Б'), h('span', {}, 'Линий'), h('b', {}, String(t.gates.length)), h('span', {}, 'Рекорд'), h('b', {}, best ? fmtTime(best.total) : '—')); })(),
        q.kind === 'marker' && h('div.dim', {}, 'Метку можно перетащить мышью.'),
        dist && h('div.dim', {}, 'От машины по прямой ', h('b.num', { style: 'color:var(--ink)' }, dist)),
        h('div.row.wrap', {}, h('button.primary', { disabled: !c, onclick: () => guide(q) }, 'Направить пилота'), WayPick(() => { const t = S.live && S.live.target; if (t) return guide(t); }), q.kind === 'marker'
          ? [h('button', { onclick: act(async () => { const name = await ask({ title: 'Название метки', ok: 'Сохранить', input: q.name }); if (name) { await saveMarkers(S.markers.map(m => m.id === q.id ? { ...m, name } : m)); select({ ...q, name }); } }) }, 'Переименовать'), h('select', { style: 'width:auto', 'aria-label': 'Тип метки', onchange: act(async e => { const type = e.target.value; if (!MapLayers[markLayer(type)]) setLayer(markLayer(type), true); await saveMarkers(S.markers.map(m => m.id === q.id ? { ...m, kind: type } : m)); select({ ...q, type }); }) }, Object.entries(MarkerKinds).map(([k, [n]]) => h('option', { value: k, selected: k === (q.type || '') }, n))), h('button.danger', { onclick: () => { const old = S.markers; sel = null; saveMarkers(old.filter(m => m.id !== q.id)); toast('Метка удалена', { action: 'Вернуть', onaction: () => saveMarkers(old) }); } }, 'Удалить')]
          : null, h('button', { title: 'Их можно вставить в поиск', onclick: act(async () => { await navigator.clipboard.writeText(`${Math.round(q.x)}; ${Math.round(q.z)}`); toast('Координаты скопированы'); }) }, 'Скопировать координаты'), q.kind !== 'marker' && h('button', { onclick: () => addMarker(q.x, q.z, q.kind === 'city' ? q.name : '') }, 'Поставить метку'))]
      : h('p.dim', {}, 'Щёлкните по карте или найдите место. Правая кнопка мыши сразу ставит метку.'));
  }
  function setRuler(on) { ruler = on ? [] : null; sel = null; tools(); showInfo(); map.dirty = true; }
  function tools() {
    const view = (n, f) => h('button', { onclick: f }, n);
    fill(bar, view('Европа', () => map.glide(() => map.fit(EUROPE))), view('Трасса', () => { const t = trackById(S.selectedTrack); if (t) map.glide(() => map.fit([...t.path, ...t.gates.map(g => [g.x, g.z])])); else toast('Трасса не выбрана'); }),
      view('Проеханное', () => S.roads.box ? map.glide(() => map.fit([S.roads.box.slice(0, 2), S.roads.box.slice(2)])) : toast('Дорог пока нет: они появляются по мере езды')),
      h('button', { 'aria-pressed': String(!!ruler), onclick: () => setRuler(!ruler) }, 'Линейка'));
  }
  function list() {
    const hit = s => s.toLowerCase().includes(query), item = (q, note) => h('button.item', { onclick: () => select(q, true) }, h('div', {}, q.name), h('div.dim', {}, note));
    const marks = S.markers.filter(q => hit(q.name)).map(q => item(markPlace(q), (MarkerKinds[q.kind] || MarkerKinds[''])[0]));
    const tracks = S.tracks.filter(t => t.gates.length && hit(t.name)).map(t => item({ kind: 'track', id: t.id, name: t.name, x: t.gates[0].x, z: t.gates[0].z }, 'Трасса'));
    const cities = CITIES.filter(c => hit(c[0]) || hit(COUNTRY_NAMES[c[1]])).sort((a, b) => a[0].localeCompare(b[0])).map(c => item(cityPlace(c), COUNTRY_NAMES[c[1]]));
    const xz = /^\s*x?\s*([-−]?\d+(?:\.\d+)?)\s*[;,\s]\s*z?\s*([-−]?\d+(?:\.\d+)?)\s*$/i.exec(query), num = s => +s.replace('−', '-');
    if (xz) marks.unshift(item({ kind: 'point', name: 'Точка на карте', x: num(xz[1]), z: num(xz[2]) }, `x ${num(xz[1])}, z ${num(xz[2])}`));
    const all = [...marks, ...tracks, ...cities];
    fill(results, all.length ? all : h('p.dim.pad', {}, 'Ничего не найдено.'));
  }
  const crew = h('div.pad.layers.crew');
  function drivers() {
    const d = driverStyle(0), put = act(async v => { const self = selfPerson(); if (self) { await saveTeam({ people: peopleNow().map(p => p.id === self.id ? { ...p, ...v, name: v.name === undefined ? p.name : v.name || p.name } : p) }); drivers(); return; } const all = [...(S.ui.drivers || [])]; all[0] = { ...d, ...v }; S.ui.drivers = all; map.dirty = true; drivers(); await rpc('ui.set', { drivers: all }); });
    fill(crew, h('h3', {}, 'Пилот'), h('input', { value: d.name, maxlength: 24, placeholder: 'Имя на карте', 'aria-label': 'Имя пилота', onchange: e => put({ name: e.target.value.trim() }) }),
      h('div.swatches', { role: 'group', 'aria-label': 'Цвет пилота' }, DriverColors.map(([n, c]) => h('button', { style: 'background:' + c, title: n, 'aria-label': n, 'aria-pressed': String(c === d.color), onclick: () => put({ color: c }) }))));
  }
  const keys = e => {
    if ($('#dialog').open || /INPUT|TEXTAREA|SELECT/.test(document.activeElement.tagName)) return;
    const step = 120 / map.scale, move = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[e.key];
    if (move) { e.preventDefault(); map.setFollow(false); map.anim = null; map.cx += move[0]; map.cz += move[1]; map.dirty = true; }
    else if (e.key === '+' || e.key === '=') map.zoom(1.5); else if (e.key === '-') map.zoom(1 / 1.5);
    else if (e.key === 'Escape') { if (ruler) setRuler(false); else select(null); }
  };
  document.addEventListener('keydown', keys);
  tools(); list(); showInfo(); drivers();
  const el = h('div.atlas', {}, h('aside.panel', {}, h('div.pad', { style: 'border-bottom:1px solid var(--line)' }, search), results, info, crew), map.el);
  return { el, map, cities: list, live() { map.dirty = true; showInfo(true); const c = car(); setText(carAt, c ? `Машина   x ${Math.round(c.x)}   z ${Math.round(c.z)}   курс ${azimuth(c.h)}°` : ''); if (!map.fitted) map.fit(car() ? [[car().x - 9000, car().z - 6000], [car().x + 9000, car().z + 6000]] : EUROPE); }, refresh() { map.paintLayers(); list(); showInfo(); if (!crew.contains(document.activeElement)) drivers(); map.dirty = true; }, trackChanged() { map.dirty = true; },
    destroy() { document.removeEventListener('keydown', keys); map.destroy(); }, api: { select, setRuler, saveMarkers, guide, cityPlace, sel: () => sel } };
}
