// ---- pit stop, the engineer's side: what to do, what it takes, and the steps while it runs -----------------
function PitStopCard() {
  const status = h('div.pitnow'), sum = h('div.pitsum'), buttons = h('div.row.wrap'), order = h('div.stack'), rules = h('div.pitrules');
  const now = () => S.live && S.live.pit, order0 = () => S.pit.order;
  const save = act(async change => { S.pit = await rpc('pit.save', change); renderOrder(); map(); });
  const put = v => save({ order: { ...order0(), ...v } }), map = () => { if (S.view && S.view.map) S.view.map.dirty = true; };
  const carsNow = () => GarageState.data ? GarageState.data.cars : [], setupsOf = id => ((GarageState.data || {}).setups || {})[id] || {};

  function renderOrder() {
    const o = order0(), cars = carsNow(), tick = (key, name) => h('label.check', {}, h('input', { type: 'checkbox', checked: o[key], onchange: e => put({ [key]: e.target.checked }) }), name);
    const fuel = h('select', { style: 'width:auto', 'aria-label': 'Топливо', onchange: e => put({ fuel: e.target.value, amount: e.target.value === 'laps' ? 10 : 30 }) }, [['none', 'Не заправлять'], ['full', 'Полный бак'], ['litres', 'Долить литры'], ['laps', 'Хватит на круги']].map(([v, n]) => h('option', { value: v, selected: v === o.fuel }, n)));
    const amount = (o.fuel === 'litres' || o.fuel === 'laps') && [h('input.num', { type: 'number', min: 0, max: 2000, step: 1, value: o.amount, style: 'width:80px', 'aria-label': 'Количество', onchange: e => put({ amount: clamp(+e.target.value || 0, 0, 2000) }) }), h('span.dim', {}, o.fuel === 'laps' ? 'кругов' : 'л')];
    const pickCar = id => put({ car: id, setup: setupsOf(id).active || '' });
    const install = h('label.check', {}, h('input', { type: 'checkbox', checked: o.install, onchange: e => { const id = o.car || (S.live && S.live.state && cars.some(c => c.id === S.live.state.carId) ? S.live.state.carId : cars[0].id); put({ install: e.target.checked, car: id, setup: o.car ? o.setup : setupsOf(id).active || '' }); } }), 'Поставить настройку');
    fill(order, h('div.row.wrap', {}, fuel, amount, tick('repair', 'Ремонт'), cars.length > 0 && install),
      o.install && cars.length > 0 && h('div.row.wrap', {}, h('select', { style: 'width:auto', 'aria-label': 'Машина', onchange: e => pickCar(e.target.value) }, cars.map(c => h('option', { value: c.id, selected: c.id === o.car }, c.name))),
        h('select', { style: 'width:auto', 'aria-label': 'Настройка', onchange: e => put({ setup: e.target.value }) }, h('option', { value: '', selected: !o.setup }, 'Заводская'), (setupsOf(o.car).setups || []).map(s => h('option', { value: s.id, selected: s.id === o.setup }, s.name)))));
    const r = S.pit.rules, field = (key, name, step = 1) => h('label.field', {}, name, h('input.num', { type: 'number', min: 0, step, value: r[key], onchange: e => save({ rules: { ...S.pit.rules, [key]: +e.target.value } }).then(renderOrder) }));
    fill(rules, field('radius', 'Радиус бокса, м'), field('base', 'Подготовка, с'), field('pump', 'Заправка, л/с', .1), field('repairTime', 'Ремонт 1 %, с', .1), field('setupTime', 'Настройка, с'), field('fuelPrice', 'Литр топлива, €', .1), field('repairPrice', 'Ремонт 1 %, €'), field('setupPrice', 'Смена настройки, €'));
  }

  let key = '';
  function live() {
    const p = now(); if (!p) return;
    const known = !!(S.live && S.live.car), plan = p.plan, busy = p.phase === 'save' || p.phase === 'load', box = p.box, k = JSON.stringify([p.phase, p.error, p.save, p.inBox, p.stopped, known, box && [box.name, p.inBox ? 0 : fmtDist(box.distance)], plan.litres.toFixed(0), plan.damage.toFixed(1), plan.seconds.toFixed(0), plan.cost, plan.unknownLap, S.demo, Lang.en]);
    if (k === key) return; key = k;
    const where = !box ? 'На карте нет метки «Питы», поэтому работать можно в любом месте.' : !known ? 'Игра не на связи, место машины неизвестно.' : p.inBox ? p.stopped ? 'Машина стоит в боксе.' : 'Машина въезжает в бокс.' : `До бокса ${fmtDist(box.distance)}`;
    const text = { idle: where, called: p.inBox ? where : 'Пилот вызван в бокс. ' + (known && box ? `До бокса ${fmtDist(box.distance)}` : ''), save: S.demo ? 'Работы идут.' : 'Пилот должен сохраниться и выйти в главное меню.', load: 'Работы выполнены. Пилот загружает последнее сохранение.' }[p.phase];
    fill(status, h('b', { class: busy ? 'blue' : p.inBox ? 'green' : '' }, text.trim()), busy && h('div.dim', {}, 'Часы заезда стоят. К времени прибавится только расчётное время работ.'), p.error && h('div.yellow', {}, p.error));
    const cell = (n, v) => h('div', {}, h('span', {}, n), h('b.num', {}, v));
    fill(sum, plan.unknownLap ? h('div.yellow', {}, 'Расход на круг ещё не измерен, укажите литры') : [cell('Топливо', plan.litres.toFixed(0) + ' л'), cell('Ремонт', plan.damage.toFixed(1) + ' %'), cell('Время работ', plan.seconds.toFixed(0) + ' с'), cell('Цена', money(plan.cost) + ' €')]);
    const button = (name, method, params, cls = 'button') => h(cls, { onclick: act(() => rpc(method, params || {})) }, name);
    fill(buttons, busy ? [p.phase === 'save' && !S.demo && h('button', { title: 'Если пилот сохранился раньше, чем начались работы', onclick: act(() => rpc('pit.latest')) }, 'Взять уже готовое сохранение'), button('Отменить пит-стоп', 'pit.cancel')]
      : [p.phase === 'called' ? button('Отменить вызов', 'pit.call', { on: false }) : button('Позвать в бокс', 'pit.call', { on: true }, 'button.primary'), h('button', { disabled: known && (!p.stopped || !!box && !p.inBox), onclick: act(() => rpc('pit.begin')) }, 'Начать работы')]);
  }
  const el = h('div.card.stack', {}, h('h2', {}, 'Пит-стоп'), status, order, sum, buttons, h('details', {}, h('summary', {}, 'Правила пит-стопа'), rules));
  renderOrder(); live();
  if (!GarageState.data) rpc('garage.state').then(d => { GarageState.data ||= d; if (el.isConnected) renderOrder(); }).catch(() => {});
  return { el, live, refresh() { if (!el.contains(document.activeElement) || !/INPUT|SELECT/.test(document.activeElement.tagName)) renderOrder(); key = ''; live(); } };
}
