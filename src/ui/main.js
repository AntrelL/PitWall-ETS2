// ---- shell -------------------------------------------------------------------------------------
const Views = { race: ['Гонка', RaceView], tracks: ['Трассы', TracksView], runs: ['Заезды', RunsView], pit: ['Инженер', PitView], profile: ['Профиль', ProfileView], settings: ['Настройки', SettingsView], replay: [null, ReplayView] };
S.log = [];
const connEl = h('div.conn', {}, h('i'), h('span', {}, 'Нет связи'));
const trackSelect = h('select', { 'aria-label': 'Трасса', onchange: act(() => selectTrack(trackSelect.value)) });
const demoBadge = h('span.badge.hidden', {}, 'Демо');

function go(name, params) {
  if (S.view) S.view.destroy();
  S.viewName = name;
  S.view = Views[name][1](params);
  fill($('#view'), S.view.el);
  if (S.live) S.view.live(S.live);
  document.querySelectorAll('nav button').forEach(b => b.dataset.view === (name === 'replay' ? 'runs' : name) ? b.setAttribute('aria-current', 'page') : b.removeAttribute('aria-current'));
}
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
function apply(state) { Object.assign(S, state, { roads: new Roads(state.roads), live: null, lastRun: null, log: [] }); Draft.track = null; Draft.dirty = false; Draft.undo = []; Draft.redo = []; RunsState.picked.clear(); RunsState.track = ''; updateTop(); }
const setDemo = act(async on => { apply(await rpc('demo.set', { on })); go('race'); });

const names = { offline: 'Нет связи с игрой', waiting: 'Игра загружается', paused: 'Пауза', live: 'На связи', wrongVersion: 'Обновите плагин' };
on('live', l => {
  if (!S.roads) return;
  if (l.roads) S.roads.add(l.roads);
  S.live = l;
  connEl.className = 'conn ' + l.connection; connEl.lastChild.textContent = names[l.connection];
  if (S.view) S.view.live(l);
});
on('race', e => {
  if (e.type === 'phase') return;
  const d = new Date();
  S.log.unshift({ ...e, time: `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}` });
  S.log.length = Math.min(S.log.length, 60);
  if (S.view && S.view.log) S.view.log();
});
on('runs', d => { S.runs = d.runs; S.lastRun = d.added; if (S.view) S.view.refresh(); });

async function boot() {
  fill($('#top'), h('div.brand', {}, 'PitWall'), h('nav', { 'aria-label': 'Разделы' }, Object.entries(Views).filter(([, v]) => v[0]).map(([k, v]) => h('button', { 'data-view': k, onclick: () => go(k) }, v[0]))),
    h('div.right', {}, demoBadge, trackSelect, connEl));
  apply(await rpc('state'));
  go('race');
  if (!S.demo && S.game.plugin !== 'installed' && !S.runs.length)
    toast('Плагин ещё не установлен в игру', { action: 'Настроить', onaction: () => go('settings') });
  if (S.selftest) selftest(S.selftest);
}
boot().catch(e => toast(e.message, { error: true, ms: 60000 }));
