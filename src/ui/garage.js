// ---- cars and their setups ---------------------------------------------------------------------
const FieldInfo = {
  torque: ['Крутящий момент', 'Н·м', 10], rpm_limit: ['Предел оборотов', 'об/мин', 100], rpm_idle: ['Холостые обороты', 'об/мин', 50], rpm_limit_neutral: ['Предел на нейтрали', 'об/мин', 100],
  rpm_range_power: ['Автомат: переключения под нагрузкой', 'об/мин', 100], rpm_range_low_gear: ['Автомат: низкие передачи', 'об/мин', 100], rpm_range_high_gear: ['Автомат: высокие передачи', 'об/мин', 100],
  engine_brake: ['Торможение двигателем', '×', .1], differential_ratio: ['Главная передача', '', .05], stall_torque_ratio: ['Усиление гидротрансформатора', '×', .05], tank_size: ['Бак', 'л', 5],
  brake_torque_factor: ['Тормозное усилие', '×', .1], brake_balance: ['Баланс тормозов вперёд', '×', .05], damping_scaling_front_factor: ['Амортизаторы спереди', '×', .1], damping_scaling_rear_factor: ['Амортизаторы сзади', '×', .1],
  sway_bar_stiffness_factor: ['Жёсткость стабилизаторов', '×', .1], air_resistance: ['Сопротивление воздуха', '', .1], slip_longitudinal_factor: ['Продольное скольжение шин', '', .01], slip_lateral_factor: ['Боковое скольжение шин', '', .01],
  rain_braking_difficulty: ['Снижение торможения в дождь', '', .05], bristle_stiffness_longitudinal_factor: ['Жёсткость шин вдоль', '×', .1], bristle_stiffness_lateral_factor: ['Жёсткость шин вбок', '×', .1],
  inertia_scaling_const: ['Инерция маховика', '×', .1], cabin_mass: ['Масса кабины', 'кг', 50],
  cog_height: ['Высота центра тяжести', 'м', .02], sway_bar_stiffness: ['Стабилизатор этой машины', '', .5], suspension_damping_factor: ['Амортизаторы этой машины', '', .05], caster_angle: ['Кастор: возврат руля', '°', .5],
  max_steering_angle: ['Наибольший угол колёс', '°', 1], brake_rotor_diameter: ['Тормозные диски', 'м', .01], flywheel_inertia: ['Инерция маховика этой машины', '', .05], shift_time: ['Время переключения', 'с', .05],
  grip_factor: ['Сцепление шин', '×', .05], wet_grip: ['Сцепление в дождь', '', .1], roll_resistance: ['Сопротивление качению', '', .5]
};
const GarageState = { data: null, car: '', part: {}, take: { engine: true, transmission: true, chassis: false, physics: true } };          // kept while the user walks between the pages

function GarageView() {
  const st = GarageState, list = h('div.list.grow.scroll'), foot = h('div.pad.stack', { style: 'border-top:1px solid var(--line)' });
  const main = h('div.setup.scroll'), side = h('div.sidecharts.scroll'), status = h('div.setupbar.panel');
  const power = h('canvas.powerchart', { 'aria-label': 'Момент и мощность' }), gears = h('canvas.gearchart', { 'aria-label': 'Скорость по передачам' }), facts = h('div.kv.facts'), gearNote = h('p.dim'), curveNote = h('p.dim', {}, 'Точки кривой можно двигать мышью вверх и вниз.');
  let grab = -1, saving = 0, liveKey = '';

  const car = () => st.data && st.data.cars.find(c => c.id === st.car);
  const current = () => S.live && S.live.state ? S.live.state.carId : '';
  const stored = () => (st.data.setups || {})[st.car] || { active: '', setups: [] };
  const setup = () => { const s = stored(); return s.setups.find(x => x.id === s.active); };
  const chosen = kind => { const c = car(), f = st.part[st.car + kind]; return c[kind].find(p => p.file === f) || c[kind].find(p => current() === c.id && S.live.state.setup[kind] === p.file) || c[kind].find(p => p.readable) || c[kind][0]; };
  const keyOf = kind => kind === 'physics' ? 'physics' : `${kind}/${chosen(kind).file}`;
  const factory = kind => kind === 'physics' ? (st.data.physics ? st.data.physics.values : {}) : (chosen(kind) || { values: {} }).values;
  const own = kind => { const s = setup(); return s && s.values[keyOf(kind)] || {}; };
  const value = (kind, key) => { const o = own(kind); return key in o ? o[key] : factory(kind)[key]; };
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

  const store = act(async next => {
    st.data.setups = { ...st.data.setups, [st.car]: next };
    try { st.data = await rpc('garage.save', { car: st.car, ...next }); } catch (e) { st.data = await rpc('garage.state'); render(); throw e; }
    showStatus();
  });
  function edit(kind, key, v, { quiet } = {}) {
    const s = structuredClone(stored()), t = s.setups.find(x => x.id === s.active), k = keyOf(kind);
    if (!t) return;
    const part = { ...t.values[k] };
    if (v === undefined || same(v, factory(kind)[key])) delete part[key]; else part[key] = v;
    if (Object.keys(part).length) t.values[k] = part; else delete t.values[k];
    st.data.setups = { ...st.data.setups, [st.car]: s };
    if (quiet) { drawCharts(); clearTimeout(saving); saving = setTimeout(() => store(s), 250); return; }
    clearTimeout(saving); store(s).then(render);
  }
  const create = act(async copy => {
    const name = await ask({ title: 'Новая настройка', ok: 'Создать', input: L(copy ? 'Копия: ' + copy.name : 'Настройка ' + (stored().setups.length + 1)) });
    if (!name) return;
    const s = structuredClone(stored()), id = uid();
    s.setups.push({ id, name: name.slice(0, 60), values: copy ? structuredClone(copy.values) : {} }); s.active = id;
    await store(s); render();
  });
  const wheel = () => {
    const l = S.live, known = (S.ui.wheels || {})[st.car];
    if (l && l.state && current() === st.car) { const r = Math.max(0, ...l.state.wheels.map(w => w.radius || 0)); if (r > .1) { if (Math.abs((known || 0) - r) > .001) { S.ui.wheels = { ...S.ui.wheels, [st.car]: r }; rpc('ui.set', { wheels: S.ui.wheels }).catch(() => {}); } return [r, true]; } }
    return known ? [known, true] : [.34, false];
  };
  const topSpeed = (ratio, diff, limit) => limit / 60 / (ratio * diff) * 2 * Math.PI * wheel()[0] * 3.6;

  // ---- editor
  const number = (kind, key, v, apply, step, locked) => {
    const f = st.data.fields.find(q => q.part === kind && q.key === key);
    const e = h('input.num', { type: 'number', step: 'any', value: v == null ? '' : +(+v).toFixed(4), disabled: locked, 'aria-label': (FieldInfo[key] || [key])[0], onchange: () => {
      const x = e.value === '' ? undefined : clamp(+e.value, f.min, f.max);
      apply(x);
    }, onkeydown: ev => { if (ev.key !== 'ArrowUp' && ev.key !== 'ArrowDown') return; ev.preventDefault(); e.value = +(clamp((+e.value || 0) + (ev.key === 'ArrowUp' ? step : -step) * (ev.shiftKey ? 10 : 1), f.min, f.max)).toFixed(4); apply(+e.value, { quiet: true }); } });
    return e;
  };
  function row(kind, key, locked) {
    const [name, unit, step] = FieldInfo[key], base = factory(kind)[key], v = value(kind, key), changed = key in own(kind), pair = key.startsWith('rpm_range');
    if (pair && !base) return null;
    const input = pair ? h('div.row.pair', {}, [0, 1].map(i => number(kind, key, v[i], (x, o) => { const n = [...value(kind, key)]; n[i] = x === undefined ? base[i] : x; if (n[0] >= n[1]) { toast('Первое число должно быть меньше второго', { error: true }); render(); return; } edit(kind, key, n, o); }, step, locked)))
      : number(kind, key, v, (x, o) => edit(kind, key, x, o), step, locked);
    const text = base == null ? 'как в игре' : pair ? base.join(' – ') : String(+base.toFixed(4));
    return h('div.field-row', { class: changed ? 'changed' : '' }, h('span', {}, name), input, h('span.dim', {}, unit), changed ? h('button.quiet.back', { title: 'Вернуть заводское значение', disabled: locked, onclick: () => edit(kind, key, undefined) }, '↺ ' + text) : h('span.faint.back', {}, base == null ? 'как в игре' : ''));
  }
  // One number per axle. The mod may have none: then the first number typed goes to both axles.
  const perAxle = (kind, key, locked) => [0, 1].map(i => { const v = value(kind, key), changed = key in own(kind);
    return h('div.field-row', { class: changed ? 'changed' : '' }, h('span', {}, [FieldInfo[key][0], i ? 'сзади' : 'спереди'].map(L).join(', ')), number(kind, key, v && v[i], (x, o) => { const n = v ? [...v] : [x, x]; if (x !== undefined) n[i] = x; edit(kind, key, x === undefined ? undefined : n, o); }, FieldInfo[key][2], locked),
      h('span.dim', {}, FieldInfo[key][1]), changed ? h('button.quiet.back', { title: 'Вернуть заводское значение', disabled: locked, onclick: () => edit(kind, key, undefined) }, '↺') : h('span')); });
  function section(kind, title, body) {
    const c = car(), parts = kind === 'physics' ? [] : c[kind], p = kind === 'physics' ? st.data.physics : chosen(kind);
    const head = h('div.row.between', {}, h('h2', {}, title), parts.length > 1 ? h('select', { style: 'max-width:300px', 'aria-label': title, onchange: e => { st.part[st.car + kind] = e.target.value; render(); } }, parts.map(q => h('option', { value: q.file, selected: q === p }, q.name || q.file))) : p && h('span.dim.ell', {}, p.name || p.source));
    if (kind !== 'physics' && p && !p.readable) return h('div.card', {}, head, h('p.dim', {}, 'Автор мода закодировал этот файл, а открытой копии рядом нет. Изменить его нельзя.'));
    return h('div.card', {}, head, body());
  }
  const PartNames = { engine: 'Двигатель', transmission: 'Коробка передач', chassis: 'Шасси', f_tire: 'Передние шины', r_tire: 'Задние шины', physics: 'Тормоза, подвеска, шины' }, Authors = { engineer: 'Инженер', driver: 'Пилот', 'car.exe': 'car.exe' };
  const fieldName = key => L(key === 'ratios_forward' ? 'Передачи' : key === 'torque_curve' ? 'Кривая момента' : key === 'kerb_weight' ? 'Масса' : key === 'powered_axle' ? 'Привод' : (FieldInfo[key] || [key])[0]);
  // Setups without a car: kept under a name and taken over by any other car, whole or in parts.
  function presetsCard() {
    const t = setup(), list = st.data.presets || [], parts = () => Object.keys(st.take).filter(k => st.take[k]);
    const save = act(async () => { const name = await ask({ title: 'Название пресета', ok: 'Сохранить', input: t.name }); if (!name) return; clearTimeout(saving); await store(stored()); st.data = await rpc('garage.preset.save', { car: st.car, setup: t.id, name: name.slice(0, 60) }); render(); toast('Пресет сохранён'); });
    const take = act(async p => {
      st.data = await rpc('garage.preset.apply', { id: p.id, car: st.car, parts: parts() }); render();
      const lost = st.data.missing.map(k => fieldName(k.split('.')[1]));
      toast(lost.length ? 'Создана настройка. Этой машине не подошло: ' + lost.join(', ') : 'Создана настройка из пресета', { ms: lost.length ? 9000 : 4000 });
    });
    const drop = act(async p => { if (await ask({ title: `Удалить пресет «${p.name}»?`, text: 'Настройки, созданные из него, останутся.', ok: 'Удалить', danger: true })) { st.data = await rpc('garage.preset.delete', { id: p.id }); render(); } });
    return h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Пресеты'), h('button', { disabled: !t || !Object.keys(t.values).length, onclick: save }, 'Сохранить настройку как пресет')),
      list.length ? [h('div.row.wrap', {}, Object.entries(PartNames).map(([k, n]) => h('label.check', {}, h('input', { type: 'checkbox', checked: st.take[k], onchange: e => { st.take[k] = e.target.checked; render(); } }), n))),
        h('div.stack', { style: 'gap:6px' }, list.map(p => h('div.row', {}, h('div.grow.ell', {}, h('b', {}, p.name), h('span.dim', {}, '  ' + p.from)), h('button', { disabled: !parts().length, onclick: () => take(p) }, 'Взять'), h('button.quiet.icon', { 'aria-label': 'Удалить пресет', onclick: () => drop(p) }, '×'))))]
        : h('p.dim', {}, 'Настройку можно сохранить под именем и перенести на другую машину, целиком или частями.'));
  }
  function historyCard() {
    const t = setup(), list = (t && t.history || []).slice(-12).reverse();
    if (!list.length) return null;
    const show = (key, v) => v == null ? L('заводское') : Array.isArray(v) ? (key === 'torque_curve' || v.length > 6 ? plural(v.length, 'значение', 'значения', 'значений') : v.map(x => x === true ? '✓' : x === false ? '–' : +(+x).toFixed(3)).join(' / ')) : String(+(+v).toFixed(4));
    const back = e => { const s = structuredClone(stored()), q = s.setups.find(x => x.id === s.active), part = { ...q.values[e.file] }; if (e.was == null) delete part[e.key]; else part[e.key] = e.was; if (Object.keys(part).length) q.values[e.file] = part; else delete q.values[e.file]; clearTimeout(saving); store(s).then(render); };
    return h('div.card', {}, h('h2', {}, 'История изменений'), h('div.stack', { style: 'gap:6px' }, list.map(e => h('div.row', {}, h('div.grow', {}, h('div', {}, fieldName(e.key), h('span.num', {}, `  ${show(e.key, e.was)} → ${show(e.key, e.now)}`)), h('div.dim', {}, fmtDate(e.at) + ', ' + L(Authors[e.by] || e.by))), h('button.quiet', { onclick: () => back(e) }, 'Вернуть')))));
  }
  // Zones belong to the rev counter of PitWall, not to the mod, so they can be changed without a setup.
  const zones = () => { const own = stored().zones, auto = (chosen('engine') || {}).zones || []; return { own: own && own.length === 3 ? own : null, auto, now: own && own.length === 3 ? own : auto }; };
  function zonesCard() {
    const { own, auto, now } = zones(), limit = Math.max(value('engine', 'rpm_limit') || 0, now[2] ? now[2] / .97 : 0);
    const put = z => { const n = structuredClone(stored()); if (z) n.zones = z; else delete n.zones; return store(n).then(render); };
    if (!now.length) return h('div.card', {}, h('h2', {}, 'Зоны оборотов'), h('p.dim', {}, 'Предел оборотов этой машины станет известен, когда пилот сядет в неё.'));
    const edges = [0, ...now, limit], colors = ['', TIMING.green, TIMING.yellow, TIMING.red];
    return h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Зоны оборотов'), h('span.dim', {}, own ? 'свои' : 'рассчитаны')),
      h('div.zones', {}, colors.map((c, i) => h('i', { style: `flex:${Math.max(0, edges[i + 1] - edges[i])};${c && 'background:' + c}` }))),
      [['Рабочая, от', TIMING.green], ['Переключение, от', TIMING.yellow], ['Опасная, от', TIMING.red]].map(([name], i) => h('div.field-row', { class: own && own[i] !== auto[i] ? 'changed' : '' }, h('span', {}, name),
        h('input.num', { type: 'number', step: 50, value: now[i], 'aria-label': name, onchange: e => { const n = [...now]; n[i] = Math.round(+e.target.value) || auto[i]; if (!(n[0] > 0 && n[0] < n[1] && n[1] < n[2] && n[2] <= 50000)) { toast('Зоны оборотов должны идти по возрастанию', { error: true }); render(); return; } put(n); } }), h('span.dim', {}, 'об/мин'), h('span'))),
      own ? h('div', {}, h('button.quiet', { onclick: () => put(null) }, '↺ Рассчитать по двигателю')) : h('p.dim', {}, 'Рабочая зона — обороты, которые остаются после переключения вверх. Переключать пора после пика мощности, опасная зона — последние 3 % до ограничителя.'));
  }
  function editor() {
    const c = car(), s = stored(), t = setup(), locked = !t;
    const pick = h('select', { style: 'width:230px', 'aria-label': 'Настройка', onchange: () => store({ ...stored(), active: pick.value }).then(render) }, h('option', { value: '' }, 'Заводская'), s.setups.map(x => h('option', { value: x.id, selected: x.id === s.active }, x.name)));
    const ratios = value('transmission', 'ratios_forward') || [], diff = value('transmission', 'differential_ratio') || 1, limit = value('engine', 'rpm_limit') || 0, [, exact] = wheel();
    const setGear = (i, x, o) => { const n = [...ratios]; if (x === undefined) x = (factory('transmission').ratios_forward || [])[i] ?? n[i]; n[i] = x; if (n.some((v, k) => k && v >= n[k - 1])) { toast('Каждая следующая передача должна быть длиннее предыдущей', { error: true }); render(); return; } edit('transmission', 'ratios_forward', n, o); };
    const weights = value('chassis', 'kerb_weight') || [], axles = value('chassis', 'powered_axle') || [], axle = (i, n) => n === 2 ? ['передняя ось', 'задняя ось'][i] : 'ось ' + (i + 1);
    const back = (kind, key) => key in own(kind) && h('button.quiet', { disabled: locked, onclick: () => edit(kind, key, undefined) }, '↺ Заводские значения');
    fill(main, h('div.row.wrap.setuphead', {}, h('div.grow', {}, h('h2', {}, c.name), h('div.dim.ell', {}, c.package)), pick,
        t ? [h('button', { onclick: act(async () => { const name = await ask({ title: 'Название настройки', ok: 'Сохранить', input: t.name }); if (name) { const n = structuredClone(stored()); n.setups.find(x => x.id === t.id).name = name.slice(0, 60); await store(n); render(); } }) }, 'Переименовать'), h('button', { onclick: () => create(t) }, 'Копия'),
          h('button.danger', { onclick: act(async () => { if (!await ask({ title: `Удалить настройку «${t.name}»?`, ok: 'Удалить', danger: true })) return; const n = structuredClone(stored()); n.setups = n.setups.filter(x => x.id !== t.id); n.active = ''; await store(n); render(); }) }, 'Удалить')]
          : h('button.primary', { onclick: () => create(null) }, 'Новая настройка')),
      c.packed && h('div.note', {}, 'Мод лежит внутри zip. Распакуйте архив в папку модов: сама игра такие не читает.'),
      !t && h('div.note', {}, 'Это заводские значения мода. Создайте настройку, чтобы их менять. Сам мод машины остаётся нетронутым.'),
      h('div.cards', {},
        section('engine', 'Двигатель', () => ['torque', 'rpm_limit', 'rpm_idle', 'rpm_limit_neutral', 'engine_brake', 'flywheel_inertia', 'rpm_range_power', 'rpm_range_low_gear', 'rpm_range_high_gear'].map(k => row('engine', k, locked))),
        zonesCard(),
        section('transmission', 'Коробка передач', () => [row('transmission', 'differential_ratio', locked), row('transmission', 'stall_torque_ratio', locked), row('transmission', 'shift_time', locked),
          h('div.gearlist', {}, ratios.map((r, i) => h('div.field-row', { class: own('transmission').ratios_forward && (factory('transmission').ratios_forward || [])[i] !== r ? 'changed' : '' }, h('span', {}, (i + 1) + ' передача'), number('transmission', 'ratios_forward', r, (x, o) => setGear(i, x, o), .01, locked), h('span'), h('span.num.dim.back', {}, limit ? `${exact ? '' : '≈ '}${Math.round(topSpeed(r, diff, limit))} км/ч` : '')))),
          ratios.length > 0 && h('div.row.wrap', {}, h('button', { disabled: locked || ratios.length >= 16, onclick: () => edit('transmission', 'ratios_forward', [...ratios, +(ratios[ratios.length - 1] * .85).toFixed(3)]) }, 'Добавить передачу'), h('button', { disabled: locked || ratios.length < 2, onclick: () => edit('transmission', 'ratios_forward', ratios.slice(0, -1)) }, 'Удалить последнюю'), back('transmission', 'ratios_forward'))]),
        section('chassis', 'Шасси', () => [
          weights.map((w, i) => h('div.field-row', { class: own('chassis').kerb_weight && factory('chassis').kerb_weight[i] !== w ? 'changed' : '' }, h('span', {}, ['Масса, ', axle(i, weights.length)].map(L).join('')), number('chassis', 'kerb_weight', w, (x, o) => { const n = [...weights]; n[i] = x === undefined ? factory('chassis').kerb_weight[i] : x; edit('chassis', 'kerb_weight', n, o); }, 50, locked), h('span.dim', {}, 'кг'), h('span'))),
          weights.length > 0 && back('chassis', 'kerb_weight'),
          axles.length > 0 && h('div.field-row', {}, h('span', {}, 'Привод'), h('div.row.wrap', { style: 'grid-column:2/-1' }, axles.map((on, i) => h('label.check', {}, h('input', { type: 'checkbox', checked: on, disabled: locked, onchange: e => { const n = [...axles]; n[i] = e.target.checked; if (!n.some(Boolean)) { toast('Хотя бы одна ось должна быть ведущей', { error: true }); render(); return; } edit('chassis', 'powered_axle', n); } }), axle(i, axles.length))))),
          row('chassis', 'tank_size', locked), ...['cog_height', 'sway_bar_stiffness', 'caster_angle', 'max_steering_angle', 'air_resistance'].map(k => row('chassis', k, locked)),
          ...perAxle('chassis', 'suspension_damping_factor', locked), ...perAxle('chassis', 'brake_rotor_diameter', locked)]),
        ...[['f_tire', 'Передние шины'], ['r_tire', 'Задние шины']].filter(([k]) => c[k].length).map(([k, name]) => section(k, name, () => ['grip_factor', 'wet_grip', 'roll_resistance'].map(q => row(k, q, locked)))),
        section('physics', 'Тормоза, подвеска, шины', () => !st.data.physics ? h('p.dim', {}, 'Общий файл физики не найден. Он появится, когда будет указана папка игры.')
          : [h('p.dim', {}, 'Физика в игре одна на все машины. Действует настройка той машины, которую вы установили последней.'), ['brake_torque_factor', 'brake_balance', 'damping_scaling_front_factor', 'damping_scaling_rear_factor', 'sway_bar_stiffness_factor', 'slip_longitudinal_factor', 'slip_lateral_factor', 'bristle_stiffness_longitudinal_factor', 'bristle_stiffness_lateral_factor', 'air_resistance', 'inertia_scaling_const', 'cabin_mass', 'rain_braking_difficulty'].filter(k => k in st.data.physics.values).map(k => row('physics', k, locked))]), presetsCard(), historyCard()));
  }

  // ---- charts
  const curve = () => value('engine', 'torque_curve') || [];
  let plot = null;
  function drawCharts() {
    const c = car();
    if (!c) return;
    const [g, w, hh] = sizeCanvas(power), pts = curve(), limit = value('engine', 'rpm_limit') || 0, T = value('engine', 'torque') || 0;
    plot = null; curveNote.classList.toggle('hidden', !setup() || pts.length < 2);
    if (w > 120 && pts.length > 1 && T) {
      const base = factory('engine'), kw = (nm, rpm) => nm * rpm / 9549, hp = (nm, rpm) => kw(nm, rpm) * 1.35962, at = (list, rpm) => { let i = 1; while (i < list.length - 1 && list[i][0] < rpm) i++; const [a, b] = [list[i - 1], list[i]]; return rpm <= a[0] ? a[1] : rpm >= b[0] ? b[1] : a[1] + (b[1] - a[1]) * (rpm - a[0]) / (b[0] - a[0]); };
      const end = Math.max(limit, pts[pts.length - 1][0]), samples = (list, torque, lim) => { const to = Math.min(lim || end, end), rpms = [...Array.from({ length: 61 }, (_, i) => list[0][0] + (to - list[0][0]) * i / 60), ...list.map(p => p[0]).filter(r => r <= to)].sort((a, b) => a - b); return rpms.map(r => [r, torque * at(list, r)]); };
      const mine = samples(pts, T, limit), stock = base.torque_curve && base.torque ? samples(base.torque_curve, base.torque, base.rpm_limit) : [];
      const topT = Math.max(...mine.map(p => p[1]), ...stock.map(p => p[1])) * 1.12, topP = Math.max(...mine.map(p => hp(p[1], p[0])), ...stock.map(p => hp(p[1], p[0]))) * 1.12;
      const L0 = 46, R0 = 46, X = r => L0 + (w - L0 - R0) * r / end, Y = v => 10 + (hh - 36) * (1 - v);
      g.font = '12px Segoe UI Variable Text,Segoe UI'; g.textBaseline = 'middle'; g.lineWidth = 1;
      for (let i = 0; i <= 4; i++) { const y = Math.round(Y(i / 4)) + .5; g.strokeStyle = '#232b34'; g.beginPath(); g.moveTo(L0, y); g.lineTo(w - R0, y); g.stroke(); g.fillStyle = '#eef1f4'; g.textAlign = 'right'; g.fillText(String(Math.round(topT * i / 4)), L0 - 6, y); g.fillStyle = '#5fb3ff'; g.textAlign = 'left'; g.fillText(String(Math.round(topP * i / 4)), w - R0 + 6, y); }
      const step = end > 6000 ? 2000 : end > 3000 ? 1000 : 500; g.fillStyle = '#77828f'; g.textAlign = 'center'; for (let r = 0; r <= end; r += step) g.fillText(String(r), X(r), hh - 10);
      const line = (list, f, color, dash) => { g.strokeStyle = color; g.lineWidth = dash ? 1.3 : 2; g.setLineDash(dash ? [4, 4] : []); g.beginPath(); list.forEach((p, i) => i ? g.lineTo(X(p[0]), f(p)) : g.moveTo(X(p[0]), f(p))); g.stroke(); g.setLineDash([]); };
      const z = zones().now; if (z.length) for (const [i, c] of [TIMING.green, TIMING.yellow, TIMING.red].entries()) { g.fillStyle = c; const from = X(Math.min(z[i], end)), to = X(Math.min(i < 2 ? z[i + 1] : limit, end)); g.fillRect(from, hh - 25, Math.max(0, to - from - 1), 3); }
      const yT = p => Y(p[1] / topT), yP = p => Y(hp(p[1], p[0]) / topP);
      if (setup()) { line(stock, yT, '#77828f', 1); line(stock, yP, '#3f6d96', 1); }
      line(mine, yT, '#eef1f4'); line(mine, yP, '#5fb3ff');
      if (setup()) for (const [i, p] of pts.entries()) { g.fillStyle = i === grab ? '#5fb3ff' : '#eef1f4'; g.beginPath(); g.arc(X(p[0]), Y(p[1] * T / topT), i === grab ? 6 : 4, 0, 7); g.fill(); }
      plot = { X, Y, T, topT, pts };
      const best = mine.reduce((a, b) => b[1] > a[1] ? b : a), strong = mine.reduce((a, b) => hp(b[1], b[0]) > hp(a[1], a[0]) ? b : a), mass = (value('chassis', 'kerb_weight') || []).reduce((a, b) => a + b, 0);
      fill(facts, h('span', {}, 'Момент'), h('b', {}, `${Math.round(best[1])} Н·м при ${Math.round(best[0])} об/мин`), h('span', {}, 'Мощность'), h('b', {}, `${Math.round(hp(strong[1], strong[0]))} л.с. при ${Math.round(strong[0])} об/мин`), mass > 0 && [h('span', {}, 'Масса'), h('b', {}, `${Math.round(mass)} кг`), h('span', {}, 'Удельная мощность'), h('b', {}, `${Math.round(hp(strong[1], strong[0]) / mass * 1000)} л.с./т`)]);
    } else fill(facts, h('span', {}, 'Кривая момента в моде не указана: игра берёт стандартную.'), h('span'));

    const [q, gw, gh] = sizeCanvas(gears), ratios = value('transmission', 'ratios_forward') || [], diff = value('transmission', 'differential_ratio');
    if (gw > 120 && ratios.length && diff && limit) {
      const top = Math.ceil(topSpeed(ratios[ratios.length - 1], diff, limit) / 50) * 50 || 50, X = v => 46 + (gw - 60) * v / top, Y = r => 10 + (gh - 36) * (1 - r / limit);
      q.font = '12px Segoe UI Variable Text,Segoe UI'; q.textBaseline = 'middle'; q.lineWidth = 1;
      const every = [50, 100, 200, 500, 1000].find(s => top / s <= 8) || 2000;
      for (let v = 0; v <= top; v += every) { q.strokeStyle = '#232b34'; q.beginPath(); q.moveTo(X(v), 10); q.lineTo(X(v), gh - 26); q.stroke(); q.fillStyle = '#77828f'; q.textAlign = 'center'; q.fillText(String(v), X(v), gh - 10); }
      for (const r of [0, .5, 1]) { q.fillStyle = '#77828f'; q.textAlign = 'right'; q.fillText(String(Math.round(limit * r)), 40, Y(limit * r)); }
      let from = 0;
      ratios.forEach((r, i) => { const v = topSpeed(r, diff, limit), start = i ? limit * r / ratios[i - 1] : 0; q.strokeStyle = i % 2 ? '#5fb3ff' : '#eef1f4'; q.lineWidth = 2; q.beginPath(); q.moveTo(X(from), Y(start)); q.lineTo(X(v), Y(limit)); if (i + 1 < ratios.length) q.lineTo(X(v), Y(limit * ratios[i + 1] / r)); q.stroke(); from = v; });
    }
    setText(gearNote, wheel()[1] ? 'Скорость в км/ч на пределе оборотов, без учёта сопротивления воздуха.' : 'Скорость в км/ч примерная: размер колёс станет известен, когда пилот сядет в эту машину.');
  }
  const near = e => { if (!plot || !setup()) return -1; let best = -1, d = 14; plot.pts.forEach((p, i) => { const k = Math.hypot(plot.X(p[0]) - e.offsetX, plot.Y(p[1] * plot.T / plot.topT) - e.offsetY); if (k < d) { d = k; best = i; } }); return best; };
  power.addEventListener('pointerdown', e => { grab = near(e); if (grab >= 0) power.setPointerCapture(e.pointerId); });
  power.addEventListener('pointermove', e => {
    if (grab < 0) { power.style.cursor = near(e) >= 0 ? 'ns-resize' : ''; return; }
    const share = clamp((1 - (e.offsetY - 10) / (power.clientHeight - 36)) * plot.topT / plot.T, 0, 1.5), n = curve().map(p => [...p]);
    n[grab][1] = +share.toFixed(3); edit('engine', 'torque_curve', n, { quiet: true });
  });
  const drop = () => { if (grab >= 0) { grab = -1; editor(); drawCharts(); } };
  power.addEventListener('pointerup', drop); power.addEventListener('pointercancel', drop);

  // ---- state of the mod in the game
  function showStatus() {
    const d = st.data, c = car();
    if (!d || !c) { fill(status); status.classList.add('hidden'); return; }
    status.classList.remove('hidden');
    const cmp = current() === c.id && S.live.state.setup ? S.live.state.setup.state : '';
    const text = d.error ? d.error : d.status === 'none' ? 'Настроек в игре нет: все машины заводские.' : d.status === 'installed' ? 'Настройки записаны в мод «PitWall Setup».' : 'Есть изменения, которых ещё нет в игре.';
    const proof = { setup: ['green', 'Игра подтвердила: машина едет с этой настройкой.'], factory: ['yellow', 'Машина в игре заводская. Загрузите профиль заново и поставьте «PitWall Setup» в списке модов выше машин.'], other: ['yellow', 'Игра сообщает другие значения: их меняет ещё какой-то мод.'] }[cmp];
    const physics = d.physicsCar && d.physicsCar !== c.id && setup() && setup().values.physics;
    fill(status, h('div.grow', {}, h('div', { class: d.error ? 'red' : d.status === 'changed' ? 'yellow' : '' }, text), proof && h('div.' + proof[0], {}, proof[1]), physics && h('div.dim', {}, 'Тормоза и подвеска этой настройки начнут действовать после установки.')),
      h('button', { class: d.status === 'changed' || physics ? 'primary' : '', disabled: d.status === 'none' && !setup(), onclick: act(async () => { clearTimeout(saving); await rpc('garage.save', { car: st.car, ...stored() }); st.data = await rpc('garage.install', { car: st.car }); render(); toast(st.data.status === 'none' ? 'Готово. Мод «PitWall Setup» теперь пустой: все машины заводские' : 'Готово. «PitWall Setup» должен стоять выше машин. Загрузите профиль в игре заново', { ms: 8000 }); }) }, 'Установить в игру'));
  }
  function render() {
    const d = st.data;
    if (!d) { fill(main, h('div.empty', {}, 'Чтение модов…')); return; }
    if (!car()) st.car = (d.cars.find(c => c.id === current()) || d.cars[0] || {}).id || '';
    const now = current(), found = d.cars.some(c => c.id === now);
    fill(list, now && !found && h('div.pad.dim', {}, 'Пилот сейчас в машине ', h('b', { style: 'color:var(--ink)' }, S.live.state.vehicle), '. Её мода в папках нет.'),
      d.cars.map(c => h('button.item.caritem', { 'aria-current': String(c.id === st.car), onclick: () => { st.car = c.id; render(); } }, c.icon ? h('img', { src: c.icon, alt: '' }) : null, h('span', {}, h('b', {}, c.name), c.id === now && h('span.now', {}, 'Сейчас за рулём')))));
    fill(foot, h('div.row.wrap', {}, h('button', { onclick: act(async () => { st.data = await rpc('garage.scan'); render(); toast('Машин найдено: ' + st.data.cars.length); }) }, 'Обновить список'), !S.demo && !S.link.remote && h('button', { onclick: act(async () => { st.data = await rpc('garage.addFolder'); render(); }) }, 'Добавить папку')),
      d.folders.map(f => h('div.folder', {}, h('span.dim.ell', { title: f.path }, f.own ? (f.exists ? 'Папка модов игры' : 'Папки модов игры ещё нет') : f.path), !f.own && !S.link.remote && h('button.quiet.icon', { 'aria-label': 'Убрать папку', onclick: act(async () => { st.data = await rpc('garage.removeFolder', { path: f.path }); render(); }) }, '×'))),
      d.unreadable.length > 0 && h('div.yellow', { title: d.unreadable.join('\n') }, 'Не открылись файлы: ' + d.unreadable.length));
    if (!car()) { side.classList.add('hidden'); fill(main, h('div.empty', {}, h('h2', {}, 'Машин пока нет'), h('p', {}, 'Положите мод машины в папку модов игры или добавьте другую папку слева. Вспомогательные моды в списке не показываются.'))); showStatus(); return; }
    side.classList.remove('hidden');
    editor(); showStatus(); drawCharts();
  }
  fill(side, h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Момент и мощность'), h('span.dim', {}, h('i.key', { style: 'background:#eef1f4' }), 'Н·м', h('i.key', { style: 'background:#5fb3ff;margin-left:12px' }), 'л.с.')), power, facts, curveNote),
    h('div.card', {}, h('h2', {}, 'Скорость по передачам'), gears, gearNote));
  const el = h('div.garage', {}, h('aside.panel', {}, list, foot), main, side, status);
  const watch = new ResizeObserver(() => requestAnimationFrame(drawCharts)); watch.observe(power); watch.observe(gears);
  render();
  const load = act(async () => { st.data = await rpc('garage.state'); render(); });
  load();
  return { el, live(l) { const k = l.state ? l.state.carId + JSON.stringify(l.state.setup) : ''; if (k !== liveKey) { liveKey = k; if (st.data) render(); } }, refresh() { if (S.garage) { st.data = S.garage; S.garage = null; render(); } }, destroy() { watch.disconnect(); }, api: { edit, value, render, store, stored, setCar(id) { st.car = id; render(); } } };
}
