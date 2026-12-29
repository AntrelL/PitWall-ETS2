// ---- teams and a race of several drivers ------------------------------------------------------------
const teamsNow = () => (S.team && S.team.teams) || [], peopleNow = () => (S.team && S.team.people) || [], selfPerson = () => peopleNow().find(p => p.id === S.team.self);
const saveTeam = async change => { S.team = await rpc('team.save', change); if (S.view && S.view.map) S.view.map.dirty = true; };
const RunStates = { none: 'не в гонке', waiting: 'ждёт старта', running: 'едет', finished: 'финиш', dnf: 'сход' };

// The table of the race. compact: beside the map, otherwise the whole width.
function Standings() {
  const body = h('tbody'), el = h('div.standings.hidden', {}, h('table', {}, body)); let key = '';
  function update(l) {
    const list = l && l.room || [], show = list.length > 1; el.classList.toggle('hidden', !show); if (!show) return;
    const now = JSON.stringify([Lang.en, list.map(d => [d.id, d.name, d.color, d.teamColor, d.place, d.gap, d.laps, d.live, d.run.state, d.run.lap, d.run.pit, d.run.stops, d.run.total, d.mate && [Math.round(d.mate.fuel), Math.round(d.mate.damage * 1000), Math.round(d.car ? kmh(d.car[4]) / 5 : 0)]])]);
    if (now === key) return; key = now;
    fill(body, list.map((d, i) => {
      const r = d.run, lead = list[0], state = !d.live ? 'нет связи' : r.pit ? 'в боксе' : d.place === 1 && r.state === 'running' ? (r.circuit ? 'Круг ' + (r.lap + 1) : 'едет') : r.state === 'finished' && d.place === 1 ? fmtTime(r.total) : d.laps > 0 ? '+' + plural(d.laps, 'круг', 'круга', 'кругов') : d.gap != null && lead.id !== d.id ? fmtGap(d.gap) : RunStates[r.state];
      return [h('tr', { class: d.own ? 'own' : '' }, h('td.num', {}, d.place ? String(d.place) : '–'), h('td.ell', {}, h('i.dot', { style: 'background:' + othersColor(d, i) }), h('span.raw', {}, d.name || (d.own ? L('Этот пилот') : L('Без имени'))), d.team && h('span.dim.teamname', {}, h('i.dot.square', { style: 'background:' + (d.teamColor || '#77828f') }), d.team)), h('td.num', { class: d.live ? '' : 'dim' }, state)),
        d.mate && h('tr.mate', {}, h('td'), h('td.dim', { colspan: 2 }, `Топливо ${d.mate.fuel.toFixed(0)} л, повреждения ${(d.mate.damage * 100).toFixed(1)} %` + (d.car ? `, ${Math.round(kmh(d.car[4]) / 5) * 5} км/ч` : '')))];
    }));
  }
  return { el, update };
}

function roomBlock() {
  const r = S.room, on = r.mode !== 'off', invite = h('input', { placeholder: '192.168.0.5:47802 ABCD-EFGH-JKLM', 'aria-label': 'Приглашение в гонку' });
  const host = mode => act(() => rpc('room.host', { mode }));
  return h('div.card.stack', {}, h('h2', {}, 'Гонка с другими пилотами'),
    h('p.dim', {}, 'Один открывает гонку, остальные входят по приглашению. Каждый видит всех на карте, места и отрывы. Соперники не получают топливо, педали, повреждения и настройки: эти данные зашифрованы ключом команды.'),
    !on ? [h('div.row.wrap', {}, h('button.primary', { onclick: host('net') }, 'Открыть гонку'), h('button', { onclick: host('pc') }, 'Открыть на этом компьютере')), h('form.row', { onsubmit: act(async e => { e.preventDefault(); await rpc('room.join', { invite: invite.value }); }) }, invite, h('button', {}, 'Войти'))]
      : [h('div', { class: r.ready ? 'green' : 'yellow' }, r.mode === 'join' ? r.ready ? 'Вы в гонке.' : r.error || 'Подключение…' : 'Гонка открыта.', r.ready && ' ', r.ready && h('span', {}, 'Других участников: ' + r.others)),
        (r.invites || []).map(i => h('div.row', {}, h('code.grow.ell', {}, i), h('button', { onclick: () => copyText(i, 'Приглашение скопировано') }, 'Скопировать'))),
        h('div', {}, h('button', { onclick: act(() => rpc('room.leave')) }, r.mode === 'join' ? 'Выйти из гонки' : 'Закрыть гонку'))]);
}

function SquadView() {
  const main = h('div.stack.squad'), side = h('div.stack'), table = Standings();
  const save = act(async change => { await saveTeam(change); render(); }), id = () => uid() + Date.now().toString(36);
  const putTeam = (t, v) => save({ teams: teamsNow().map(x => x.id === t.id ? { ...x, ...v } : x) }), put = (p, v) => save({ people: peopleNow().map(x => x.id === p.id ? { ...x, ...v } : x) });
  const colors = (now, pick) => h('div.swatches', {}, DriverColors.map(([n, c]) => h('button', { style: 'background:' + c, title: n, 'aria-label': n, 'aria-pressed': String(c === now), onclick: () => pick(c) })));
  const undo = (text, change) => { const old = { teams: teamsNow(), people: peopleNow(), self: S.team.self }; save(change); toast(text, { action: 'Вернуть', onaction: () => save(old) }); };
  const person = p => h('div.person', {},
    p.role === 'driver' ? h('label.check', { title: 'Этот пилот ездит на этом компьютере' }, h('input', { type: 'radio', name: 'self', checked: S.team.self === p.id, onchange: () => save({ self: p.id }) }), 'здесь') : h('span'),
    h('input', { value: p.name, maxlength: 24, 'aria-label': 'Имя', onchange: e => put(p, { name: e.target.value.trim() || p.name }) }),
    h('select', { 'aria-label': 'Роль', onchange: e => put(p, { role: e.target.value }) }, [['driver', 'Пилот'], ['engineer', 'Инженер']].map(([v, n]) => h('option', { value: v, selected: v === p.role }, n))),
    p.role === 'driver' ? h('input', { value: p.car, list: 'squadCars', maxlength: 80, placeholder: 'Машина', 'aria-label': 'Машина', onchange: e => put(p, { car: e.target.value.trim() }) }) : h('span'),
    h('select', { 'aria-label': 'Команда', onchange: e => put(p, { team: e.target.value }) }, h('option', { value: '', selected: !p.team }, 'Без команды'), teamsNow().map(t => h('option', { value: t.id, selected: t.id === p.team }, t.name))),
    h('button.quiet.icon', { 'aria-label': 'Убрать участника', onclick: () => undo('Участник убран', { people: peopleNow().filter(x => x.id !== p.id) }) }, '×'));
  const add = team => act(async () => { const name = await ask({ title: 'Новый участник', ok: 'Добавить', input: '' }); if (!name) return; const p = { id: id(), name: name.slice(0, 24), role: 'driver', team, color: '', car: '' }; await save({ people: [...peopleNow(), p], ...(!selfPerson() ? { self: p.id } : {}) }); });
  function render() {
    const own = selfPerson(), pits = S.markers.filter(m => m.kind === 'pit'), loose = peopleNow().filter(p => !p.team);
    fill(main, teamsNow().map(t => { const mine = own && own.team === t.id, crew = peopleNow().filter(p => p.team === t.id);
      return h('div.card.stack', { style: `border-left:4px solid ${t.color || 'var(--line2)'}` },
        h('div.row.between.wrap', {}, h('input.teamtitle', { value: t.name, maxlength: 40, 'aria-label': 'Название команды', onchange: e => putTeam(t, { name: e.target.value.trim() || t.name }) }), mine && h('span.badge', {}, 'Ваша команда'), h('span.grow'), colors(t.color, c => putTeam(t, { color: c })), h('button.quiet.icon', { 'aria-label': 'Удалить команду', onclick: () => undo('Команда удалена', { teams: teamsNow().filter(x => x.id !== t.id) }) }, '×')),
        crew.map(person), crew.length === 0 && h('p.dim', {}, 'В команде пока никого нет.'),
        h('div.row.wrap', {}, h('button', { onclick: add(t.id) }, 'Добавить участника'), h('label.row', {}, h('span.dim', {}, 'Бокс'), h('select', { style: 'width:auto', 'aria-label': 'Бокс команды', onchange: e => putTeam(t, { pit: e.target.value }) }, h('option', { value: '' }, 'Ближайшие питы'), pits.map(m => h('option', { value: m.id, selected: m.id === t.pit }, m.name))))),
        mine && h('div.row.wrap', {}, h('span.dim', {}, 'Ключ команды'), h('input.num', { value: t.key, maxlength: 14, style: 'width:170px', 'aria-label': 'Ключ команды', onchange: e => putTeam(t, { key: e.target.value.trim() }).then(render) }), h('button', { onclick: () => copyText(t.key, 'Ключ скопирован') }, 'Скопировать'), h('span.dim', {}, 'Одинаковый ключ у напарников открывает им данные друг друга.')));
    }), loose.length > 0 && h('div.card.stack', {}, h('h2', {}, 'Без команды'), loose.map(person)),
      !teamsNow().length && h('div.card.stack', {}, h('h2', {}, 'Команд пока нет'), h('p.dim', {}, 'Создайте свою команду, добавьте пилота и инженера. Команды соперников добавлять не нужно: они появятся из гонки.')),
      h('div.row.wrap', {}, h('button.primary', { onclick: act(async () => { const name = await ask({ title: 'Новая команда', ok: 'Создать', input: '' }); if (name) await save({ teams: [...teamsNow(), { id: id(), name: name.slice(0, 40), color: DriverColors[teamsNow().length % DriverColors.length][1], pit: '', key: '' }] }); }) }, 'Новая команда'), h('button', { onclick: add('') }, 'Добавить участника')),
      h('datalist', { id: 'squadCars' }, (GarageState.data ? GarageState.data.cars : []).map(c => h('option', { value: c.name }))));
    fill(side, roomBlock(), own && h('div.card.stack', {}, h('h2', {}, 'Цвет пилота на карте'), colors(own.color || (teamsNow().find(t => t.id === own.team) || {}).color, c => put(own, { color: c }))), h('div.card.flush', {}, table.el));
    table.update(S.live);
  }
  render();
  return { el: h('div.team', {}, h('div.scroll', {}, main), side), live(l) { table.update(l); }, refresh() { if (!main.contains(document.activeElement) && !side.contains(document.activeElement) || !/INPUT|SELECT/.test(document.activeElement.tagName)) render(); }, room: render, destroy() {} };
}

function TeamView() {
  const box = h('div.grow', { style: 'min-height:0' }), tabs = h('div.row.teamtabs'); let view = null;
  function open(tab) { TeamState.tab = tab; if (view) view.destroy(); view = tab === 'money' ? MoneyView() : SquadView(); fill(box, view.el); fill(tabs, [['squad', 'Состав и гонка'], ['money', 'Деньги']].map(([k, n]) => h('button', { 'aria-pressed': String(k === tab), onclick: () => open(k) }, n))); }
  open(TeamState.tab);
  return { el: h('div.teampage', {}, tabs, box), live: l => view.live(l), refresh: () => view.refresh(), room: () => view.room && view.room(), destroy: () => view.destroy(), api: { open, store: list => view.api && view.api.store(list) } };
}
