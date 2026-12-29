// ---- accounts of the team ------------------------------------------------------------------------
const MoneyKinds = { purchase: 'Покупка', repair: 'Ремонт', tuning: 'Тюнинг', fuel: 'Топливо', fine: 'Штраф', prize: 'Приз', other: 'Прочее' };
const TeamState = { driver: '', kind: '', tab: 'squad' };          // filters, kept while the user walks between the pages
const money = v => (v < 0 ? '−' : '') + String(Math.abs(Math.round(v))).replace(/\B(?=(\d{3})+$)/g, '\u00a0');

function MoneyView() {
  const side = h('div.stack'), table = h('div.card.flush.grow'), form = h('div.card');
  const entries = () => S.team.entries;
  const cars = () => [...new Set([...(GarageState.data ? GarageState.data.cars.map(c => c.name) : []), ...entries().map(e => e.car)].filter(Boolean))].sort();
  const drivers = () => [...new Set([driverStyle(0).name, ...peopleNow().filter(p => p.role === 'driver').map(p => p.name), ...entries().map(e => e.driver)].filter(Boolean))].sort();
  const store = act(async list => { S.team = await rpc('team.save', { entries: list }); render(); });
  const options = (id, list) => h('datalist', { id }, list.map(v => h('option', { value: v })));

  function renderForm() {
    const field = (name, e) => h('label.field', {}, name, e);
    const driver = h('input', { list: 'teamDrivers', maxlength: 40, value: driverStyle(0).name }), car = h('input', { list: 'teamCars', maxlength: 80, value: S.live && S.live.state ? S.live.state.vehicle : '' });
    const kind = h('select', {}, Object.entries(MoneyKinds).map(([k, n]) => h('option', { value: k }, n))), sum = h('input.num', { inputmode: 'numeric', placeholder: '0', 'aria-label': 'Сумма' }), note = h('input', { maxlength: 200 });
    const add = act(async () => {
      const v = Math.round(+sum.value.replace(/[\s\u00a0]/g, '').replace('−', '-').replace(',', '.'));
      if (!v) throw new Error('Введите сумму числом');
      // A prize is income, everything else an expense; a sign typed by hand decides otherwise.
      const signed = /^\s*[+−-]/.test(sum.value) ? v : kind.value === 'prize' ? v : -v;
      await store([...entries(), { id: uid() + Date.now().toString(36), at: new Date(Date.now() - new Date().getTimezoneOffset() * 6e4).toISOString().slice(0, 19), driver: driver.value.trim(), car: car.value.trim(), kind: kind.value, sum: signed, note: note.value.trim() }]);
      renderForm();
    });
    fill(form, h('h2', {}, 'Новая запись'), h('form.teamform', { onsubmit: e => { e.preventDefault(); add(); } }, field('Пилот', driver), field('Машина', car), field('Вид', kind), field('Сумма, €', sum), field('Комментарий', note), h('button.primary', { type: 'submit' }, 'Добавить')),
      h('p.dim', {}, 'Приз прибавляется, остальное вычитается. Другой знак можно поставить перед суммой.'), options('teamDrivers', drivers()), options('teamCars', cars()));
  }
  function render() {
    const f = TeamState, shown = entries().filter(e => (!f.driver || e.driver === f.driver) && (!f.kind || e.kind === f.kind)).slice().sort((a, b) => b.at.localeCompare(a.at)), t = S.team.totals;
    const tint = v => v < 0 ? 'red' : v > 0 ? 'green' : '';
    const totals = (title, all, name = x => x) => Object.keys(all).length > 0 && h('div.card', {}, h('h2', {}, title), h('div.kv', {}, Object.entries(all).sort((a, b) => a[1] - b[1]).map(([k, v]) => [h('span.ell', { title: k }, name(k)), h('b', { class: tint(v) }, money(v))])));
    fill(side, h('div.card', {}, h('h2', {}, 'Итог команды'), h('div.num.dist', { class: tint(t.all.balance) }, money(t.all.balance) + ' €'), h('div.kv', {}, h('span', {}, 'Доход'), h('b', {}, money(t.all.income)), h('span', {}, 'Расходы'), h('b', {}, money(t.all.expense)))),
      totals('По пилотам', t.drivers), totals('По машинам', t.cars), totals('По видам', t.kinds, k => MoneyKinds[k]));
    const pick = (label, key, list) => h('select', { style: 'width:auto', 'aria-label': label, onchange: e => { f[key] = e.target.value; render(); } }, h('option', { value: '' }, label), list.map(([v, n]) => h('option', { value: v, selected: v === f[key] }, n)));
    const csv = act(async () => { const q = v => ['"', ';', '\n'].some(c => v.includes(c)) ? '"' + v.split('"').join('""') + '"' : v; if (await rpc('file.save', { name: 'team.csv', text: '\ufeff' + [['Дата', 'Пилот', 'Машина', 'Вид', 'Сумма', 'Комментарий'].map(L), ...shown.map(e => [e.at, e.driver, e.car, L(MoneyKinds[e.kind]), String(e.sum), e.note])].map(r => r.map(q).join(';')).join('\r\n') })) toast('Таблица сохранена'); });
    fill(table, h('div.row.between.wrap', { style: 'padding:0 20px' }, h('h2', {}, 'Записи'), h('div.row.wrap', {}, pick('Все пилоты', 'driver', drivers().map(d => [d, d])), pick('Все виды', 'kind', Object.entries(MoneyKinds)), h('button', { disabled: !shown.length, onclick: csv }, 'В CSV'))),
      shown.length ? h('div.scroll.grow', {}, h('table', {}, h('thead', {}, h('tr', {}, ['Дата', 'Пилот', 'Машина', 'Вид'].map(n => h('th', {}, n)), h('th.r', {}, 'Сумма'), h('th', {}, 'Комментарий'), h('th'))), h('tbody', {}, shown.map(e => h('tr', {}, h('td', {}, fmtDate(e.at)), h('td', {}, e.driver || '—'), h('td', {}, e.car || '—'), h('td', {}, MoneyKinds[e.kind]), h('td.num.r', { class: tint(e.sum) }, money(e.sum)), h('td.dim', {}, e.note),
        h('td', {}, h('button.quiet.icon', { 'aria-label': 'Удалить запись', onclick: () => { const old = entries(); store(old.filter(x => x.id !== e.id)); toast('Запись удалена', { action: 'Вернуть', onaction: () => store(old) }); } }, '×')))))))
      : h('p.dim', {}, entries().length ? 'Под этот отбор ничего не подходит.' : 'Записей пока нет. Программа не читает траты из игры, их вносит инженер.'));
  }
  renderForm(); render();
  const el = h('div.team', {}, h('div.stack.teammain', {}, form, table), side);
  if (!GarageState.data) rpc('garage.state').then(d => { GarageState.data ||= d; if (el.isConnected) { const l = $('#teamCars'); if (l) fill(l, cars().map(v => h('option', { value: v }))); } }).catch(() => {});
  return { el, live() {}, refresh: render, destroy() {}, api: { store } };
}
