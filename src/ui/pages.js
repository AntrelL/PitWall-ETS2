// ---- pit wall engineer --------------------------------------------------------------------
function PitView() {
  const map = new MapView({ follow: true, layers: ['grid', 'compass', 'trail'], draw(m) {
    const t = trackById(S.selectedTrack), l = S.live;
    if (t) { if (MapLayers.tracks) m.track(closedPath(t), sectorTint(t, l)); if (MapLayers.gates) t.gates.forEach((g, i) => m.gate(g, { start: i === 0 && t, label: MapLayers.gateNames && gateLabel(g, i, t.circuit, t.gates.length) })); }
    m.marks();
    if (l && l.target) m.guide(l.target);
    if (l && l.target) m.pin(l.target.x, l.target.z, l.target.name, '#5fb3ff', true);
    m.drivers();
  } });
  map.content = () => { const t = trackById(S.selectedTrack); return t && [...t.path, ...t.gates.map(g => [g.x, g.z])]; };
  map.scale = .55; map.fitted = true;
  const clock = Clock(), sectors = SectorBar(), records = Records(), log = h('div.log.grow', { 'aria-label': 'Журнал' });
  const standard = ['Бокс, бокс', 'Темп хороший', 'Прибавь', 'Береги машину', 'Последний круг', 'Береги топливо', 'Жёлтый флаг', 'Стоп, заезд окончен'].map(L);
  const phrases = h('div.stack');
  let editing = false;
  function renderPhrases() {
    const list = S.ui.phrases || standard, area = h('textarea', { rows: 9, 'aria-label': 'Быстрые сообщения, по одному в строке', value: list.join('\n') });
    fill(phrases, editing ? [area, h('div.row', {}, h('button.primary', { onclick: act(async () => { S.ui.phrases = area.value.split('\n').map(x => x.trim().slice(0, 60)).filter(Boolean).slice(0, 24); await rpc('ui.set', { phrases: S.ui.phrases }); editing = false; renderPhrases(); }) }, 'Сохранить'), h('button', { onclick: () => { editing = false; renderPhrases(); } }, 'Отмена'), h('span.dim', {}, 'По одному сообщению в строке'))]
      : [h('div.phrases', {}, list.map(t => h('button', { onclick: () => sendText(t) }, t))), h('div', {}, h('button.quiet', { onclick: () => { editing = true; renderPhrases(); } }, 'Изменить сообщения'))]);
  }
  renderPhrases();
  const text = h('input', { placeholder: 'Например: бокс в конце круга', maxlength: 60, 'aria-label': 'Сообщение' });
  const sendText = act(async t => { if (!t) return; await rpc('pit.message', { text: t, seconds: 7 }); });
  const hud = h('input', { type: 'checkbox', checked: S.hud, onchange: act(async () => { await rpc('pit.hud', { on: hud.checked }); S.hud = hud.checked; }) });
  const command = (...commands) => act(async () => { await rpc('game.command', { commands }); toast('Команда отправлена в игру'); });
  const time = h('select', { style: 'width:90px', 'aria-label': 'Время' }, Array.from({ length: 24 }, (_, i) => h('option', { value: i, selected: i === 12 }, i + ':00')));
  const world = h('div.card'), stop = h('div.card');
  // Pit stop: the driver saves and leaves for the main menu, the engineer works, the driver loads the game.
  const plan = { car: '', setup: '', install: false, repair: true, fuel: true };
  async function renderStop() {
    try { GarageState.data ||= await rpc('garage.state'); } catch { }
    const cars = GarageState.data ? GarageState.data.cars : [], now = S.live && S.live.state && S.live.state.carId;
    const chooseCar = id => { plan.car = id; plan.setup = ((GarageState.data.setups || {})[id] || {}).active || ''; };
    if (!plan.car && cars.length) chooseCar((cars.find(c => c.id === now) || cars[0]).id);
    const list = plan.car ? ((GarageState.data.setups || {})[plan.car] || {}).setups || [] : [];
    const tick = (key, name) => h('label.check', {}, h('input', { type: 'checkbox', checked: plan[key], onchange: e => { plan[key] = e.target.checked; } }), name);
    fill(stop, h('h2', {}, 'Пит-стоп'), h('p.dim', {}, 'Пилот сохраняется и выходит в главное меню. Нажмите «Выполнить», после этого пилот загружает последнее сохранение.'),
      cars.length > 0 && h('div.row.wrap', {}, h('select', { 'aria-label': 'Машина', onchange: e => { chooseCar(e.target.value); renderStop(); } }, cars.map(c => h('option', { value: c.id, selected: c.id === plan.car }, c.name))),
        h('select', { 'aria-label': 'Настройка', onchange: e => { plan.setup = e.target.value; } }, h('option', { value: '', selected: !plan.setup }, 'Заводская'), list.map(s => h('option', { value: s.id, selected: s.id === plan.setup }, s.name)))),
      h('div.row.wrap', {}, cars.length > 0 && tick('install', 'Поставить настройку'), tick('repair', 'Ремонт'), tick('fuel', 'Полный бак'), h('button.primary', { onclick: act(async () => { if (!plan.install && !plan.repair && !plan.fuel) throw new Error('Отметьте, что сделать'); const r = await rpc('pit.service', { ...plan, car: plan.install ? plan.car : '' }); GarageState.data = null; renderStop(); toast(r.save ? `Готово. Пилот может загружать сохранение «${r.save}»` : 'Готово. Пилот может загружать игру', { ms: 8000 }); }) }, 'Выполнить')));
  }
  renderStop();
  function render() {
    const g = S.game;
    fill(world, h('h2', {}, 'Мир игры'),
      h('p.dim', {}, 'Команды вводятся в консоль игры: у пилота её окно на секунду выходит вперёд. Отправляйте их, когда машина стоит.'),
      !g.console ? h('div.note.warn.row', {}, h('span.grow', {}, g.hasConfig ? S.link.remote ? 'Консоль игры выключена. Её включают в PitWall на компьютере пилота.' : 'Консоль игры выключена.' : 'Игра ещё ни разу не запускалась, файла настроек нет.'), g.hasConfig && !S.link.remote && h('button', { onclick: act(async () => { S.game = await rpc('game.configure', { console: true }); render(); toast('Консоль включена. Запустите игру'); }) }, 'Включить консоль')) : !S.link.remote && h('div.row.wrap', {}, h('span.green.grow', {}, 'Консоль и режим разработчика включены.'), h('button.quiet', { onclick: act(async () => { S.game = await rpc('game.configure', { console: false }); render(); toast('Консоль выключена'); }) }, 'Выключить консоль')),
      h('div.worldrow', {}, h('span.dim', {}, 'Время'), h('div.row.wrap', {}, time, h('button', { disabled: !g.console, onclick: () => command(`g_set_time ${time.value} 0`)() }, 'Установить'), [['Рассвет', 6], ['Полдень', 12], ['Закат', 19], ['Ночь', 0]].map(([n, v]) => h('button', { disabled: !g.console, onclick: command(`g_set_time ${v} 0`) }, n)))),
      h('div.worldrow', {}, h('span.dim', {}, 'Погода'), h('div.row.wrap', {}, h('button', { disabled: !g.console, onclick: command('g_set_weather 0') }, 'Ясно'), h('button', { disabled: !g.console, onclick: command('g_set_weather 1') }, 'Дождь'))),
      h('div.worldrow', {}, h('span.dim', {}, 'Дорога'), h('div.row.wrap', {}, h('button', { disabled: !g.console, onclick: command('g_traffic 0', 'g_police 0', 'g_fatigue 0') }, 'Гоночный режим: без трафика, штрафов и усталости'), h('button', { disabled: !g.console, onclick: command('g_traffic 1', 'g_police 1', 'g_fatigue 1') }, 'Обычный режим'))),
      h('div.worldrow', {}, h('span.dim', {}, 'Трафик'), h('div.row.wrap', {}, h('button', { disabled: !g.console, onclick: command('g_traffic 0') }, 'Выключить трафик'), h('button', { disabled: !g.console, onclick: command('g_traffic 1') }, 'Включить трафик'))),
      // The slider of the game shows 0.5 as 100 %.
      h('div.worldrow', {}, h('span.dim', {}, 'Устойчивость'), h('div.row.wrap', {}, [100, 120, 130, 140, 150, 160, 200].map(v => h('button', { disabled: !g.console, onclick: command('g_truck_stability ' + v / 200) }, v + ' %')))),
      h('p.dim', {}, 'Чем устойчивость ниже, тем легче машина переворачивается, чем выше, тем охотнее скользит.'));
  }
  render();
  const refreshLog = () => fill(log, S.log.length ? S.log.map(logRow) : 'Здесь появятся события заезда и отправленные сообщения.');
  refreshLog();
  const el = h('div.pit', {}, h('div.pitwork.scroll', {},
      h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Сообщения пилоту'), h('label.check', { hidden: !S.hudAvailable, title: 'Игра должна работать в окне без рамки' }, hud, 'HUD поверх игры')),
        h('form.row', { onsubmit: e => { e.preventDefault(); sendText(text.value.trim()); text.value = ''; } }, text, h('button.primary', {}, 'Отправить')), phrases),
      stop, world, h('div.card.grow', {}, h('h2', {}, 'Журнал'), log)),
    h('div.pitlive', {}, h('div.panel.pad.stack', {}, clock.el, sectors.el), records.el, map.el));
  return { el, map, live(l) { clock.update(l); sectors.update(l); records.update(l); map.dirty = true; }, log: refreshLog, trackChanged() { map.dirty = true; }, refresh() { hud.checked = S.hud; render(); if (!editing) renderPhrases(); }, destroy: () => map.destroy() };
}

// ---- money and level -------------------------------------------------------------------------
function profileCards() {
  const body = h('div', { style: 'display:contents' });
  let data = null, path = '';
  const age = m => m < 60 ? plural(m, 'минуту', 'минуты', 'минут') + ' назад' : m < 1440 ? plural(Math.floor(m / 60), 'час', 'часа', 'часов') + ' назад' : plural(Math.floor(m / 1440), 'день', 'дня', 'дней') + ' назад';
  const load = act(async () => { data = await rpc('saves.list'); S.game = await rpc('game.state'); render(); });
  function render() {
    const g = S.game, all = data.profiles.flatMap(p => p.saves.map(s => ({ ...s, profile: p }))).sort((a, b) => a.ageMinutes - b.ageMinutes), text = all.filter(s => s.text);
    const cur = text.find(s => s.path === path) || text[0]; path = cur ? cur.path : '';
    const money = h('input', { type: 'number', min: 0, max: 999999999999, value: cur && cur.money != null ? cur.money : '' }), level = h('input', { type: 'number', min: 0, max: 1000, value: cur && cur.level != null ? cur.level : '' });
    fill(body, h('div.card', {}, h('h2', {}, 'Деньги и уровень'), h('p.dim', {}, 'Меняет одиночное сохранение. Перед записью рядом создаётся резервная копия.'),
      data.running && h('div.note.warn', {}, 'Игра запущена. Выйдите в главное меню или закройте её, иначе она может перезаписать сохранение.'),
      cur ? [h('div', {}, h('b', {}, `${cur.profile.name}: ${cur.folder}`), h('span.dim', {}, ', ' + age(cur.ageMinutes))),
        cur.profile.steamCloud && h('div.note.warn', {}, 'Профиль хранится в Steam Cloud: Steam может вернуть старую версию. Надёжнее отключить облако для этого профиля в игре.'),
        h('div.row', {}, h('label.field.grow', {}, 'Деньги, €', money), h('label.field.grow', {}, 'Уровень', level)),
        h('div.row.wrap', {}, h('button.primary', { onclick: act(async () => { const num = e => e.value === '' ? null : Math.round(+e.value); data.profiles = await rpc('saves.apply', { path, money: num(money), level: num(level) === cur.level ? null : num(level) }); render(); toast('Готово. Загрузите это сохранение в игре'); }) }, 'Записать'),
          [1e6, 1e7, 1e8].map(v => h('button', { onclick: () => { money.value = v; } }, (v / 1e6) + ' млн €')))]
        : h('p', {}, data.profiles.length ? 'Подходящих сохранений нет: все в двоичном формате. Включите текстовый и сохраните игру ещё раз.' : 'Профили игры не найдены. Запустите игру и создайте профиль.')),
      h('div.card', {}, h('h2', {}, 'Формат сохранений'), h('p.dim', {}, g.textSaves ? 'Текстовый формат включён. Каждое новое сохранение можно изменить, старые двоичные нужно сохранить заново.' : 'Чтобы сохранения можно было менять, игра должна писать их текстом. Включите формат, запустите игру и сохранитесь.'),
        h('div.row', {}, !g.textSaves && h('button', { disabled: !g.hasConfig, onclick: act(async () => { S.game = await rpc('game.configure', { textSaves: true }); render(); toast('Готово. Сохранитесь в игре и вернитесь сюда'); }) }, 'Включить текстовый формат'), h('button', { onclick: load }, 'Обновить список'))),
      h('div.card.flush', {}, h('h2', {}, 'Сохранения'), all.length ? h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Профиль'), h('th', {}, 'Сохранение'), h('th', {}, 'Когда'), h('th.num', {}, 'Деньги'), h('th.num', {}, 'Уровень'))),
        h('tbody', {}, all.map(s => h('tr', { class: !s.text ? 'next' : 'click' + (s.path === path ? ' sel' : ''), onclick: () => { if (s.text) { path = s.path; render(); } } }, h('td.ell', {}, s.profile.name), h('td.ell', {}, s.folder), h('td', {}, age(s.ageMinutes)), h('td.num', {}, s.text && s.money != null ? s.money.toLocaleString(Lang.en ? 'en' : 'ru') + ' €' : ''), h('td.num', {}, s.text ? String(s.level ?? '') : 'двоичное')))))
        : h('p.dim', {}, 'Сохранений нет. Установите игру, создайте профиль и сохранитесь: сохранения появятся в этой таблице.')));
  }
  load();
  return body;
}

// ---- settings -----------------------------------------------------------------------------------
function updateBlock() {
  const u = S.update || { status: 'idle' }, install = act(installUpdate);
  const line = { idle: 'Проверка ещё не выполнялась.', checking: 'Проверка…', upToDate: 'Установлена последняя версия.', available: `Доступна версия ${u.version}.`, downloading: `Загрузка версии ${u.version}…`, ready: 'Обновление загружено, требуется перезапуск.', failed: u.error }[u.status];
  return [h('div', { class: u.status === 'failed' ? 'yellow' : '' }, line), u.notes && ['available', 'ready'].includes(u.status) && h('div.notes', {}, u.notes),
    h('div.row', {}, (u.status === 'available' || u.status === 'ready' || u.status === 'failed' && u.version) && h('button.primary', { onclick: install }, 'Обновить до ' + u.version), h('button', { disabled: u.status === 'checking' || u.status === 'downloading', onclick: act(() => rpc('update.check')) }, 'Проверить'), h('span.dim', {}, 'Текущая версия: ' + S.version))];
}

// The driver and the engineer on different computers.
const copyText = (text, done) => { const e = h('input', { value: text }); document.body.append(e); e.select(); document.execCommand('copy'); e.remove(); toast(done); };
function linkBlock() {
  const l = S.link, listen = mode => act(() => rpc('link.listen', { mode }));
  const invite = h('input', { placeholder: '192.168.0.5:47800 ABCD-EFGH-JKLM', 'aria-label': 'Приглашение пилота', value: l.remote ? l.invite : '', disabled: l.remote });
  const copy = text => copyText(text, 'Приглашение скопировано');
  return h('div.card', {}, h('h2', {}, 'Пилот и инженер на разных компьютерах'),
    h('p.dim', {}, 'Пилот открывает доступ и отправляет приглашение, инженер вставляет его у себя. Время, запись и HUD остаются у пилота, поэтому обрыв связи не портит заезд.'),
    h('b', {}, 'Я инженер'),
    h('form.row', { onsubmit: act(async e => { e.preventDefault(); if (!l.remote) await rpc('link.connect', { invite: invite.value }); }) }, invite, l.remote ? h('button', { type: 'button', onclick: listen('off') }, 'Отключиться') : h('button.primary', {}, 'Подключиться')),
    l.remote && h('div', { class: l.ready ? 'green' : 'yellow' }, l.ready ? 'Пилот на связи.' : l.error || 'Подключение…'),
    !l.remote && [h('b', {}, 'Я пилот'),
      h('div.row.wrap', {}, h('span.dim', {}, 'Доступ для инженера'), [['off', 'Выключен'], ['pc', 'Только этот компьютер'], ['net', 'По сети']].map(([m, n]) => h('button', { 'aria-pressed': String(l.listen === m), onclick: listen(m) }, n))),
      l.invites.map(i => h('div.row', {}, h('code.grow.ell', {}, i), h('button', { onclick: () => copy(i) }, 'Скопировать'))),
      l.listen === 'net' && h('p.dim', {}, 'Windows запросит доступ к сети, разрешите его. Если инженер в другой сети, нужен проброс порта на роутере или общая VPN.'),
      l.listen !== 'off' && h('div.row.wrap', {}, h('span', { class: l.engineers.length ? 'green' : 'dim' }, l.engineers.length ? 'Подключены: ' + l.engineers.join(', ') : 'Инженер не подключён.'), h('button', { title: 'Старые приглашения перестанут работать', onclick: act(() => rpc('link.listen', { mode: l.listen, newKey: true })) }, 'Сменить ключ')),
      h('div', {}, h('button', { onclick: act(() => rpc('link.test')) }, 'Открыть окно инженера на этом компьютере'))]);
}

// The driver's own screen: is everything ready, the invitation and the talk button. Nothing else is needed at the wheel.
function DriverView() {
  const steps = h('div.card'), side = h('div.r-side'); let key = '';
  const step = (state, name, text, ...actions) => h('div.step.' + state, {}, h('i'), h('div', {}, h('b', {}, name), h('span.dim', {}, text)), h('div.row', {}, actions));
  const freq = h('b.num', { style: 'font-size:22px' }), state = h('span.dim'), talk = h('button.r-talk', { onpointerdown: e => { if (e.button) return; talk.setPointerCapture(e.pointerId); Radio.press(); }, onpointerup: () => Radio.release(), onpointercancel: () => Radio.release() }, 'Говорить');
  const radioOn = act(async () => { S.ui.radio = { ...radioSet(), on: !radioSet().on }; await rpc('ui.set', { radio: S.ui.radio }); await Radio.apply(); render(); });
  const log = h('div.log', { 'aria-label': 'Журнал' }), refreshLog = () => fill(log, S.log.map(logRow));
  function paint() { const s = Radio.here ? Radio.state : 'off'; side.dataset.state = s; setText(state, RadioNames[s]); setText(freq, radioMhz(radioSet()).toFixed(4) + ' МГц'); talk.disabled = s === 'off'; }
  function render() {
    const g = S.game, l = S.link, c = S.live ? S.live.connection : 'offline', r = radioSet(), invites = l.invites || [], people = l.engineers || [];
    key = [c, g.plugin, JSON.stringify(l), r.on, r.keyName].join('|');
    fill(steps, h('h2', {}, 'Готовность к выезду'),
      step(g.plugin === 'installed' ? 'ok' : 'warn', 'Плагин в игре', { noGame: 'Сначала укажите папку игры', missing: 'Не установлен', outdated: 'Установлена другая версия', installed: 'Установлен' }[g.plugin],
        g.plugin === 'noGame' ? h('button', { onclick: () => go('settings') }, 'Указать папку') : g.plugin !== 'installed' && h('button.primary', { onclick: act(async () => { S.game = await rpc('game.installPlugin'); render(); toast('Плагин установлен. Перезапустите игру'); }) }, 'Установить')),
      step(c === 'live' ? 'ok' : 'warn', 'Игра', { offline: 'Не запущена', waiting: 'Загружается', paused: 'На паузе', live: 'На связи', wrongVersion: 'Обновите плагин' }[c]),
      step(l.listen === 'net' || l.listen === 'pc' ? 'ok' : 'warn', 'Доступ для инженера', l.listen === 'net' ? 'Открыт по сети' : l.listen === 'pc' ? 'Только этот компьютер' : 'Закрыт', h('button' + (l.listen === 'off' ? '.primary' : ''), { onclick: act(() => rpc('link.listen', { mode: l.listen === 'off' ? 'net' : 'off' })) }, l.listen === 'off' ? 'Открыть' : 'Закрыть')),
      step(people.length ? 'ok' : 'warn', 'Инженер', people.length ? 'Подключён: ' + people.join(', ') : 'Не подключён'),
      step(r.on ? 'ok' : 'off', 'Рация', r.on ? 'Кнопка передачи: ' + (r.keyName || 'не назначена') : 'Выключена', h('button', { onclick: radioOn }, r.on ? 'Выключить' : 'Включить'), h('button', { onclick: () => go('radio') }, 'Настроить')),
      invites.length > 0 && h('div.stack', { style: 'gap:8px' }, h('h3', {}, 'Приглашение для инженера'), invites.map(i => h('div.row', {}, h('code.grow.ell', {}, i), h('button', { onclick: () => copyText(i, 'Приглашение скопировано') }, 'Скопировать')))));
    fill(side, h('div.card', {}, h('div.row.between', {}, freq, state), talk, h('p.dim', {}, 'Удерживайте кнопку, пока говорите. В игре работает назначенная клавиша или кнопка руля.')),
      h('div.card', {}, h('h2', {}, 'Во время заезда'), h('p.dim', {}, 'Программу можно свернуть: рация, сигналы старта и запись продолжают работать.'), h('label.check', { hidden: !S.hudAvailable, title: 'Игра должна работать в окне без рамки' }, h('input', { type: 'checkbox', checked: S.hud, onchange: act(async e => { const on = e.target.checked; await rpc('pit.hud', { on }); S.hud = on; }) }), 'HUD поверх игры')));
    side.append(h('div.card', {}, h('h2', {}, 'Журнал'), log, logLine())); refreshLog();
    paint();
  }
  Radio.views.add(paint); render(); if (!S.link.remote) rpc('game.state').then(g => { S.game = g; render(); }, () => {});
  return { el: h('div.page', {}, h('div.driver', {}, steps, side)), live(l) { if (key.split('|')[0] !== l.connection) render(); }, log: refreshLog, refresh() { if (!side.contains(document.activeElement)) render(); }, destroy() { Radio.views.delete(paint); } };
}

function SettingsView() {
  const body = h('div', { style: 'display:contents' });
  let screens = null;
  const second = h('select', { 'aria-label': 'Раздел на втором мониторе', style: 'width:180px' }, shownViews().map(k => h('option', { value: k, selected: k === 'board' }, Views[k][0])));
  const loadScreens = () => rpc('window.list').then(x => { screens = x; render(); }, () => {});
  const set = f => act(async () => { S.game = await f(); render(); });
  const timing = h('p.dim');
  const measure = () => rpc('game.timing').then(t => {
    const bad = t.frames >= 300 && t.errorMs > 2, n = (v, k) => v.toFixed(k).replace('.', Lang.en ? '.' : ',');
    timing.className = bad ? 'yellow' : 'dim';
    const e = n(Math.max(t.errorMs, .1), 1), f = n(t.frameMs, 1);
    setText(timing, t.frames < 300 ? 'Точность хронометража измеряется при равномерном движении быстрее 40 км/ч.' : bad ? `Точность хронометража: ±${e} мс, кадр ${f} мс. Положение и время из игры не согласованы.` : `Точность хронометража: ±${e} мс, кадр ${f} мс.`);
  }, () => {});
  const timer = S.link.remote ? 0 : setInterval(measure, 2000); if (timer) measure();
  function render() {
    const g = S.game, path = h('input', { value: g.path || '', placeholder: 'Папка, в которой лежит bin\\win_x64\\eurotrucks2.exe' });
    const save = p => rpc('game.setPath', { path: p });
    const status = { noGame: 'Сначала укажите папку игры.', missing: 'Плагин не установлен.', outdated: 'В игре установлена другая версия плагина, требуется обновление.', installed: 'Плагин установлен.' }[g.plugin];
    fill(body, !S.link.remote && h('div.card', {}, h('h2', {}, 'Игра'), h('div.row', {}, path, h('button', { onclick: set(() => save(path.value.trim())) }, 'Применить'), h('button', { onclick: act(async () => { const p = await rpc('game.browse'); if (p) { S.game = await save(p); render(); } }) }, 'Обзор'), h('button', { onclick: act(async () => { const p = await rpc('game.detect'); if (!p) throw new Error('В библиотеках Steam игра не найдена, укажите папку вручную'); S.game = await save(p); render(); }) }, 'Найти')),
      h('div.row.wrap', {}, h('span', { class: g.plugin === 'installed' ? 'green' : 'yellow' }, status), g.plugin !== 'noGame' && g.plugin !== 'installed' && h('button.primary', { onclick: act(async () => { S.game = await rpc('game.installPlugin'); render(); toast('Плагин установлен. Перезапустите игру'); }) }, g.plugin === 'outdated' ? 'Обновить плагин' : 'Установить плагин'), (g.plugin === 'installed' || g.plugin === 'outdated') && h('button', { onclick: set(() => rpc('game.removePlugin')) }, 'Удалить плагин')),
      g.plugin !== 'noGame' && h('div.row.wrap', {}, h('span', { class: g.mods ? 'green' : 'yellow' }, g.mods ? 'Моды PitWall установлены.' : 'Моды PitWall не установлены.'), h('button', { class: g.mods ? '' : 'primary', onclick: act(async () => { await rpc('garage.install'); S.game = await rpc('game.state'); render(); toast('Готово. Включите «PitWall Setup» в менеджере модов и поставьте выше машин', { ms: 8000 }); }) }, g.mods ? 'Обновить моды' : 'Установить моды')),
      h('p.dim', {}, 'При первом запуске игра спросит о сторонних дополнениях SDK. Ответьте «ОК».'), timing),
      h('div.card', {}, h('h2', {}, 'Роль этого компьютера'), h('div.row.wrap', {}, [['engineer', 'Инженер'], ['driver', 'Пилот']].map(([id, n]) => h('button', { 'aria-pressed': String((S.ui.role || 'engineer') === id), onclick: act(async () => { S.ui.role = id; await rpc('ui.set', { role: id }); buildTop(); go(id === 'driver' ? 'driver' : 'settings'); }) }, n))),
        h('p.dim', {}, 'У пилота остаются только нужные разделы и экран готовности с приглашением и рацией.')),
      linkBlock(),
      panelsBlock(),
      screensBlock(),
      h('div.card', {}, h('h2', {}, 'Экраны'), h('p.dim', {}, 'Любой раздел можно открыть в отдельном окне кнопкой в верхней панели. Расположение окон запоминается.'),
        screens && h('div.monitors', {}, screens.monitors.map((m, i) => h('div.monitor', { style: `aspect-ratio:${m.w}/${m.h}` }, h('b.num', {}, `${m.w} × ${m.h}`), h('span.dim', {}, i ? 'второе окно' : 'главное окно')))),
        screens && screens.monitors.length > 1 ? h('div.row.wrap', {}, h('button.primary', { onclick: act(async () => { await rpc('window.arrange', { page: second.value }); loadScreens(); }) }, 'Расставить окна'), h('span.dim', {}, 'на втором мониторе'), second) : h('p.dim', {}, BOOT.os === 'linux' ? 'Откройте раздел в новом окне и перетащите его на нужный монитор.' : 'Сейчас подключён один монитор.'),
        h('label.check', { title: 'Шкалы, графики и записи остаются точными' }, h('input', { type: 'checkbox', checked: S.ui.calm !== false, onchange: act(async e => { S.ui.calm = e.target.checked; await rpc('ui.set', { calm: S.ui.calm }); }) }), 'Сглаживать проценты педалей и руля')),
      h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Язык'), h('div.row', {}, [['ru', 'Русский'], ['en', 'English']].map(([id, n]) => h('button', { 'aria-pressed': String(Lang.en === (id === 'en')), onclick: act(() => rpc('lang.set', { lang: id })) }, n)))),
        h('div.row.between', {}, h('h2', {}, 'Часы'), h('div.row', {}, [[false, '24 часа'], [true, '12 часов']].map(([on, n]) => h('button', { 'aria-pressed': String(!!S.ui.h12 === on), onclick: act(async () => { S.ui.h12 = on; clockFormat(); await rpc('ui.set', { h12: on }); render(); }) }, n))))),
      h('div.card', {}, h('h2', {}, 'Обновления'), updateBlock()),
      !S.link.remote && h('div.card', {}, h('h2', {}, 'Демо-режим'), h('p.dim', {}, 'Виртуальный пилот ездит по встроенной трассе. Данные демо хранятся отдельно от настоящих.'), h('div', {}, h('button', { onclick: () => setDemo(!S.demo) }, S.demo ? 'Выключить демо' : 'Включить демо'))),
      h('div.card', {}, h('h2', {}, 'Карта дорог'), h('p.dim', {}, ({ ready: `Дороги игры прочитаны из её файлов вместе с DLC, кусков: ${S.world && S.world.roads}.`, reading: 'Чтение дорог из файлов игры, это займёт несколько секунд.', failed: 'Не удалось прочитать дороги из файлов игры. Возможно, её новая версия хранит карту иначе.' })[(S.world || {}).status] || 'Дороги игры появятся, когда будет указана её папка.'), h('p.dim', {}, `Проеханные дороги записываются во время езды и подходят для любых модов карт. Точек сейчас: ${S.roads.count}.`), h('div', {}, h('button.danger', { disabled: !S.roads.count, onclick: act(async () => { if (await ask({ title: 'Стереть проеханные дороги?', text: 'Её придётся проехать заново. Трассы и заезды останутся.', ok: 'Стереть', danger: true })) { await rpc('roads.clear'); S.roads = new Roads([]); render(); } }) }, 'Стереть карту'))),
      h('div.card', {}, h('h2', {}, 'О программе'), h('p.dim', {}, `Версия ${S.version}. Данные: ${S.dataDir}`)));
  }
  render();
  loadScreens();
  rpc('game.state').then(g => { S.game = g; render(); }, () => {});
  return { el: h('div.page', {}, h('div.masonry', {}, body, !S.link.remote && profileCards())), live() {}, refresh: render, destroy() { clearInterval(timer); } };
}
