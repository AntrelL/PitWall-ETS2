// ---- telemetry board: everything about the car at a glance, meant for the second screen ------------
function BoardView() {
  const clock = Clock(), sectors = SectorBar(), revs = RevBar(36), chart = RollChart(), gm = GMeter(), car = CarStatus(), records = Records();
  const speed = h('div.big', {}, '0'), gear = h('div.gear', {}, 'N'), rpm = h('b.num'), vehicle = h('span.dim.ell'), limit = h('div.dim');
  const head = h('tr'), rows = h('tbody');
  const el = h('div.board', {},
    h('div.b-top.panel', {}, h('div.b-speed', {}, gear, speed, h('div', {}, h('div.dim', {}, 'км/ч'), limit)), h('div.b-revs', {}, revs.el, h('div.b-rpm', {}, h('span', {}, rpm, h('span.dim', {}, ' об/мин')), vehicle)), clock.el),
    h('div.b-sectors.panel', {}, sectors.el),
    h('div.b-chart.panel', {}, chart.el),
    h('div.b-side.panel.scroll', {}, records.el, h('div.b-g', {}, h('h3', {}, 'Перегрузка'), gm.el), h('div.b-car', {}, h('h3', {}, 'Машина'), car.el)),
    h('div.b-laps.panel.scroll', {}, h('table', {}, h('thead', {}, head), rows)));
  let key = '';
  function laps(l) {
    const t = trackById(S.selectedTrack), run = shownRun(l), race = l.race;
    const k = [t && t.id, t && t.revision, run && run.passes.length, run && run.laps.length, race.reference && race.reference.id, race.bestSectors, !!race.run, S.runs.length].join();
    if (k === key) return;
    key = k;
    if (!t || t.gates.length < 2) { fill(head, h('th', {}, 'Круги')); fill(rows, h('tr', {}, h('td.dim', {}, 'Выберите трассу вверху, и здесь появятся круги по секторам.'))); return; }
    const cells = lapCells(t), n = t.gates.length, ref = race.reference && race.reference.id !== (run && run.id) ? race.reference.passes : null, out = [];
    fill(head, h('th', {}, t.circuit ? 'Круг' : 'Заезд'), cells.map(g => h('th.num', {}, gateLabel(t.gates[g], g, t.circuit, n))), h('th.num', {}, 'Время'), h('th.num', {}, 'К эталону'));
    const count = run ? Math.max(run.laps.length + (race.run ? 1 : 0), 1) : 0;
    const line = (name, passes, lapNo, time, valid, gap, colour) => h('tr', {}, h('td', {}, name), cells.map(g => { const p = passes.find(p => p.lap === lapNo && p.gate === g); return h('td.num', { class: p && colour ? sectorClass(p, n, ref, race.bestSectors) : '' }, p ? (p.missed ? 'пропуск' : p.segment.toFixed(3)) : ''); }),
      h('td.num', { class: valid ? '' : 'dim' }, time ? fmtTime(time) : ''), h('td.num', { class: gap == null ? '' : gap <= 0 ? 'green' : 'yellow' }, gap == null ? '' : fmtGap(gap)));
    for (let i = count - 1; i >= 0; i--) {
      const end = run.passes.find(p => p.lap === i && p.gate === cells[cells.length - 1] && !p.missed), q = ref && ref.find(p => p.lap === i && p.gate === cells[cells.length - 1] && !p.missed);
      const time = t.circuit ? run.laps[i] && run.laps[i].time : end && end.t;
      out.push(line(t.circuit ? String(i + 1) : 'Этот', run.passes, i, time, t.circuit ? !run.laps[i] || run.laps[i].valid : run.valid, end && q ? end.t - q.t : null, true));
    }
    if (race.reference) for (let i = 0, m = race.reference.passes.reduce((m, p) => Math.max(m, p.lap), 0); i <= m; i++) {
      const passes = race.reference.passes, a = passes.filter(p => p.lap === i);
      if (cells.some(g => a.find(p => p.gate === g))) out.push(line(t.circuit ? `Эталон, ${i + 1}` : 'Эталон', passes, i, a.reduce((s, p) => s + p.segment, 0), true, null, false));
    }
    if (race.bestSectors && race.bestSectors.some(s => s > 0)) out.push(h('tr.lap', {}, h('td', {}, 'Лучшие секторы'), cells.map((g, i) => h('td.num.purple', {}, race.bestSectors[i] > 0 ? race.bestSectors[i].toFixed(3) : '')), h('td.num.purple', {}, race.bestSectors.length === cells.length && race.bestSectors.every(s => s > 0) ? fmtTime(race.bestSectors.reduce((a, b) => a + b, 0)) : ''), h('td')));
    fill(rows, out);
  }
  return { el, live(l) {
    clock.update(l); sectors.update(l); laps(l); records.update(l); chart.update(); gm.update();
    if (!l.car) return;
    revs.update(l); car.update(l);
    setText(speed, String(Math.round(Math.abs(kmh(l.car.speed))))); setText(gear, l.car.gear < 0 ? 'R' : l.car.gear ? String(l.car.gear) : 'N');
    setText(rpm, Math.round(l.car.rpm)); setText(vehicle, l.state.vehicle.trim()); setText(limit, l.state.speedLimit > 0 ? 'знак ' + Math.round(kmh(l.state.speedLimit)) : '');
  }, refresh() { key = ''; }, trackChanged() { key = ''; }, destroy() {} };
}
