// ---- live race view ---------------------------------------------------------------
function RaceView() {
  const trail = [];
  const map = new MapView({
    draw(m) {
      const t = trackById(S.selectedTrack), l = S.live, race = l && l.race;
      if (t) {
        m.line(closed(t), '#4b5866', 4);
        t.gates.forEach((g, i) => m.gate(g, { start: i === 0, label: gateLabel(g, i, t.circuit, t.gates.length), color: race && race.run && race.run.nextGate === i ? '#ffcf40' : '#eef1f4' }));
      }
      m.line(trail, 'rgba(95,179,255,.75)', 3);
      if (l && l.car) m.car(l.car, l.connection === 'live' ? '#5fb3ff' : '#77828f', true);
    }
  });
  map.content = () => { const t = trackById(S.selectedTrack); return t && [...t.path, ...t.gates.map(g => [g.x, g.z])]; };

  const clock = h('div.clock', {}, '0:00.000'), delta = h('div.delta'), hint = h('div.hint'), lap = h('div.dim');
  const lights = h('div.lights.hidden', {}, [0, 1, 2, 3, 4].map(() => h('i')));
  const box = h('canvas.box.hidden');
  const buttons = h('div.row.wrap'), rows = h('tbody'), log = h('div.log', { 'aria-label': 'Журнал' });
  const reference = h('select', { 'aria-label': 'Сравнивать с', onchange: act(() => rpc('race.reference', { id: reference.value })) });
  const rearm = h('label.check.dim', {}, h('input', { type: 'checkbox', checked: true, onchange: act(e => rpc('race.autoRearm', { on: e.target.checked })) }), 'После финиша сразу ждать новый старт');

  const options = h('div.pad.stack', { style: 'border-top:1px solid var(--line)' }, h('label.field', {}, 'Эталон для сравнения', reference), rearm);

  const T = {};
  const val = (k, cls) => T[k] = h('b' + (cls || ''), {}, '—');
  const bar = (k, color, cls = '') => h('div.bar' + cls, {}, T[k] = h('i', { style: 'background:' + color }));
  const telemetry = h('div.telemetry.panel', {},
    h('div', {}, h('div.row', { style: 'gap:14px;align-items:flex-end' }, T.speed = h('div.big', {}, '0'), h('span.dim', {}, 'км/ч')), T.limit = h('div.dim', {}, '')),
    h('div', {}, h('div.row', { style: 'gap:16px' }, T.gear = h('div.gear', {}, 'N'), h('div.grow.stack', { style: 'gap:6px' }, bar('rpm', 'var(--ink)', '.tall'), h('div.row.between.dim', {}, val('rpmText'), T.vehicle = h('span.ell', {}, ''))))),
    h('div', {}, ['Газ', 'Тормоз', 'Руль'].map((n, i) => h('div.row', {}, h('span.dim', { style: 'width:54px' }, n),
      i < 2 ? bar(['thr', 'brk'][i], ['var(--green)', 'var(--red)'][i]) : h('div.bar', { style: 'position:relative' }, T.steer = h('i', { style: 'width:8px;position:absolute;left:calc(50% - 4px);transform:none' }))))),
    h('div', {}, h('div.kv', {}, h('span', {}, 'Топливо'), val('fuel'), h('span', {}, 'Расход'), val('avg'), h('span', {}, 'Масло'), val('oil'), h('span', {}, 'Вода'), val('water'), h('span', {}, 'Тормоза'), val('brakes'))),
    h('div', {}, h('div.kv', {}, h('span', {}, 'Двигатель'), val('w0'), h('span', {}, 'Коробка'), val('w1'), h('span', {}, 'Кабина'), val('w2'), h('span', {}, 'Шасси'), val('w3'), h('span', {}, 'Колёса'), val('w4'))),
    h('div', {}, h('div.dim', {}, 'Скольжение'), T.wheels = h('div.wheels')));

  const el = h('div.race', {}, map.el, h('div.side.panel', {},
    h('div.control', {}, h('div.row.between', { style: 'align-items:flex-end' }, clock, delta), lap, lights, hint, box, buttons),
    h('div.grow.scroll', {}, h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Точка'), h('th.num', {}, 'Время'), h('th.num', {}, 'Сектор'), h('th.num', {}, 'К эталону'))), rows)),
    options, log), telemetry);

  function closed(t) { return t.circuit && t.path.length > 2 ? [...t.path, t.path[0]] : t.path; }
  function fillReference() {
    const t = trackById(S.selectedTrack);
    const list = t ? S.runs.filter(r => r.trackId === t.id && r.trackRevision === t.revision && r.finished).sort((a, b) => a.total - b.total) : [];
    fill(reference, h('option', { value: '' }, 'Лучший зачётный заезд'), list.slice(0, 50).map(r => h('option', { value: r.id }, fmtTime(r.total) + '  ' + fmtDate(r.startedAt))));
    reference.value = S.pinnedReference || '';
    reference.disabled = !list.length;
  }

  let rowsKey = '', buttonsKey = '';
  function drawRows(l) {
    const t = trackById(S.selectedTrack), race = l.race;
    const last = !race.run && S.lastRun && runById(S.lastRun);
    const run = race.run || (last && last.trackId === S.selectedTrack && last);
    const ref = race.reference && race.reference.id !== (run && run.id) ? race.reference.passes : null;
    const key = JSON.stringify([t && t.id, t && t.revision, run && run.passes.length, run && run.laps.length, run && run.nextGate, race.reference && race.reference.id, race.bestSectors, !!race.run]);
    if (key === rowsKey) return;
    rowsKey = key;
    if (!t) { fill(rows, h('tr', {}, h('td.dim', { colspan: 4, style: 'white-space:normal' }, 'Выберите трассу вверху справа или создайте её в разделе «Трассы».'))); return; }
    if (!run) { fill(rows, t.gates.map((g, i) => h('tr.next', {}, h('td', {}, gateLabel(g, i, t.circuit, t.gates.length)), h('td'), h('td'), h('td')))); return; }
    const out = [], n = t.gates.length;
    for (const p of run.passes) {
      const r = ref && ref.find(q => q.lap === p.lap && q.gate === p.gate && !q.missed);
      const closesLap = t.circuit && p.gate === 0;
      out.push(h('tr', {}, h('td.ell', {}, gateLabel(t.gates[p.gate] || {}, p.gate, t.circuit, n)), h('td.num', {}, p.missed ? h('span.red', {}, 'пропуск') : fmtTime(p.t)),
        h('td.num.' + sectorClass(p, n, ref, race.bestSectors), {}, p.missed ? '' : p.segment.toFixed(3)),
        h('td.num', { class: r && !p.missed ? (p.t <= r.t ? 'green' : 'yellow') : '' }, r && !p.missed ? fmtGap(p.t - r.t) : '')));
      if (closesLap && run.laps[p.lap]) out.push(h('tr.lap', {}, h('td', {}, 'Круг ' + (p.lap + 1)), h('td.num', {}, fmtTime(run.laps[p.lap].time)), h('td', { colspan: 2 }, run.laps[p.lap].valid ? '' : 'не в зачёт')));
    }
    if (race.run) out.push(h('tr.next', {}, h('td', { colspan: 4 }, 'Далее: ' + gateLabel(t.gates[race.run.nextGate] || {}, race.run.nextGate, t.circuit, n))));
    fill(rows, out.reverse());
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
    const show = st && t && t.standingStart && st.distance < 45;
    box.classList.toggle('hidden', !show);
    options.classList.toggle('hidden', !!show);          // leaves room for the timing table
    if (!show) return;
    const dpr = devicePixelRatio, w = box.clientWidth, hh = box.clientHeight;
    box.width = w * dpr; box.height = hh * dpr;
    const g = box.getContext('2d'); g.scale(dpr, dpr);
    // Driving direction is to the right; the line stands at 80 % of the width.
    const k = (w * .8 - 14) / 36, X = a => w * .8 + a * k, Y = b => hh / 2 + b * k, half = t.gates[0].width / 2;
    const ok = st.inBox && st.straight;
    g.fillStyle = ok ? 'rgba(61,220,132,.16)' : 'rgba(255,207,64,.1)'; g.strokeStyle = ok ? '#3ddc84' : '#ffcf40';
    g.fillRect(X(-8), Y(-half), 8 * k, half * 2 * k); g.strokeRect(X(-8), Y(-half), 8 * k, half * 2 * k);
    g.fillStyle = '#eef1f4'; g.fillRect(X(0), Y(-half), 3, half * 2 * k);
    g.save(); g.translate(X(st.along), Y(st.lateral)); g.rotate(-st.headingError * Math.PI / 180);
    g.fillStyle = ok ? '#3ddc84' : '#5fb3ff'; g.fillRect(-2.2 * k, -.95 * k, 4.4 * k, 1.9 * k); g.fillStyle = '#0c0f12'; g.fillRect(.6 * k, -.7 * k, .7 * k, 1.4 * k); g.restore();
  }

  const offline = { offline: 'Игра не запущена', waiting: 'Игра загружается', wrongVersion: 'Плагин в игре устарел: обновите его в настройках', paused: 'Игра на паузе' };
  function live(l) {
    const race = l.race, t = trackById(S.selectedTrack);
    if (l.car) {
      const p = trail[trail.length - 1];
      if (!p || Math.hypot(p[0] - l.car.x, p[1] - l.car.z) > 2) { if (p && Math.hypot(p[0] - l.car.x, p[1] - l.car.z) > 300) trail.length = 0; trail.push([l.car.x, l.car.z]); if (trail.length > 700) trail.shift(); }
      if (!map.fitted) map.fit();
    }
    map.dirty = true;
    const run = race.run, last = !run && S.lastRun && runById(S.lastRun);
    clock.textContent = run ? fmtTime(run.elapsed) : last && last.trackId === S.selectedTrack ? fmtTime(last.total) : '0:00.000';
    delta.textContent = run && race.delta != null ? fmtGap(race.delta, 2) : '';
    delta.className = 'delta ' + (race.delta <= 0 ? 'green' : 'yellow');
    lap.textContent = run ? (t && t.circuit ? `Круг ${run.lap + 1}${run.plannedLaps ? ' из ' + run.plannedLaps : ''}, ${fmtTime(run.lapTime, 1)}` : fmtDist(run.distance)) + (run.valid ? '' : ', не в зачёт')
      : last && last.trackId === S.selectedTrack ? 'Последний заезд' + (last.finished ? '' : ': сход') : t ? t.name : 'Трасса не выбрана';
    lights.classList.toggle('hidden', race.phase !== 'lights' && race.phase !== 'staged');
    [...lights.children].forEach((e, i) => e.classList.toggle('on', i < (race.lights || 0)));
    hint.textContent = l.connection !== 'live' ? offline[l.connection] : race.problem ? race.problem : race.phase === 'noTrack' ? 'Выберите трассу'
      : race.phase === 'idle' ? 'Хронометраж выключен' : race.phase === 'lights' ? 'Ждём погасания огней' : race.staging && race.phase !== 'running' ? race.staging.hint : '';
    hint.classList.toggle('hidden', !hint.textContent);
    drawBox(race.phase !== 'running' && race.phase !== 'idle' && l.car ? race.staging : null, t);
    rearm.firstChild.checked = race.autoRearm;
    drawButtons(race); drawRows(l);
    if (!l.car) return;
    const c = l.car, s = l.state, set = (k, v) => { if (T[k].textContent !== v) T[k].textContent = v; };
    set('speed', String(Math.round(Math.abs(kmh(c.speed)))));
    set('limit', s.speedLimit > 0 ? 'Ограничение ' + Math.round(kmh(s.speedLimit)) : '');
    set('gear', c.gear < 0 ? 'R' : c.gear ? String(c.gear) : 'N');
    const rpm = s.rpmLimit ? c.rpm / s.rpmLimit : 0;
    T.rpm.style.transform = `scaleX(${clamp(rpm, 0, 1)})`; T.rpm.style.background = rpm > .95 ? 'var(--red)' : rpm > .85 ? 'var(--yellow)' : 'var(--ink)';
    set('rpmText', Math.round(c.rpm) + ' об/мин'); set('vehicle', s.vehicle.trim());
    T.thr.style.transform = `scaleX(${clamp(c.throttle, 0, 1)})`; T.brk.style.transform = `scaleX(${clamp(c.brake, 0, 1)})`;
    T.steer.style.left = `calc(${50 - c.steer * 50}% - 4px)`;
    set('fuel', `${c.fuel.toFixed(1)} / ${Math.round(s.fuelCapacity)} л`); set('avg', s.fuelAverage ? (s.fuelAverage * 100).toFixed(1) + ' л/100' : '—');
    set('oil', Math.round(s.oilTemp) + ' °C'); set('water', Math.round(s.waterTemp) + ' °C'); set('brakes', Math.round(s.brakeTemp) + ' °C');
    T.fuel.className = s.fuelWarning ? 'red' : ''; T.oil.className = s.oilWarning ? 'red' : ''; T.water.className = s.waterWarning ? 'red' : '';
    s.wear.forEach((w, i) => { set('w' + i, (w * 100).toFixed(1) + ' %'); T['w' + i].className = w > .5 ? 'red' : w > .15 ? 'yellow' : ''; });
    if (T.wheels.children.length !== s.wheels.length) fill(T.wheels, s.wheels.map(() => h('div.wheel')));
    s.wheels.forEach((w, i) => { const e = T.wheels.children[i]; e.className = 'wheel' + (!w.ground ? ' air' : w.slip < -.2 ? ' lock' : w.slip > .15 ? ' slip' : ''); e.textContent = w.ground ? Math.round(w.slip * 100) + '%' : 'в возд.'; });
  }
  function refreshLog() { fill(log, S.log.map(e => h('div', { class: e.type }, e.time + '  ' + e.text))); }
  fillReference(); refreshLog();
  return { el, live, refresh() { rowsKey = ''; fillReference(); map.dirty = true; }, trackChanged() { trail.length = 0; map.fitted = false; map.fit(); this.refresh(); }, log: refreshLog, destroy: () => map.destroy(), map };
}
