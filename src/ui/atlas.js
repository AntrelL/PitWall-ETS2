// ---- full map: search, markers, distances, sending the driver to a point ----------------------------
function AtlasView() {
  let sel = null, ruler = null, query = '';            // sel: {kind, name, x, z, id?, country?}
  const cursor = h('div.maphint.num'), bar = h('div.mapbar'), info = h('div.pad.stack.placeinfo'), results = h('div.list.grow.scroll');
  const near = (p, x, z, r) => { const [a, b] = map.toScreen(x, z); return Math.hypot(a - p.px, b - p.py) < r; };
  const car = () => S.live && S.live.car;
  const search = h('input', { type: 'search', placeholder: 'Город, метка или трасса', 'aria-label': 'Поиск на карте', oninput: () => { query = search.value.trim().toLowerCase(); list(); } });

  const map = new MapView({
    draw(m) {
      const l = S.live;
      for (const t of S.tracks) {
        const on = t.id === S.selectedTrack;
        if (m.scale > .05) { m.track(closedPath(t), on ? sectorTint(t, l) : null); if (m.scale > .15) t.gates.forEach((g, i) => m.gate(g, { start: i === 0, label: gateLabel(g, i, t.circuit, t.gates.length) })); }
        else if (t.gates.length) m.pin(t.gates[0].x, t.gates[0].z, t.name, on ? '#5fb3ff' : '#8fa0b2');
      }
      for (const q of S.markers) m.pin(q.x, q.z, q.name, '#ffcf40');
      if (sel && sel.kind !== 'marker') { const [x, y] = m.toScreen(sel.x, sel.z); m.g.strokeStyle = '#eef1f4'; m.g.lineWidth = 2; m.g.beginPath(); m.g.arc(x, y, 10, 0, 7); m.g.stroke(); }
      if (l && l.target) { if (l.car) m.line([[l.car.x, l.car.z], [l.target.x, l.target.z]], '#5fb3ff', 2, [7, 7]); m.pin(l.target.x, l.target.z, l.target.name, '#5fb3ff', true); }
      if (ruler) { m.line(ruler, '#eef1f4', 2, [2, 6]); for (const [x, z] of ruler) { const [a, b] = m.toScreen(x, z); m.g.fillStyle = '#eef1f4'; m.g.beginPath(); m.g.arc(a, b, 4, 0, 7); m.g.fill(); } }
      if (l && l.car) m.car(l.car, l.connection === 'live' ? '#5fb3ff' : '#77828f', true);
    },
    onpointer(type, p) {
      if (type === 'hover') { setText(cursor, `x ${Math.round(p.x)}   z ${Math.round(p.z)}`); return false; }
      if (type === 'context') { addMarker(p.x, p.z); return false; }
      if (type !== 'click') return false;
      if (ruler) { ruler.push([p.x, p.z]); map.dirty = true; showInfo(); return false; }
      const mark = S.markers.find(q => near(p, q.x, q.z, 20) || near({ px: p.px, py: p.py + 14 }, q.x, q.z, 14)), city = !mark && (map.shown || []).find(c => near(p, c[2], c[3], 14));
      select(mark ? { kind: 'marker', ...mark } : city ? cityPlace(city) : { kind: 'point', name: 'Точка на карте', x: p.x, z: p.z });
      return false;
    }
  });
  const cityPlace = c => ({ kind: 'city', name: c[0], country: COUNTRY_NAMES[c[1]], x: c[2], z: c[3], mod: !c[4] });
  map.content = () => car() ? null : EUROPE;
  map.el.append(bar, cursor);

  const saveMarkers = act(async m => { S.markers = m; list(); showInfo(); map.dirty = true; await rpc('markers.save', { markers: m }); });
  const addMarker = act(async (x, z, name = '') => {
    name = await ask({ title: 'Новая метка', ok: 'Поставить', input: name });
    if (!name) return;
    const q = { id: uid(), name: name.slice(0, 60), x, z };
    await saveMarkers([...S.markers, q]); select({ kind: 'marker', ...q });
  });
  const guide = act(async q => { await rpc('pit.target', q ? { x: q.x, z: q.z, name: q.name } : {}); toast(q ? 'Веду гонщика: ' + q.name + (S.hud ? '' : '. Чтобы он видел стрелку, включите HUD в разделе «Инженер»') : 'Ведение выключено'); });
  function select(q, fly) { sel = q; showInfo(); if (q && fly) map.flyTo(q.x, q.z, q.kind === 'city' ? .06 : Math.max(map.scale, .3)); map.dirty = true; }

  let infoKey = '';
  function showInfo(live) {
    const l = S.live, target = l && l.target, c = car(), q = sel;
    const dist = q && c ? fmtDist(Math.hypot(q.x - c.x, q.z - c.z)) : '';
    const key = JSON.stringify([q, target, ruler, dist]);
    if (live && key === infoKey) return;
    infoKey = key;
    fill(info,
      target && h('div.guiding', {}, h('div.grow', {}, h('div.dim', {}, 'Гонщик едет к точке'), h('b', {}, target.name)), h('button', { onclick: () => guide(null) }, 'Отменить')),
      ruler ? [h('h3', {}, 'Линейка'), h('div.num.dist', {}, fmtDist(pathLength(ruler))), h('p.dim', {}, 'Щёлкайте по карте, чтобы продолжить линию. Это расстояние по прямой между точками.'), h('div.row', {}, h('button', { disabled: !ruler.length, onclick: () => { ruler.pop(); map.dirty = true; showInfo(); } }, 'Убрать точку'), h('button', { onclick: () => setRuler(false) }, 'Готово'))]
      : q ? [h('div', {}, h('h2', {}, q.name), h('div.dim', {}, [q.country, q.mod && 'из ProMods или нового DLC'].filter(Boolean).join(', ') || `x ${Math.round(q.x)}, z ${Math.round(q.z)}`)),
        dist && h('div.dim', {}, 'От машины по прямой ', h('b.num', { style: 'color:var(--ink)' }, dist)),
        h('div.row.wrap', {}, h('button.primary', { disabled: !c, onclick: () => guide(q) }, 'Вести гонщика'), q.kind === 'marker'
          ? [h('button', { onclick: act(async () => { const name = await ask({ title: 'Название метки', ok: 'Сохранить', input: q.name }); if (name) { await saveMarkers(S.markers.map(m => m.id === q.id ? { ...m, name } : m)); select({ ...q, name }); } }) }, 'Переименовать'), h('button.danger', { onclick: () => { const old = S.markers; sel = null; saveMarkers(old.filter(m => m.id !== q.id)); toast('Метка удалена', { action: 'Вернуть', onaction: () => saveMarkers(old) }); } }, 'Удалить')]
          : h('button', { onclick: () => addMarker(q.x, q.z, q.kind === 'city' ? q.name : '') }, 'Поставить метку'))]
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
    const marks = S.markers.filter(q => hit(q.name)).map(q => item({ kind: 'marker', ...q }, 'Метка'));
    const tracks = S.tracks.filter(t => t.gates.length && hit(t.name)).map(t => item({ kind: 'track', name: t.name, x: t.gates[0].x, z: t.gates[0].z }, 'Трасса'));
    const cities = CITIES.filter(c => hit(c[0]) || hit(COUNTRY_NAMES[c[1]])).sort((a, b) => a[0].localeCompare(b[0])).map(c => item(cityPlace(c), COUNTRY_NAMES[c[1]]));
    const all = [...marks, ...tracks, ...cities];
    fill(results, all.length ? all : h('p.dim.pad', {}, 'Ничего не нашлось.'));
  }
  const layer = (k, n) => h('label.check', {}, h('input', { type: 'checkbox', checked: MapLayers[k], onchange: e => { setLayer(k, e.target.checked); map.dirty = true; } }), n);
  const keys = e => {
    if ($('#dialog').open || /INPUT|TEXTAREA|SELECT/.test(document.activeElement.tagName)) return;
    const step = 120 / map.scale, move = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[e.key];
    if (move) { e.preventDefault(); map.setFollow(false); map.anim = null; map.cx += move[0]; map.cz += move[1]; map.dirty = true; }
    else if (e.key === '+' || e.key === '=') map.zoom(1.5); else if (e.key === '-') map.zoom(1 / 1.5);
    else if (e.key === 'Escape') { if (ruler) setRuler(false); else select(null); }
  };
  document.addEventListener('keydown', keys);
  tools(); list(); showInfo();
  const el = h('div.atlas', {}, h('aside.panel', {}, h('div.pad', { style: 'border-bottom:1px solid var(--line)' }, search), results, info,
    h('div.pad.layers', {}, layer('land', 'Берега и границы (реальные, приблизительно)'), layer('cities', 'Города из игры'), layer('modCities', 'Города ProMods и новых DLC'), layer('roads', 'Проеханные дороги'))), map.el);
  return { el, map, live() { map.dirty = true; showInfo(true); if (!map.fitted) map.fit(car() ? [[car().x - 9000, car().z - 6000], [car().x + 9000, car().z + 6000]] : EUROPE); }, refresh() { list(); showInfo(); map.dirty = true; }, trackChanged() { map.dirty = true; },
    destroy() { document.removeEventListener('keydown', keys); map.destroy(); }, api: { select, setRuler, saveMarkers, guide, cityPlace, sel: () => sel } };
}
