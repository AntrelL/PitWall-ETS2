// ---- archive of runs ------------------------------------------------------------------
const RunsState = { track: '', text: '', validOnly: false, sort: 'startedAt', desc: true, picked: new Set() };

// How the time improves from run to run: one track, one distance, the oldest on the left.
function Progress() {
  const canvas = h('canvas', { 'aria-label': 'Прогресс по заездам' }), title = h('h3'), note = h('span.dim'), el = h('div.progress.panel.hidden', {}, h('div.row', {}, title, note), h('div.roll.grow', {}, canvas));
  let list = [], points = [], over = null;
  function update(rows) {
    // The most driven combination among the filtered runs.
    const groups = new Map();
    for (const r of rows) if (r.finished && r.plannedLaps) { const k = [r.trackId, r.trackRevision, r.plannedLaps].join(); groups.has(k) ? groups.get(k).push(r) : groups.set(k, [r]); }
    list = [...groups.values()].sort((a, b) => b.length - a.length)[0] || [];
    list = list.slice().sort((a, b) => a.startedAt.localeCompare(b.startedAt) || a.id.localeCompare(b.id));
    el.classList.toggle('hidden', list.length < 2);
    if (list.length < 2) return;
    setText(title, 'Прогресс: ' + list[0].trackName + (list[0].circuit ? ', ' + plural(list[0].plannedLaps, 'круг', 'круга', 'кругов') : ''));
    draw();
  }
  function draw() {
    if (list.length < 2 || !canvas.clientWidth) return;
    const [g, w, hh] = sizeCanvas(canvas), L = 84, R = 24, T = 12, B = 26, times = list.map(r => r.total);
    let lo = Math.min(...times), hi = Math.max(...times); const spread = Math.max(hi - lo, .2); lo -= spread * .12; hi += spread * .12;
    const X = i => L + i / (list.length - 1) * (w - L - R), Y = t => T + (hi - t) / (hi - lo) * (hh - T - B);     // faster is lower on the clock and on the chart
    const raw = (hi - lo) / 4, step = [.05, .1, .2, .5, 1, 2, 5, 10, 20, 30, 60, 120, 300].find(s => s >= raw) || 600;
    g.font = '12px Segoe UI Variable Text,Segoe UI'; g.textAlign = 'right'; g.textBaseline = 'middle'; g.lineWidth = 1;
    for (let t = Math.ceil(lo / step) * step; t < hi; t += step) { g.strokeStyle = '#232b34'; g.beginPath(); g.moveTo(L, Math.round(Y(t)) + .5); g.lineTo(w - R, Math.round(Y(t)) + .5); g.stroke(); g.fillStyle = '#77828f'; g.fillText(fmtTime(t, step < 1 ? 1 : 0), L - 10, Y(t)); }
    // Record at each moment as steps, runs as dots.
    let best = Infinity; g.strokeStyle = TIMING.purple; g.lineWidth = 1.5; g.beginPath();
    list.forEach((r, i) => { if (!r.valid) return; const was = best; best = Math.min(best, r.total); if (was === Infinity) g.moveTo(X(i), Y(best)); else { g.lineTo(X(i), Y(was)); g.lineTo(X(i), Y(best)); } });
    if (best < Infinity) g.lineTo(X(list.length - 1), Y(best)); g.stroke();
    points = list.map((r, i) => [X(i), Y(r.total), r]);
    const record = Math.min(...list.filter(r => r.valid).map(r => r.total));
    for (const [x, y, r] of points) { g.beginPath(); g.arc(x, y, r === over ? 7 : 5, 0, 7); g.fillStyle = r.valid ? (r.total === record ? TIMING.purple : '#eef1f4') : '#171c22'; g.fill(); g.lineWidth = 1.5; g.strokeStyle = r.valid ? '#171c22' : '#77828f'; g.stroke(); }
    g.fillStyle = '#77828f'; g.textBaseline = 'alphabetic'; g.textAlign = 'left'; g.fillText(fmtDate(list[0].startedAt), L, hh - 6); g.textAlign = 'right'; g.fillText(fmtDate(list[list.length - 1].startedAt), w - R, hh - 6);
    setText(note, over ? `${fmtTime(over.total)}  ${fmtDate(over.startedAt)}${over.valid ? '' : ', не в зачёт'}` : 'Линия показывает рекорд, точка открывает реплей');
  }
  const hit = e => { const p = points.map(p => [Math.hypot(p[0] - e.offsetX, p[1] - e.offsetY), p[2]]).sort((a, b) => a[0] - b[0])[0]; return p && p[0] < 16 ? p[1] : null; };
  canvas.addEventListener('pointermove', e => { const o = hit(e); if (o !== over) { over = o; canvas.style.cursor = o ? 'pointer' : ''; draw(); } });
  canvas.addEventListener('pointerleave', () => { over = null; draw(); });
  canvas.addEventListener('click', e => { const r = hit(e); if (r) openReplay(r.id); });
  const observer = new ResizeObserver(() => requestAnimationFrame(draw)); observer.observe(canvas);
  return { el, update, destroy: () => observer.disconnect() };
}

function RunsView() {
  const head = h('div.filters.panel'), body = h('div.grow.scroll.panel'), progress = Progress();
  const st = RunsState;
  const bestOf = r => { let b = Infinity; for (const q of S.runs) if (q.trackId === r.trackId && q.trackRevision === r.trackRevision && q.plannedLaps === r.plannedLaps && (q.slot || 0) === (r.slot || 0) && q.valid) b = Math.min(b, q.total); return b; };
  const columns = [
    ['startedAt', 'Дата', r => fmtDate(r.startedAt)], ['trackName', 'Трасса', r => r.trackName], ['vehicle', 'Машина', r => r.vehicle || '—'],
    ['total', 'Время', r => r.finished ? fmtTime(r.total) : 'сход', 1], ['gap', 'К рекорду', r => { const b = bestOf(r); return r.finished && r.plannedLaps && isFinite(b) ? (r.total - b < 5e-4 ? 'рекорд' : fmtGap(r.total - b)) : ''; }, 1],
    ['bestLap', 'Лучший круг', r => r.circuit && r.bestLap ? fmtTime(r.bestLap) : '', 1], ['reaction', 'Реакция', r => r.reaction >= 0 ? r.reaction.toFixed(3) : '', 1],
    ['topSpeed', 'Макс. км/ч', r => String(Math.round(kmh(r.topSpeed))), 1], ['valid', 'Зачёт', r => r.valid ? 'да' : 'нет'], ['comment', 'Комментарий', r => r.comment || '']];
  const sortValue = (r, k) => k === 'total' ? (r.finished ? r.total : 1e9 + r.total) : k === 'gap' ? (r.finished ? r.total - bestOf(r) : 1e9) : k === 'bestLap' ? r.bestLap || 1e9 : k === 'valid' ? +r.valid : r[k];
  function rows() {
    const q = st.text.toLowerCase();
    return S.runs.filter(r => (!st.track || r.trackId === st.track) && (!st.validOnly || r.valid) && (!q || (r.trackName + ' ' + r.vehicle + ' ' + r.comment).toLowerCase().includes(q)))
      .sort((a, b) => { const x = sortValue(a, st.sort), y = sortValue(b, st.sort), c = typeof x === 'string' ? x.localeCompare(y) : x - y; return (st.desc ? -c : c) || b.id.localeCompare(a.id); });
  }
  const removePicked = act(async () => {
    const ids = [...st.picked];
    const res = await rpc('runs.delete', { ids });
    S.runs = res.runs; S.tracks = res.tracks; st.picked.clear(); render();
    if (res.failed.length) throw new Error('Часть заездов удалить не удалось: файлы заняты');
    toast('Удалено: ' + plural(ids.length, 'заезд', 'заезда', 'заездов'), { action: 'Вернуть', onaction: act(async () => { const r = await rpc('runs.restore', { ids }); S.runs = r.runs; S.tracks = r.tracks; if (S.viewName === 'runs') S.view.refresh(); }) });
  });
  const exportCsv = act(async () => {
    const cell = v => '"' + String(v).replace(/"/g, '""').replace(/^([=+@-])/, "'$1") + '"';
    const text = '\ufeff' + [columns.map(c => cell(L(c[1]))).join(';'), ...rows().map(r => columns.map(c => cell(L(c[2](r)))).join(';'))].join('\r\n');
    if (await rpc('file.save', { name: 'pitwall-runs.csv', text })) toast('Таблица сохранена');
  });
  function renderHead() {
    const p = [...st.picked];
    const names = new Map(S.runs.map(r => [r.trackId, r.trackName])); for (const t of S.tracks) names.set(t.id, t.name);
    const search = h('input', { type: 'search', placeholder: 'Поиск', value: st.text, 'aria-label': 'Поиск', oninput: () => { st.text = search.value; renderBody(); } });
    fill(head, h('select', { 'aria-label': 'Трасса', onchange: e => { st.track = e.target.value; renderBody(); } }, h('option', { value: '' }, 'Все трассы'), [...names].map(([id, n]) => h('option', { value: id, selected: id === st.track }, n))),
      search, h('label.check', {}, h('input', { type: 'checkbox', checked: st.validOnly, onchange: e => { st.validOnly = e.target.checked; renderBody(); } }), 'Только зачётные'),
      h('span.grow'), p.length > 0 && h('span.dim', {}, 'Выбрано: ' + p.length),
      p.length === 2 && h('button', { onclick: () => openReplay(p[0], p[1]) }, 'Сравнить'),
      p.length > 0 && h('button.danger', { onclick: removePicked }, 'Удалить'),
      h('button', { onclick: exportCsv, disabled: !S.runs.length }, 'Экспорт в CSV'));
  }
  function renderBody() {
    const list = rows();
    progress.update(list);
    if (!S.runs.length) { fill(body, h('div.empty', {}, h('h2', {}, 'Заездов пока нет'), h('p', {}, 'Выберите трассу, нажмите «Ждать старт» и проедьте её. Запись появится здесь сама.'), h('button.primary', { onclick: () => go('race') }, 'К гонке'))); return; }
    if (!list.length) { fill(body, h('div.empty', {}, 'Нет заездов, подходящих под фильтр.', h('button', { onclick: () => { Object.assign(st, { track: '', text: '', validOnly: false }); render(); } }, 'Сбросить фильтр'))); return; }
    const all = list.every(r => st.picked.has(r.id));
    fill(body, h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, h('input', { type: 'checkbox', checked: all, 'aria-label': 'Выбрать все', onchange: () => { list.forEach(r => all ? st.picked.delete(r.id) : st.picked.add(r.id)); render(); } })),
      columns.map(([k, n, , num]) => h('th' + (num ? '.num' : ''), { 'aria-sort': st.sort === k ? (st.desc ? 'descending' : 'ascending') : null }, h('button', { onclick: () => { if (st.sort === k) st.desc = !st.desc; else { st.sort = k; st.desc = k === 'startedAt' || k === 'topSpeed'; } renderBody(); } }, L(n) + (st.sort === k ? (st.desc ? ' ↓' : ' ↑') : '')))))),
      h('tbody', {}, list.map(r => h('tr.click', { class: st.picked.has(r.id) ? 'sel' : '', onclick: () => openReplay(r.id) },
        h('td', { onclick: e => e.stopPropagation() }, h('input', { type: 'checkbox', checked: st.picked.has(r.id), 'aria-label': 'Выбрать заезд', onchange: e => { e.target.checked ? st.picked.add(r.id) : st.picked.delete(r.id); render(); } })),
        columns.map(([k, , f, num]) => { const v = f(r); return h('td' + (num ? '.num' : '') + '.ell', { class: k === 'gap' && v === 'рекорд' ? 'purple' : k === 'valid' && !r.valid ? 'yellow' : k === 'total' && !r.finished ? 'dim' : '', title: k === 'valid' ? r.notes.join('; ') : null }, v); }))))));
  }
  function render() { for (const id of st.picked) if (!runById(id)) st.picked.delete(id); renderHead(); renderBody(); }
  render();
  return { el: h('div.runs', {}, head, body, progress.el), refresh: render, live() {}, destroy: () => progress.destroy() };
}
const openReplay = (id, other) => go('replay', { id, other });

// ---- replay -----------------------------------------------------------------------------
function ReplayView({ id, other }) {
  let run = null, ref = null, time = 0, playing = false, speed = 1, raf = 0, lastFrame = 0, hover = null;
  const summary = runById(id);
  const el = h('div.replay'), headEl = h('div.head.panel'), side = h('div.side.panel'), play = h('div.play.panel'), chart = h('canvas', { 'aria-label': 'Графики' }), charts = h('div.charts.panel', {}, chart);
  const A = '#5fb3ff', B = '#ffcf40';
  const map = new MapView({
    draw(m) {
      if (!run) return;
      m.track(run.path);
      if (ref) m.line(ref.pts, 'rgba(255,207,64,.45)', 2);
      m.speedTrace(run.trace, run.trace.t.length);
      run.gates.forEach((g, i) => m.gate(g, { start: i === 0 && run, label: gateLabel(g, i, run.circuit, run.gates.length) }));
      if (ref) m.car(sample(ref, time), B);
      m.car(sample(run, time), A, true);
    }
  });
  map.content = () => run && run.pts;
  map.followBtn.remove();

  const indexAt = (a, v) => { let lo = 0, hi = a.length - 1; while (lo < hi) { const k = (lo + hi + 1) >> 1; a[k] <= v ? lo = k : hi = k - 1; } return lo; };
  function sample(r, t) {
    const T = r.trace, i = indexAt(T.t, t), j = Math.min(i + 1, T.t.length - 1), f = j > i ? clamp((t - T.t[i]) / (T.t[j] - T.t[i]), 0, 1) : 0, mix = k => T[k][i] + (T[k][j] - T[k][i]) * f;
    return { x: mix('x'), z: mix('z'), h: T.h[i] + angleDiff(T.h[j], T.h[i]) * f, v: mix('v'), d: mix('d'), thr: mix('thr'), brk: mix('brk'), rpm: mix('rpm'), gear: T.gear[i], fuel: mix('fuel'), i };
  }
  const distAt = (r, t) => sample(r, t).d;
  // Maps distance of the main run to distance of the reference: both are stretched between common gates.
  function linkRuns() {
    ref.link = [[run.trace.d[0], ref.trace.d[0]]];
    for (const p of run.passes) { const q = !p.missed && ref.passes.find(q => q.lap === p.lap && q.gate === p.gate && !q.missed); if (q) ref.link.push([distAt(run, p.t), distAt(ref, q.t)]); }
    const T = run.trace; ref.delta = T.t.map((t, i) => { const d = toRef(T.d[i]), k = d == null ? -1 : indexAt(ref.trace.d, d); if (k < 0) return null; const R = ref.trace, n = Math.min(k + 1, R.t.length - 1), w = R.d[n] - R.d[k]; return t - (R.t[k] + (w > 1e-6 ? (R.t[n] - R.t[k]) * clamp((d - R.d[k]) / w, 0, 1) : 0)); });
  }
  function toRef(d) { const L = ref.link; for (let i = 1; i < L.length; i++) if (d <= L[i][0]) return L[i - 1][1] + (L[i][1] - L[i - 1][1]) * (d - L[i - 1][0]) / (L[i][0] - L[i - 1][0] || 1); return null; }

  async function load(rid) { const r = await rpc('runs.get', { id: rid }); r.pts = r.trace.x.map((x, i) => [x, r.trace.z[i]]); return r; }
  async function setRef(rid) { ref = rid ? await load(rid) : null; if (ref) linkRuns(); renderSide(); drawChart(); map.dirty = true; }

  const slider = h('input', { type: 'range', min: 0, step: 'any', value: 0, 'aria-label': 'Время', oninput: () => seek(+slider.value) });
  const now = h('span.num', { style: 'width:92px;font-size:17px' }), info = h('span.num.dim', { style: 'min-width:330px;white-space:pre' });
  const playBtn = h('button.primary', { style: 'width:112px', onclick: () => setPlaying(!playing) }, 'Воспроизвести');
  function setPlaying(v) { if (!run) return; playing = v; setText(playBtn, v ? 'Пауза' : 'Воспроизвести'); if (v) { if (time >= run.end) time = 0; lastFrame = performance.now(); cancelAnimationFrame(raf); raf = requestAnimationFrame(frame); } }
  function frame(t) { if (!playing) return; time += (t - lastFrame) / 1000 * speed; lastFrame = t; if (time >= run.end) { time = run.end; setPlaying(false); } show(); if (playing) raf = requestAnimationFrame(frame); }
  function seek(t) { time = clamp(t, 0, run.end); show(); }
  function show() {
    const s = sample(run, time);
    slider.value = time; now.textContent = fmtTime(time);
    const d = ref && ref.delta[s.i];
    setText(info, `${Math.round(Math.abs(kmh(s.v)))} км/ч   передача ${s.gear < 0 ? 'R' : s.gear || 'N'}   ${Math.round(s.rpm)} об/мин   газ ${Math.round(s.thr * 100)}%   тормоз ${Math.round(s.brk * 100)}%` + (d != null ? `   ${fmtGap(d, 2)} с` : ''));
    map.dirty = true; drawChart();
  }
  function drawChart() {
    if (!run) return;
    const dpr = devicePixelRatio, w = charts.clientWidth, hh = charts.clientHeight, g = chart.getContext('2d');
    if (chart.width !== Math.round(w * dpr) || chart.height !== Math.round(hh * dpr)) { chart.width = Math.round(w * dpr); chart.height = Math.round(hh * dpr); }
    g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, hh);
    const T = run.trace, L = 112, R = 14, end = T.d[T.d.length - 1] || 1, X = d => L + d / end * (w - L - R);
    let top = 1; for (const v of T.v) top = Math.max(top, v); if (ref) for (const v of ref.trace.v) top = Math.max(top, v);
    const slips = T.slip && T.slip.some(v => Math.abs(v) > .05), lanes = [['Скорость', .36], ['Педали', .2], slips && ['Скольжение', .14], ['Передача', .14], ref && ['Отставание, с', .23]].filter(Boolean), sum = lanes.reduce((a, l) => a + l[1], 0);
    let y = 10; const area = {};
    g.font = '13px Segoe UI'; g.textBaseline = 'top';
    for (const [n, share] of lanes) { const H = (hh - 20) * share / sum - 10; area[n] = [y, H]; g.fillStyle = '#a3adb9'; g.textAlign = 'left'; g.fillText(n, 12, y); g.strokeStyle = '#2a313b'; g.lineWidth = 1; g.beginPath(); g.moveTo(L, y + H + .5); g.lineTo(w - R, y + H + .5); g.stroke(); y += H + 10; }
    for (const p of run.passes) if (!p.missed) { const x = Math.round(X(distAt(run, p.t))) + .5; g.strokeStyle = p.gate === 0 ? '#55616f' : '#2a313b'; g.beginPath(); g.moveTo(x, 6); g.lineTo(x, hh - 6); g.stroke(); }
    const line = (r, key, lane, lo, hi, color, map = d => d) => {
      const [y0, H] = area[lane]; g.strokeStyle = color; g.lineWidth = 1.6; g.lineJoin = 'round'; g.beginPath(); let pen = false;
      const D = r.trace.d, V = Array.isArray(key) ? key : r.trace[key];
      for (let i = 0; i < D.length; i++) { const d = map(D[i]); if (d == null || V[i] == null) { pen = false; continue; } const px = X(d), py = y0 + H - (clamp(V[i], lo, hi) - lo) / (hi - lo) * H; pen ? g.lineTo(px, py) : g.moveTo(px, py); pen = true; }
      g.stroke();
    };
    if (ref) { const L2 = ref.link, back = d => { for (let i = 1; i < L2.length; i++) if (d <= L2[i][1]) return L2[i - 1][0] + (L2[i][0] - L2[i - 1][0]) * (d - L2[i - 1][1]) / (L2[i][1] - L2[i - 1][1] || 1); return null; }; line(ref, 'v', 'Скорость', 0, top, B, back); }
    line(run, 'v', 'Скорость', 0, top, A);
    if (T.clu) line(run, 'clu', 'Педали', 0, 1, '#5c6875');
    line(run, 'thr', 'Педали', 0, 1, '#3ddc84'); line(run, 'brk', 'Педали', 0, 1, '#ff5449');
    if (slips) line(run, 'slip', 'Скольжение', -1, 1, '#ffcf40');
    let gears = 1; for (const v of T.gear) gears = Math.max(gears, v); line(run, 'gear', 'Передача', 0, gears, '#eef1f4');
    g.fillStyle = '#77828f'; g.font = '12px Segoe UI Variable Text,Segoe UI';
    g.fillText(Math.round(kmh(top)) + ' км/ч', 12, area['Скорость'][0] + 18); g.fillText('макс. ' + gears, 12, area['Передача'][0] + 18);
    if (ref) { let m = .2; for (const v of ref.delta) if (v != null) m = Math.max(m, Math.abs(v)); const [y0, H] = area['Отставание, с']; g.strokeStyle = '#3b4552'; g.lineWidth = 1; g.beginPath(); g.moveTo(L, y0 + H / 2); g.lineTo(w - R, y0 + H / 2); g.stroke(); line(run, ref.delta, 'Отставание, с', -m, m, '#c67bff'); g.fillText('±' + m.toFixed(2), 12, y0 + 18); }
    const x = X(distAt(run, time)); g.strokeStyle = '#eef1f4'; g.lineWidth = 1.5; g.beginPath(); g.moveTo(x, 4); g.lineTo(x, hh - 4); g.stroke();
    chart.pick = px => T.t[indexAt(T.d, clamp((px - L) / (w - L - R), 0, 1) * end)];
  }
  chart.addEventListener('pointerdown', e => { chart.setPointerCapture(e.pointerId); hover = true; seek(chart.pick(e.offsetX)); });
  chart.addEventListener('pointermove', e => { if (hover) seek(chart.pick(e.offsetX)); });
  chart.addEventListener('pointerup', () => { hover = false; });

  function renderHead() {
    const comment = h('input', { value: summary.comment || '', placeholder: 'Комментарий к заезду', 'aria-label': 'Комментарий', style: 'width:260px', onchange: act(async () => { await rpc('runs.comment', { id, text: comment.value }); summary.comment = comment.value; toast('Комментарий сохранён'); }) });
    fill(headEl, h('button', { onclick: () => go('runs') }, '← К списку'), h('h2.ell', {}, summary.trackName), h('span.num', { style: 'font-size:22px' }, summary.finished ? fmtTime(summary.total) : 'Сход, ' + fmtTime(summary.total)),
      h('span.dim.ell', {}, fmtDate(summary.startedAt) + (summary.vehicle ? ', ' + summary.vehicle : '')), h('span.grow'), comment);
  }
  function renderSide() {
    const n = run.gates.length, others = S.runs.filter(r => r.trackId === run.trackId && r.trackRevision === run.trackRevision && r.id !== id).sort((a, b) => a.finished !== b.finished ? b.finished - a.finished : a.total - b.total);
    const pick = h('select', { onchange: act(() => setRef(pick.value)) }, h('option', { value: '' }, 'Не сравнивать'), others.map(r => h('option', { value: r.id, selected: !!ref && ref.id === r.id }, (r.finished ? fmtTime(r.total) : 'сход') + '  ' + fmtDate(r.startedAt))));
    const out = [];
    for (const p of run.passes) {
      const q = ref && ref.passes.find(q => q.lap === p.lap && q.gate === p.gate && !q.missed);
      out.push(h('tr.click', { onclick: () => { if (!p.missed) seek(p.t); } }, h('td.ell', {}, gateLabel(run.gates[p.gate], p.gate, run.circuit, n)), h('td.num', {}, p.missed ? h('span.red', {}, 'пропуск') : fmtTime(p.t)), h('td.num', {}, p.missed ? '' : p.segment.toFixed(3)),
        h('td.num', { class: q && !p.missed ? (p.segment <= q.segment ? 'green' : 'yellow') : '' }, q && !p.missed ? fmtGap(p.segment - q.segment) : Math.round(kmh(p.speed)) || '')));
      if (run.circuit && p.gate === 0 && run.laps[p.lap]) out.push(h('tr.lap', {}, h('td', {}, 'Круг ' + (p.lap + 1)), h('td.num', {}, fmtTime(run.laps[p.lap].time)), h('td', { colspan: 2 }, run.laps[p.lap].valid ? '' : 'не в зачёт')));
    }
    const avg = run.total ? run.distance / run.total : 0;
    fill(side, h('div.pad.stack', {}, h('label.field', {}, 'Сравнить с заездом', pick),
      ref && h('div.dim', {}, h('i.key', { style: 'background:' + A }), 'этот заезд ', h('i.key', { style: 'margin-left:14px;background:' + B }), 'сравнение'),
      run.notes.length > 0 && h('div.note.warn', {}, run.notes.map(x => h('div', {}, x))),
      h('div.kv', {}, h('span', {}, 'Дистанция'), h('b', {}, fmtDist(run.distance)), h('span', {}, 'Средняя скорость'), h('b', {}, Math.round(kmh(avg)) + ' км/ч'), h('span', {}, 'Максимальная'), h('b', {}, Math.round(kmh(run.topSpeed)) + ' км/ч'),
        run.reaction >= 0 && [h('span', {}, 'Реакция на старте'), h('b', {}, run.reaction.toFixed(3) + ' с')], run.falseStarts > 0 && [h('span', {}, 'Фальстарты'), h('b', {}, String(run.falseStarts))],
        h('span', {}, 'Топливо'), h('b', {}, run.fuelUsed.toFixed(2) + ' л'), h('span', {}, 'Новые повреждения'), h('b', {}, (run.damage * 100).toFixed(2) + ' %')),
      (run.stops || []).length > 0 && h('div.stack', { style: 'gap:6px' }, h('h3', {}, 'Пит-стопы'), run.stops.map(p => h('button.item', { onclick: () => seek(p.t) }, h('div', {}, `Круг ${p.lap + 1}`, h('span.num', { style: 'float:right' }, p.seconds.toFixed(1) + ' с')), h('div.dim', {}, [p.litres > 0 && p.litres.toFixed(0) + ' л', p.damage > 0 && 'ремонт ' + p.damage.toFixed(1) + ' %', p.setup && 'настройка ' + p.setup, p.cost > 0 && money(p.cost) + ' €'].filter(Boolean).join(', ') || 'без работ'))))),
      h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Точка'), h('th.num', {}, 'Время'), h('th.num', {}, 'Сектор'), h('th.num', {}, ref ? 'Разница' : 'км/ч'))), h('tbody', {}, out)));
  }
  const keys = e => {
    if (!run || /INPUT|TEXTAREA|SELECT/.test(document.activeElement.tagName) && document.activeElement !== slider) return;
    if (e.code === 'Space') { e.preventDefault(); setPlaying(!playing); }
    else if (document.activeElement !== slider && (e.key === 'ArrowLeft' || e.key === 'ArrowRight')) seek(time + (e.key === 'ArrowLeft' ? -1 : 1));
  };
  document.addEventListener('keydown', keys);
  const observer = new ResizeObserver(() => drawChart()); observer.observe(charts);
  fill(play, playBtn, now, h('div.grow', {}, slider), info, h('select', { style: 'width:78px', 'aria-label': 'Скорость воспроизведения', onchange: e => { speed = +e.target.value; } }, [.25, .5, 1, 2, 4, 8].map(v => h('option', { value: v, selected: v === 1 }, '×' + v))));
  fill(el, headEl, map.el, side, play, charts);
  renderHead();
  const ready = act(async () => { run = await load(id); run.end = run.trace.t[run.trace.t.length - 1]; slider.max = run.end; if (other) ref = await load(other); if (ref) linkRuns(); renderSide(); map.fit(); show(); })();
  return { el, map, live() {}, refresh() { if (run) renderSide(); }, destroy() { document.removeEventListener('keydown', keys); cancelAnimationFrame(raf); playing = false; observer.disconnect(); map.destroy(); }, api: { ready, seek, setRef, setPlaying, state: () => ({ time, run, ref }) } };
}
