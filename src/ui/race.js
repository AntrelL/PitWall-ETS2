// ---- live race view ---------------------------------------------------------------
function RaceView() {
  const trail = [];
  const map = new MapView({
    layers: ['grid'],
    draw(m) {
      const t = trackById(S.selectedTrack), l = S.live, race = l && l.race;
      if (t) {
        if (MapLayers.tracks) m.track(closedPath(t), sectorTint(t, l));
        if (MapLayers.gates) t.gates.forEach((g, i) => m.gate(g, { start: i === 0 && { ...t, slot: race && race.slot }, label: MapLayers.gateNames && gateLabel(g, i, t.circuit, t.gates.length), color: race && race.run && race.run.nextGate === i ? '#ffcf40' : '#eef1f4' }));
      }
      m.marks();
      if (MapLayers.trail) m.trail(trail, driverStyle(0).color, 4);
      m.drivers();
    }
  });
  map.compass = true;
  map.content = () => { const t = trackById(S.selectedTrack); return t && [...t.path, ...t.gates.map(g => [g.x, g.z])]; };

  // Time of day next to the layers button: of this computer, and in the game.
  const dayNow = h('b.num'), dayGame = h('span.num'), dayIn = h('div.ingame.hidden', {}, h('span', {}, 'в игре'), dayGame), day = h('div.daytime', { title: 'Время на этом компьютере и в игре' }, dayNow, dayIn);
  const showDay = () => { const m = S.live && S.live.state && S.live.state.gameMinutes; setText(dayNow, Panels.nowText()); dayIn.classList.toggle('hidden', m == null); if (m != null) setText(dayGame, Panels.dayTime(Math.floor(m / 60) % 24, m % 60)); };
  map.el.append(day); showDay(); const dayTimer = setInterval(showDay, 1000);
  const clock = Clock(), sectors = SectorBar(), records = Records(), table = Standings(), eventBar = EventBar(), revs = RevBar(), car = CarStatus(), lamps = LampRow(), force = ForceView(), hint = h('div.hint');
  const lights = h('div.lights.hidden', {}, [0, 1, 2, 3, 4].map(() => h('i')));
  const guide = { fn: h('span'), f: h('b.num'), sn: h('span'), s: h('b.num'), an: h('span'), a: h('b.num') }, canvas = h('canvas'), boxEl = h('div.startbox.hidden', {}, canvas, h('div.guide', {}, h('div', {}, guide.fn, guide.f), h('div', {}, guide.sn, guide.s), h('div', {}, guide.an, guide.a))), box = canvas;
  const slotPick = h('select', { style: 'width:auto', 'aria-label': 'Место на решётке', onchange: act(async () => { Object.assign(S, await rpc('race.slot', { slot: +slotPick.value })); fillReference(); }) }), slotRow = h('label.row.hidden', {}, h('span.dim', {}, 'Место на решётке'), slotPick);
  const buttons = h('div.row.wrap'), rows = h('tbody'), log = h('div.log', { 'aria-label': 'Журнал' });
  const reference = h('select', { 'aria-label': 'Сравнивать с', onchange: act(() => rpc('race.reference', { id: reference.value })) });
  const rearm = h('label.check.dim', {}, h('input', { type: 'checkbox', checked: true, onchange: act(e => rpc('race.autoRearm', { on: e.target.checked })) }), 'После финиша сразу ждать новый старт');

  const options = h('div.pad.stack', { style: 'border-top:1px solid var(--line)' }, h('label.field', {}, 'Эталон для сравнения', reference), rearm);

  const T = {}, bar = (k, color) => h('div.bar', {}, T[k] = h('i', { style: 'background:' + color }));
  const telemetry = h('div.telemetry.panel', {},
    h('div', {}, h('div.t-speed', {}, T.gear = h('div.gear', {}, 'N'), T.speed = h('div.big', {}, '0'), h('div', {}, h('div.dim', {}, 'км/ч'), T.limit = h('div.dim', {}, ''))), lamps.el),
    h('div', {}, revs.el, h('div.row.between.dim', {}, T.rpmText = h('b.num'), T.vehicle = h('span.ell')),
      h('div.pedals', {}, h('span.dim', {}, 'Газ'), bar('thr', 'var(--green)'), T.thrN = h('b.num'), h('span.dim', {}, 'Тормоз'), bar('brk', 'var(--red)'), T.brkN = h('b.num'), h('span.dim', {}, 'Сцепление'), bar('clu', 'var(--dim)'), T.cluN = h('b.num'), h('span.dim', {}, 'Руль'), h('div.bar', { style: 'position:relative' }, T.steer = h('i', { style: 'width:8px;position:absolute;left:calc(50% - 4px);transform:none' })), T.steerN = h('b.num'))),
    force.el, car.el);

  const el = h('div.race', {}, map.el, h('div.side.panel', {},
    h('div.control', {}, clock.el, sectors.el, eventBar.el, lights, hint, boxEl, h('div.row.wrap', {}, buttons, slotRow)), records.el, table.el,
    h('div.grow.scroll', {}, h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Точка'), h('th.num', {}, 'Время'), h('th.num', {}, 'Сектор'), h('th.num', {}, 'К эталону'))), rows)),
    options, log, logLine()), telemetry);

  function fillReference() {
    const t = trackById(S.selectedTrack);
    const list = t ? S.runs.filter(r => r.trackId === t.id && r.trackRevision === t.revision && r.finished).sort((a, b) => a.total - b.total) : [];
    fill(reference, h('option', { value: '' }, 'Лучший зачётный заезд'), list.slice(0, 50).map(r => h('option', { value: r.id }, fmtTime(r.total) + '  ' + fmtDate(r.startedAt))));
    reference.value = S.pinnedReference || '';
    reference.disabled = !list.length;
  }

  // The engineer reads where the car is, the driver what to do.
  const forDriver = () => S.ui && S.ui.role === 'driver';
  function stagingText(st, t) {
    if (forDriver() || !t) return st.hint;
    const tolerance = gridOf(t).tolerance;
    if (!t.standingStart) return st.along >= 0 || st.along < -400 ? 'Машина не на подъезде к старту' : Math.abs(st.headingError) > 45 ? 'Машина развёрнута против движения' : st.hint;
    if (st.distance > 60) return st.hint;
    if (st.inBox && !st.straight) return 'Машина на месте, но стоит под углом';
    if (st.along >= 0) return 'Машина заехала за линию';
    if (Math.abs(st.side) > tolerance) return st.side > 0 ? 'Машина правее места' : 'Машина левее места';
    if (st.forward > tolerance) return `До места ${st.forward.toFixed(0)} м`;
    if (st.forward < -tolerance) return `Машина проехала место на ${(-st.forward).toFixed(0)} м`;
    return st.stopped ? 'Машина на месте' : 'Машина на месте, ещё катится';
  }
  let rowsKey = '', buttonsKey = '';
  function drawRows(l) {
    const t = trackById(S.selectedTrack), race = l.race;
    const run = shownRun(l);
    const ref = race.reference && race.reference.id !== (run && run.id) ? race.reference.passes : null;
    const key = JSON.stringify([t && t.id, t && t.revision, run && run.passes.length, run && run.laps.length, run && run.nextGate, race.reference && race.reference.id, race.bestSectors, !!race.run]);
    if (key === rowsKey) return;
    rowsKey = key;
    if (!t) { fill(rows, h('tr', {}, h('td.dim', { colspan: 4, style: 'white-space:normal' }, 'Выберите трассу вверху справа или создайте её в разделе «Трассы».'))); return; }
    const planned = (g, lap) => { const q = race.reference && race.reference.passes.find(q => q.gate === g && q.lap === lap && !q.missed); return h('tr.next', {}, h('td.ell', {}, gateLabel(t.gates[g] || {}, g, t.circuit, t.gates.length)), h('td.num', {}, q ? fmtTime(q.t) : ''), h('td.num', {}, q ? q.segment.toFixed(3) : ''), h('td.num', {}, q ? 'эталон' : '')); };
    if (!run) { fill(rows, lapCells(t).map(g => planned(g, 0))); return; }
    const out = [], n = t.gates.length;
    for (const p of run.passes) {
      const r = ref && ref.find(q => q.lap === p.lap && q.gate === p.gate && !q.missed);
      const closesLap = t.circuit && p.gate === 0;
      out.push(h('tr', {}, h('td.ell', {}, gateLabel(t.gates[p.gate] || {}, p.gate, t.circuit, n)), h('td.num', {}, p.missed ? h('span.red', {}, 'пропуск') : fmtTime(p.t)),
        h('td.num.' + sectorClass(p, n, ref, race.bestSectors), {}, p.missed ? '' : p.segment.toFixed(3)),
        h('td.num', { class: r && !p.missed ? (p.t <= r.t ? 'green' : 'yellow') : '' }, r && !p.missed ? fmtGap(p.t - r.t) : '')));
      if (closesLap && run.laps[p.lap]) out.push(h('tr.lap', {}, h('td', {}, 'Круг ' + (p.lap + 1)), h('td.num', {}, fmtTime(run.laps[p.lap].time)), h('td', { colspan: 2 }, run.laps[p.lap].valid ? '' : 'не в зачёт')));
    }
    // The rest of this lap with the times to beat, then everything already driven, the newest first.
    const cells = lapCells(t), ahead = race.run ? cells.slice(Math.max(0, cells.indexOf(race.run.nextGate))).map(g => planned(g, race.run.lap)) : [];
    if (ahead[0]) ahead[0].classList.add('now');
    fill(rows, ahead, out.reverse());
  }
  function drawButtons(race) {
    const key = race.phase + '|' + race.problem;
    if (key === buttonsKey) return;
    buttonsKey = key;
    fill(buttons, race.phase === 'noTrack' ? h('button', { onclick: () => go('tracks') }, race.problem ? 'Исправить трассу' : 'К трассам')
      : race.phase === 'idle' ? h('button.primary', { onclick: act(() => rpc('race.arm')) }, 'Ждать старт')
      : h('button', { class: race.phase === 'running' ? 'danger' : '', onclick: act(() => rpc('race.stop')) }, race.phase === 'running' ? 'Остановить заезд' : 'Отменить старт'));
  }
  function drawBox(st, t) {
    const show = st && t && t.standingStart && st.distance < 60;
    boxEl.classList.toggle('hidden', !show);
    options.classList.toggle('hidden', !!show || S.live.race.phase === 'running' && (S.live.room || []).length > 1);          // leaves room for the timing table
    stage = show ? { st, t } : null;
    if (!show) return;
    const grid = gridOf(t), own = forDriver();
    const far = Math.abs(st.forward) < 10 ? 1 : 0, value = (e, v, ok, text) => { setNum(e, text); e.className = 'num ' + (ok ? 'green' : 'yellow'); };
    value(guide.f, st.forward, Math.abs(st.forward) <= grid.tolerance, Math.abs(st.forward).toFixed(far) + ' м'); setText(guide.fn, own ? st.forward >= 0 ? 'Вперёд' : 'Назад' : st.forward >= 0 ? 'До места' : 'Дальше');
    value(guide.s, st.side, Math.abs(st.side) <= grid.tolerance, Math.abs(st.side).toFixed(1) + ' м'); setText(guide.sn, own ? st.side > 0 ? 'Влево' : 'Вправо' : st.side > 0 ? 'Правее' : 'Левее');
    value(guide.a, 0, st.straight, Math.abs(Math.round(st.headingError)) + '°'); setText(guide.an, own ? st.headingError > 0 ? 'Довернуть вправо' : 'Довернуть влево' : st.headingError > 0 ? 'Повёрнута влево' : 'Повёрнута вправо');
  }
  function paintBox({ st, t }) {
    // A drawing to one constant scale, driving to the right: cells of 1 m, the place always at the same spot.
    const [g, w, hh] = sizeCanvas(box, 2), grid = gridOf(t), half = t.gates[0].width / 2, k = hh / 9.5, cx = Math.round(w * .62), cy = Math.round(hh / 2), ok = st.inBox && st.straight, mark = ok ? '#3ddc84' : '#ffcf40', slot = S.live.race.slot || 0, mine = gridSlot(t, slot);
    const local = p => { const x = p.x - mine.x, z = p.z - mine.z, [dx, dz] = mine.dir; return [x * dx + z * dz, -x * dz + z * dx]; }, line = local(t.gates[0]), stroke = (color, width, ...p) => { g.strokeStyle = color; g.lineWidth = width; g.beginPath(); for (const [x0, y0, x1, y1] of p) { g.moveTo(x0, y0); g.lineTo(x1, y1); } g.stroke(); };
    g.save(); g.translate(cx + .5, cy + .5);
    for (let i = -Math.ceil(cx / k); i * k < w - cx; i++) stroke(i % 5 ? '#171d24' : '#242d37', 1, [Math.round(i * k), -cy, Math.round(i * k), cy]);
    for (let i = -6; i <= 6; i++) stroke(i % 5 ? '#171d24' : '#242d37', 1, [-cx, Math.round(i * k), w, Math.round(i * k)]);
    stroke('#566273', 1.5, [-cx, (line[1] - half) * k, w, (line[1] - half) * k], [-cx, (line[1] + half) * k, w, (line[1] + half) * k]);
    stroke('#eef1f4', 3, [line[0] * k, Math.max(-cy, (line[1] - half) * k), line[0] * k, Math.min(cy, (line[1] + half) * k)]);
    const place = (x, y, color, width) => stroke(color, width, [(x + 1.7) * k, (y - 1.25) * k, (x + 2.6) * k + width / 2, (y - 1.25) * k], [(x + 2.6) * k, (y - 1.25) * k, (x + 2.6) * k, (y + 1.25) * k], [(x + 1.7) * k, (y + 1.25) * k, (x + 2.6) * k + width / 2, (y + 1.25) * k]);
    for (let i = 0; i < grid.slots; i++) if (i !== slot) place(...local(gridSlot(t, i)), '#566273', 1.5);
    place(0, 0, mark, 2);
    const car = shownCar(), [ahead, aside] = local(car), x = ahead * k, y = aside * k, tol = grid.tolerance * k;
    if (x > -cx - 2 * k) { g.save(); g.translate(x, y); g.rotate(Math.PI / 2 - car.h * 2 * Math.PI - Math.atan2(mine.dir[0], -mine.dir[1])); drawCar(g, k, '#eef1f4'); g.restore(); }
    else { const at = clamp(y, 10 - cy, cy - 10); stroke('#eef1f4', 2, [12 - cx, at - 6, 18 - cx, at], [18 - cx, at, 12 - cx, at + 6]); }        // still beyond the drawing
    // The middle of the car has to get inside this square.
    g.setLineDash([4, 3]); g.strokeStyle = mark; g.lineWidth = 1; g.strokeRect(-tol, -tol, tol * 2, tol * 2); g.setLineDash([]);
    stroke(mark, 1.5, [-5, 0, 5, 0], [0, -5, 0, 5]); if (x > -cx) { g.fillStyle = mark; g.beginPath(); g.arc(x, y, 3, 0, 7); g.fill(); }
    g.restore();
  }
  let stage = null, dead = false, painted = '';
  const frame = () => {
    if (dead) return;
    if (stage && S.live && S.live.car) { const c = shownCar(), key = [c.x.toFixed(3), c.z.toFixed(3), c.h.toFixed(5), stage.st.inBox && stage.st.straight, S.live.race.slot, box.clientWidth, box.clientHeight].join(); if (key !== painted) { painted = key; paintBox(stage); } } else painted = '';
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);

  const offline = { offline: 'Игра не запущена', waiting: 'Игра загружается', wrongVersion: 'Плагин в игре устарел: обновите его в настройках', paused: 'Игра на паузе' };
  function live(l) {
    const race = l.race, t = trackById(S.selectedTrack);
    if (l.car) {
      const p = trail[trail.length - 1];
      if (!p || Math.hypot(p[0] - l.car.x, p[1] - l.car.z) > 2) { if (p && Math.hypot(p[0] - l.car.x, p[1] - l.car.z) > 300) trail.length = 0; trail.push([l.car.x, l.car.z, l.car.t]); if (trail.length > 60) trail.shift(); }
      if (!map.fitted) map.fit();
    }
    map.dirty = true;
    clock.update(l); sectors.update(l); records.update(l); table.update(l); eventBar.update(l);
    lights.classList.toggle('hidden', race.phase !== 'lights' && race.phase !== 'staged');
    [...lights.children].forEach((e, i) => e.classList.toggle('on', i < (race.lights || 0)));
    const pit = l.pit && { called: 'Бокс, бокс', save: l.demo ? 'Пит-стоп: идут работы' : 'Пит-стоп: пилот сохраняется и выходит в меню', load: 'Пит-стоп: загрузите последнее сохранение' }[l.pit.phase];
    const state = pit ? pit : l.connection !== 'live' ? offline[l.connection] : race.problem ? race.problem : race.phase === 'noTrack' ? 'Выберите трассу'
      : race.phase === 'idle' ? 'Хронометраж выключен' : race.phase === 'lights' ? 'Ожидание погасания огней' : race.staging && race.phase !== 'running' ? stagingText(race.staging, t) : '';
    setText(hint, state || ''); hint.classList.toggle('hidden', !state);
    drawBox(race.phase !== 'running' && race.phase !== 'idle' && l.car ? race.staging : null, t);
    rearm.firstChild.checked = race.autoRearm;
    const slots = t && t.standingStart ? gridOf(t).slots : 1; slotRow.classList.toggle('hidden', slots < 2 || race.phase === 'running');
    if (slotPick.options.length !== slots) fill(slotPick, Array.from({ length: slots }, (_, i) => h('option', { value: i }, String(i + 1))));
    if (document.activeElement !== slotPick) slotPick.value = race.slot || 0; slotPick.disabled = isGathering(l) && l.event.joined;
    drawButtons(race); drawRows(l);
    if (!l.car) return;
    const c = l.car, s = l.state;
    revs.update(l); car.update(l); lamps.update(l); force.update(l);
    setText(T.speed, String(Math.round(Math.abs(kmh(c.speed))))); setText(T.limit, s.speedLimit > 0 ? 'знак ' + Math.round(kmh(s.speedLimit)) : '');
    setText(T.gear, c.gear < 0 ? 'R' : c.gear ? String(c.gear) : 'N');
    setText(T.rpmText, Math.round(c.rpm) + ' об/мин'); setText(T.vehicle, s.vehicle.trim());
    T.thr.style.transform = `scaleX(${clamp(c.throttle, 0, 1)})`; T.brk.style.transform = `scaleX(${clamp(c.brake, 0, 1)})`;
    for (const [k, v] of [['thr', c.throttle], ['brk', c.brake], ['clu', c.clutch], ['steer', -c.steer]]) setNum(T[k + 'N'], percent(k, v) + '%');
    T.clu.style.transform = `scaleX(${clamp(c.clutch, 0, 1)})`;
    T.steer.style.left = `calc(${50 - c.steer * 50}% - 4px)`;
  }
  function refreshLog() { fill(log, S.log.map(logRow)); }
  fillReference(); refreshLog();
  return { el, live, refresh() { rowsKey = ''; fillReference(); map.dirty = true; }, trackChanged() { trail.length = 0; map.fitted = false; map.fit(); this.refresh(); }, log: refreshLog, destroy: () => { dead = true; clearInterval(dayTimer); map.destroy(); }, map };
}
