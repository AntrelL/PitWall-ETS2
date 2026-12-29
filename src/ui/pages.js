// ---- pit wall engineer --------------------------------------------------------------------
function PitView() {
  const text = h('input', { placeholder: 'Например: бокс в конце круга', maxlength: 60, 'aria-label': 'Сообщение' });
  const sendText = act(async t => { if (!t) return; await rpc('pit.message', { text: t, seconds: 7 }); toast('Показано гонщику: ' + t); });
  const hud = h('input', { type: 'checkbox', checked: S.hud, onchange: act(async () => { await rpc('pit.hud', { on: hud.checked }); S.hud = hud.checked; }) });
  const command = (...commands) => act(async () => { await rpc('game.command', { commands }); toast('Команда отправлена в игру'); });
  const time = h('select', { style: 'width:90px', 'aria-label': 'Время' }, Array.from({ length: 24 }, (_, i) => h('option', { value: i, selected: i === 12 }, i + ':00')));
  const world = h('div.section');
  function render() {
    const g = S.game;
    fill(world, h('h2', {}, 'Мир игры'),
      h('p.dim', {}, 'Команды вводятся в консоль игры на этом компьютере: окно игры на секунду выходит вперёд. Отправляйте их, когда машина стоит.'),
      !g.console ? h('div.note.warn.row', {}, h('span.grow', {}, g.hasConfig ? 'Консоль игры выключена.' : 'Игра ещё ни разу не запускалась, файла настроек нет.'), g.hasConfig && h('button', { onclick: act(async () => { S.game = await rpc('game.configure', { console: true }); render(); toast('Консоль включена. Запустите игру'); }) }, 'Включить консоль')) : null,
      h('div.row.wrap', {}, h('span.dim', { style: 'width:90px' }, 'Время'), time, h('button', { disabled: !g.console, onclick: () => command(`g_set_time ${time.value} 0`)() }, 'Установить'), [['Рассвет', 6], ['Полдень', 12], ['Закат', 19], ['Ночь', 0]].map(([n, v]) => h('button', { disabled: !g.console, onclick: command(`g_set_time ${v} 0`) }, n))),
      h('div.row.wrap', {}, h('span.dim', { style: 'width:90px' }, 'Погода'), h('button', { disabled: !g.console, onclick: command('g_set_weather 0') }, 'Ясно'), h('button', { disabled: !g.console, onclick: command('g_set_weather 1') }, 'Дождь')),
      h('div.row.wrap', {}, h('span.dim', { style: 'width:90px' }, 'Дорога'), h('button', { disabled: !g.console, onclick: command('g_traffic 0', 'g_police 0', 'g_fatigue 0') }, 'Гоночный режим: без трафика, штрафов и усталости'), h('button', { disabled: !g.console, onclick: command('g_traffic 1', 'g_police 1', 'g_fatigue 1') }, 'Вернуть как было')));
  }
  render();
  const el = h('div.page', {}, h('div.stack', {},
    h('div.section', {}, h('h2', {}, 'Связь с гонщиком'), h('label.check', {}, hud, 'Показывать HUD поверх игры'),
      h('p.dim', {}, 'HUD ведёт к старту, показывает светофор, время, отставание и направление на следующую точку. Игра должна работать в окне без рамки.'),
      h('form.row', { onsubmit: e => { e.preventDefault(); sendText(text.value.trim()); text.value = ''; } }, text, h('button.primary', {}, 'Отправить')),
      h('div.row.wrap', {}, ['Бокс, бокс', 'Темп хороший', 'Прибавь', 'Береги машину', 'Последний круг', 'Стоп, заезд окончен'].map(t => h('button', { onclick: () => sendText(t) }, t)))),
    world,
    h('div.section', {}, h('h2', {}, 'Настройки машины'), h('p.dim', {}, 'Менять двигатель, коробку и подвеску на ходу пока нельзя: официальный SDK игры открыт только на чтение, а моды она читает при запуске. Что для этого нужно, описано в docs/LIVE-TUNING.md.'))));
  return { el, live() {}, refresh: render, destroy() {} };
}

// ---- money and level -------------------------------------------------------------------------
function ProfileView() {
  const body = h('div.stack', { style: 'gap:28px' });
  let data = null, path = '';
  const age = m => m < 60 ? plural(m, 'минуту', 'минуты', 'минут') + ' назад' : m < 1440 ? plural(Math.floor(m / 60), 'час', 'часа', 'часов') + ' назад' : plural(Math.floor(m / 1440), 'день', 'дня', 'дней') + ' назад';
  const load = act(async () => { data = await rpc('saves.list'); S.game = await rpc('game.state'); render(); });
  function render() {
    const g = S.game, text = data.profiles.flatMap(p => p.saves.filter(s => s.text).map(s => ({ ...s, profile: p })));
    const cur = text.find(s => s.path === path) || text[0]; path = cur ? cur.path : '';
    const money = h('input', { type: 'number', min: 0, max: 999999999999, value: cur && cur.money != null ? cur.money : '' }), level = h('input', { type: 'number', min: 0, max: 1000, value: cur && cur.level != null ? cur.level : '' });
    fill(body, h('div.section', {}, h('h2', {}, 'Деньги и уровень'), h('p.dim', {}, 'Меняет одиночное сохранение. Перед записью рядом создаётся резервная копия.'),
      data.running && h('div.note.warn', {}, 'Игра запущена. Выйдите в главное меню или закройте её, иначе она может перезаписать сохранение.'),
      cur ? [h('label.field', {}, 'Сохранение', h('select', { onchange: e => { path = e.target.value; render(); } }, text.map(s => h('option', { value: s.path, selected: s.path === path }, `${s.profile.name}: ${s.folder}, ${age(s.ageMinutes)}`)))),
        cur.profile.steamCloud && h('div.note.warn', {}, 'Профиль хранится в Steam Cloud: Steam может вернуть старую версию. Надёжнее отключить облако для этого профиля в игре.'),
        h('div.row', {}, h('label.field.grow', {}, 'Деньги, €', money), h('label.field.grow', {}, 'Уровень', level)),
        h('div.row.wrap', {}, h('button.primary', { onclick: act(async () => { const num = e => e.value === '' ? null : Math.round(+e.value); data.profiles = await rpc('saves.apply', { path, money: num(money), level: num(level) === cur.level ? null : num(level) }); render(); toast('Готово. Загрузите это сохранение в игре'); }) }, 'Записать'),
          [1e6, 1e7, 1e8].map(v => h('button', { onclick: () => { money.value = v; } }, (v / 1e6) + ' млн €')))]
        : h('p', {}, data.profiles.length ? 'Подходящих сохранений нет: они в зашифрованном формате.' : 'Профили игры не найдены. Запустите игру и создайте профиль.')),
      h('div.section', {}, h('h2', {}, 'Формат сохранений'), h('p.dim', {}, g.textSaves ? 'Текстовый формат включён. Каждое новое сохранение можно изменить.' : 'Чтобы сохранения можно было менять, игра должна писать их текстом. Включите формат, запустите игру и сохранитесь.'),
        h('div.row', {}, !g.textSaves && h('button', { disabled: !g.hasConfig, onclick: act(async () => { S.game = await rpc('game.configure', { textSaves: true }); render(); toast('Готово. Сохранитесь в игре и вернитесь сюда'); }) }, 'Включить текстовый формат'), h('button', { onclick: load }, 'Обновить список'))));
  }
  load();
  return { el: h('div.page', {}, body), live() {}, refresh() {}, destroy() {} };
}

// ---- settings -----------------------------------------------------------------------------------
function SettingsView() {
  const body = h('div.stack', { style: 'gap:28px' });
  const set = f => act(async () => { S.game = await f(); render(); });
  function render() {
    const g = S.game, path = h('input', { value: g.path || '', placeholder: 'Папка, в которой лежит bin\\win_x64\\eurotrucks2.exe' });
    const save = p => rpc('game.setPath', { path: p });
    const status = { noGame: 'Сначала укажите папку игры.', missing: 'Плагин не установлен.', outdated: 'В игре стоит другая версия плагина, её нужно обновить.', installed: 'Плагин установлен.' }[g.plugin];
    fill(body, h('div.section', {}, h('h2', {}, 'Игра'), h('div.row', {}, path, h('button', { onclick: set(() => save(path.value.trim())) }, 'Применить'), h('button', { onclick: act(async () => { const p = await rpc('game.browse'); if (p) { S.game = await save(p); render(); } }) }, 'Обзор'), h('button', { onclick: act(async () => { const p = await rpc('game.detect'); if (!p) throw new Error('В библиотеках Steam игра не найдена, укажите папку вручную'); S.game = await save(p); render(); }) }, 'Найти')),
      h('div.row.wrap', {}, h('span', { class: g.plugin === 'installed' ? 'green' : 'yellow' }, status), g.plugin !== 'noGame' && g.plugin !== 'installed' && h('button.primary', { onclick: act(async () => { S.game = await rpc('game.installPlugin'); render(); toast('Плагин установлен. Перезапустите игру'); }) }, g.plugin === 'outdated' ? 'Обновить плагин' : 'Установить плагин'), (g.plugin === 'installed' || g.plugin === 'outdated') && h('button', { onclick: set(() => rpc('game.removePlugin')) }, 'Удалить плагин')),
      h('p.dim', {}, 'При первом запуске игра спросит о сторонних дополнениях SDK. Ответьте «ОК».')),
      h('div.section', {}, h('h2', {}, 'Демо-режим'), h('p.dim', {}, 'Виртуальный гонщик ездит по встроенной трассе. Данные демо хранятся отдельно от настоящих.'), h('div', {}, h('button', { onclick: () => setDemo(!S.demo) }, S.demo ? 'Выключить демо' : 'Включить демо'))),
      h('div.section', {}, h('h2', {}, 'Карта дорог'), h('p.dim', {}, `Карта рисуется по проеханным дорогам, поэтому подходит для любых модов карт. Точек сейчас: ${S.roads.count}.`), h('div', {}, h('button.danger', { disabled: !S.roads.count, onclick: act(async () => { if (await ask({ title: 'Стереть карту дорог?', text: 'Её придётся проехать заново. Трассы и заезды останутся.', ok: 'Стереть', danger: true })) { await rpc('roads.clear'); S.roads = new Roads([]); render(); } }) }, 'Стереть карту'))),
      h('div.section', {}, h('h2', {}, 'О программе'), h('p.dim', {}, `Версия ${S.version}. Данные: ${S.dataDir}`)));
  }
  render();
  rpc('game.state').then(g => { S.game = g; render(); }, () => {});
  return { el: h('div.page', {}, body), live() {}, refresh: render, destroy() {} };
}
