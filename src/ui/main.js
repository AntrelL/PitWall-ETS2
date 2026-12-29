// ---- shell -------------------------------------------------------------------------------------
const Views = { driver: ['Пилот', DriverView], race: ['Гонка', RaceView], map: ['Карта', AtlasView], board: ['Телеметрия', BoardView], garage: ['Гараж', GarageView], team: ['Команда', TeamView], tracks: ['Трассы', TracksView], runs: ['Заезды', RunsView], pit: ['Инженер', PitView], radio: ['Рация', RadioView], settings: ['Настройки', SettingsView], panels: ['Панели', PanelsView], panel: [, PanelWindow], replay: [null, ReplayView] };
// The driver sees only what is useful at the wheel, the engineer everything else.
const shownViews = () => Object.keys(Views).filter(k => Views[k][0] && k !== 'panels' && (S.ui && S.ui.role === 'driver' ? ['driver', 'race', 'map', 'radio', 'settings'].includes(k) : k !== 'driver'));
S.log = [];
const connEl = h('div.conn', {}, h('i'), h('span', {}, 'Нет связи'));
const trackSelect = h('select', { 'aria-label': 'Трасса', onchange: act(() => selectTrack(trackSelect.value)) });
const demoBadge = h('span.badge.hidden', {}, 'Демо'), linkBadge = h('span.badge.hidden');

const icon = d => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'svg'), p = document.createElementNS('http://www.w3.org/2000/svg', 'path'); s.setAttribute('viewBox', '0 0 16 16'); s.setAttribute('aria-hidden', 'true'); p.setAttribute('d', d); s.append(p); return s; };
const updateBtn = h('button.primary.hidden', { onclick: act(() => installUpdate()) });
async function installUpdate() {
  if (Draft.dirty && !await ask({ title: 'Обновить сейчас?', text: `Трасса «${Draft.track.name}» не сохранена, изменения пропадут при перезапуске.`, ok: 'Обновить', danger: true })) return;
  await rpc('update.install');
}
function showUpdate(u) {
  S.update = u;
  updateBtn.classList.toggle('hidden', !['available', 'downloading', 'ready'].includes(u.status));
  updateBtn.disabled = u.status === 'downloading';
  setText(updateBtn, u.status === 'downloading' ? 'Обновление…' : 'Обновить');
  updateBtn.title = L('Новая версия ' + u.version);
  if (S.viewName === 'settings') S.view.refresh();
}
on('update', showUpdate);
on('notice', n => toast(n.text));
function showLink(l) {
  const was = S.link; S.link = l;
  linkBadge.classList.toggle('hidden', !(l.remote || l.engineers && l.engineers.length));
  setText(linkBadge, l.remote ? (l.ready && l.delay >= 0 ? 'Пилот, ' + l.delay + ' мс' : 'Пилот') : 'Инженер на связи');
  if (was && was.remote && l.remote && was.ready && !l.ready) toast(l.error || 'Связь с пилотом пропала', { error: true });
  const quick = was && was.remote === l.remote && was.ready === l.ready && was.error === l.error && l.remote;   // only the delay has changed
  if (!l.ready) S.driverPanels = null;
  if ((S.viewName === 'settings' || S.viewName === 'driver') && !quick) S.view.refresh();
  if (S.viewName === 'panels' && !(was && was.ready === l.ready)) S.view.link();
}
on('link', showLink);
on('screens', s => { S.screens = s; if (S.viewName === 'settings' || S.viewName === 'panels') S.view.refresh(); });
on('driverPanels', d => { if (panelTimers.driver) return; const was = JSON.stringify(S.driverPanels); S.driverPanels = d; if (S.viewName === 'panels' && was !== JSON.stringify(d)) S.view.refresh(); });
on('panels', d => { if (d.from === BOOT.id) return; S.panels = d.panels; if (['settings', 'panels', 'panel'].includes(S.viewName)) S.view.refresh(); });

function go(name, params) {
  if (S.view) S.view.destroy();
  // The new section comes from the side where its button is.
  const order = Object.keys(Views), step = S.viewName ? order.indexOf(name) - order.indexOf(S.viewName) : 0;
  $('#view').style.setProperty('--from', (name === 'replay' ? 1 : S.viewName === 'replay' ? -1 : Math.sign(step)) * 14 + 'px');
  S.viewName = name;
  S.view = Views[name][1](params);
  fill($('#view'), S.view.el);
  if (S.live) S.view.live(S.live);
  const page = name === 'replay' ? 'runs' : name, own = name === 'panel' && S.panels.find(p => p.id === S.panelId);
  if (name !== 'panel' || own) rpc('window.page', own ? { page: 'panel:' + own.id, title: own.name } : { page, title: L(Views[page][0]) }).catch(() => {});
  document.querySelectorAll('nav button').forEach(b => b.dataset.view === (name === 'replay' ? 'runs' : name === 'panels' ? 'settings' : name) ? b.setAttribute('aria-current', 'page') : b.removeAttribute('aria-current'));
  moveMark();
}
// The line under the current section slides from button to button.
function moveMark() {
  const b = $('nav button[aria-current]'), m = $('nav .mark');
  if (!b || !m) return;
  m.style.transform = `translateX(${b.offsetLeft}px)`; m.style.width = b.offsetWidth + 'px';
  if (!m.classList.contains('ready')) { m.offsetWidth; m.classList.add('ready'); }
}
const navSize = new ResizeObserver(moveMark);
function updateTop() {
  fill(trackSelect, h('option', { value: '' }, S.tracks.length ? 'Выберите трассу' : 'Трасс пока нет'), S.tracks.map(t => h('option', { value: t.id }, t.name)));
  trackSelect.value = S.selectedTrack || '';
  demoBadge.classList.toggle('hidden', !S.demo);
}
async function selectTrack(id) {
  await rpc('tracks.select', { id });
  S.selectedTrack = id; S.pinnedReference = ''; S.lastRun = null; updateTop();
  if (S.view && S.view.trackChanged) S.view.trackChanged();
}
const clockFormat = () => { Panels.format.h12 = !!(S.ui && S.ui.h12); };
function apply(state) { loadLayers((state.ui || {}).layers); Object.assign(S, state, { hist: [], roads: new Roads(state.roads), live: null, lastRun: null, log: [] }); Draft.track = null; Draft.dirty = false; Draft.undo = []; Draft.redo = []; RunsState.picked.clear(); RunsState.track = ''; World.reset(state.world); clockFormat(); updateTop(); }
const setDemo = act(async on => { apply(await rpc('demo.set', { on })); go('race'); });

const names = { offline: 'Нет связи с игрой', waiting: 'Игра загружается', paused: 'Пауза', live: 'На связи', wrongVersion: 'Обновите плагин' };
on('live', l => {
  if (!S.roads) return;
  if (l.roads) S.roads.add(l.roads);
  S.live = l; if (l.car) glide.push(l.car); pushOthers(l);
  if (l.car && l.connection === 'live') {
    const c = l.car, a = l.state.accel || [0, 0, 0], t = performance.now() / 1000;
    S.hist.push({ t, v: Math.abs(kmh(c.speed)), rpm: c.rpm, limit: l.state.rpmLimit, thr: c.throttle, brk: c.brake, clu: c.clutch, slip: c.slip || 0, gear: c.gear, steer: c.steer, gx: -a[0] / 9.81, gz: a[2] / 9.81 * -1 });
    while (S.hist[0].t < t - HISTORY - 1) S.hist.shift();
  }
  connEl.className = 'conn ' + l.connection; setText(connEl.lastChild, S.link && S.link.remote && !S.link.ready ? 'Нет связи с пилотом' : names[l.connection]);
  if (S.view) S.view.live(l);
});
on('room', r => { S.room = r; if (S.view && S.view.room) S.view.room(); });
on('races', d => { S.races = d.races; if (S.view && S.view.races) S.view.races(); if (d.added) { const r = S.races.find(r => r.id === d.added), own = r && r.rows[r.own]; toast(own && own.finished ? `Гонка закончена, ваше место ${own.place}` : 'Гонка закончена', { action: 'Итог', onaction: () => { TeamState.tab = 'results'; go('team'); } }); } });
on('guide', d => { S.guide = d.path; if (S.view && S.view.map) S.view.map.dirty = true; });
on('race', e => {
  if (e.type === 'phase') return;
  const d = new Date();
  S.log.unshift({ ...e, at: performance.now(), time: `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}` });
  S.log.length = Math.min(S.log.length, 60);
  if (S.view && S.view.log) S.view.log();
});
// Another window has changed something: take the new state over.
on('sync', d => {
  if (d.from === BOOT.id) return;
  const was = S.selectedTrack;
  const { from, ...rest } = d;
  Object.assign(S, rest); updateTop();
  if (rest.ui && rest.ui.layers) { loadLayers(rest.ui.layers); if (S.view && S.view.map) { S.view.map.paintLayers(); S.view.map.dirty = true; } }
  if (was !== S.selectedTrack) { S.lastRun = null; if (S.view && S.view.trackChanged) S.view.trackChanged(); }
  if (rest.ui) { clockFormat(); volume.paint(); Radio.apply().catch(() => {}); }
  if (S.view) S.view.refresh();
});
on('reload', act(async d => { if (d.from === BOOT.id) return; const page = S.viewName === 'replay' ? 'runs' : S.viewName, draft = Draft.dirty ? { ...Draft } : null;
  apply(await rpc('state')); GarageState.data = null;
  if (draft) Object.assign(Draft, draft);                       // an unsaved track survives a lost connection
  go(page); }));
on('roadsCleared', d => { if (d.from !== BOOT.id) { S.roads = new Roads([]); if (S.view) S.view.refresh(); } });
on('runs', d => { S.runs = d.runs; S.lastRun = d.added; if (S.view) S.view.refresh(); });

// The common volume: one for the radio, the signals and the voice.
const volume = (() => {
  const slider = h('input', { type: 'range', min: 0, max: 1, step: .05, oninput: () => { S.ui.volume = +slider.value; paint(); Radio.apply().catch(() => {}); }, onchange: act(() => rpc('ui.set', { volume: S.ui.volume })) });
  const value = h('b.num'), panel = h('div.volume', { hidden: true }, slider, value), button = h('button.quiet.icon', { onclick: () => { panel.hidden = !panel.hidden; paint(); if (!panel.hidden) slider.focus(); } });
  const paint = () => { const v = masterVolume(); slider.value = v; setText(value, Math.round(v * 100) + ' %'); fill(button, icon(v ? 'M2.5 6v4H5l3.5 3V3L5 6zM11 5.5a3.5 3.5 0 0 1 0 5M12.8 3.5a6.2 6.2 0 0 1 0 9' : 'M2.5 6v4H5l3.5 3V3L5 6zM11 6l3.5 4M14.5 6 11 10')); };
  document.addEventListener('pointerdown', e => { if (!panel.hidden && !el.contains(e.target)) panel.hidden = true; });
  document.addEventListener('keydown', e => { if (e.key === 'Escape') panel.hidden = true; });
  const el = h('div.volumebox', {}, button, panel);
  return { el, paint, name() { for (const e of [button, slider]) { e.title = L('Общая громкость'); e.setAttribute('aria-label', L('Общая громкость')); } paint(); } };
})();
function buildTop() {
  document.documentElement.lang = Lang.en ? 'en' : 'ru';
  setText(demoBadge, 'Демо'); trackSelect.setAttribute('aria-label', L('Трасса'));
  fill($('#top'), h('div.brand', {}, 'PitWall'), h('nav', { 'aria-label': 'Разделы' }, shownViews().map(k => h('button', { 'data-view': k, onclick: () => go(k) }, Views[k][0])), h('i.mark')),
    h('div.right', {}, updateBtn, linkBadge, demoBadge, trackSelect, connEl,
      h('div.row', { style: 'gap:2px' }, volume.el, h('button.quiet.icon', { title: 'Открыть этот раздел в новом окне', 'aria-label': 'В новом окне', onclick: act(() => rpc('window.open', { page: S.viewName === 'replay' ? 'runs' : S.viewName })) }, icon('M6 3H3v10h10v-3M9 2.5h4.5V7M13.2 2.8 7.5 8.5')),
        h('button.quiet.icon', { title: 'На весь экран (F11)', 'aria-label': 'На весь экран', onclick: act(() => rpc('window.fullscreen')) }, icon('M2.5 6V2.5H6M10 2.5h3.5V6M13.5 10v3.5H10M6 13.5H2.5V10')))));
  volume.name(); Radio.show(); navSize.disconnect(); navSize.observe($('nav'));
}
on('lang', d => {
  Lang.set(d.lang === 'en'); S.lang = d.lang; buildTop(); updateTop(); showUpdate(S.update); showLink(S.link);
  if (S.viewName !== 'replay') go(S.viewName); else go('runs');
});
async function boot() {
  buildTop();
  document.addEventListener('keydown', e => {
    if (e.key === 'F11') { e.preventDefault(); rpc('window.fullscreen'); }
    if (e.altKey && /^Digit\d$/.test(e.code) && !$('#dialog').open) { e.preventDefault(); const k = S.viewName !== 'panel' && shownViews()[(+e.code[5] || 10) - 1]; if (k) go(k); }
  });
  apply(await rpc('state')); buildTop(); updateTop(); showUpdate(S.update); showLink(S.link);
  // A window with one panel: "panel:<id>"
  const alone = /^panel:([a-z0-9]+)$/.exec(BOOT.page);
  if (alone && !BOOT.main) { S.panelId = alone[1]; document.body.classList.add('alone'); go('panel'); return; }
  go(Views[BOOT.page] && BOOT.page !== 'panel' ? BOOT.page : 'race');
  if (BOOT.main && !S.demo && !S.link.remote && S.game.plugin !== 'installed' && !S.runs.length)
    toast('Плагин ещё не установлен в игру', { action: 'Настроить', onaction: () => go('settings') });
  Radio.apply().catch(e => toast(e.message, { error: true }));
  if (S.selftest && BOOT.main) selftest(S.selftest);
}
boot().catch(e => toast(e.message, { error: true, ms: 60000 }));
