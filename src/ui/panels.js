// ---- editor of panels, and the window that shows one ---------------------------------------------
const Panel = { id: '', pick: -1 };
// Something to look at while the game is off.
const SamplePanelData = { connection: 'live', car: { speed: 44, rpm: 1650, gear: 5, throttle: .8, brake: 0, fuel: 320 }, race: { delta: -.24, run: { elapsed: 83.4, lap: 2, plannedLaps: 5, left: 3400, passes: [{ segment: 21.37 }] } },
  state: { rpmLimit: 2500, revZones: [1500, 2100, 2350], fuelCapacity: 600, waterTemp: 88, oilTemp: 102, brakeTemp: 240, wear: [.02], lowBeam: true, parkingBrake: false, fuelWarning: true } };
const panelLang = () => Lang.en ? 'en' : 'ru', panelData = () => S.live && S.live.car ? S.live : SamplePanelData;
let panelTimer = 0;
const storePanels = () => { clearTimeout(panelTimer); panelTimer = setTimeout(act(() => rpc('panels.save', { panels: S.panels })), 300); };
const openPanel = p => act(() => rpc('window.open', { page: 'panel:' + p.id, params: { w: p.w, h: p.h } }));

function PanelsView() {
  const list = h('div.side.panel.p-list'), stage = h('div.p-stage'), props = h('div.side.panel.p-props'), view = Panels.View(), boxes = h('div.p-boxes'), paper = h('div.p-paper', {}, view.el, boxes);
  stage.append(paper);
  const now = () => S.panels.find(p => p.id === Panel.id), kindName = t => { const w = Panels.Words[panelLang()][t].split(',')[0]; return document.createTextNode(t === 'speed' ? L('Скорость') : w[0].toUpperCase() + w.slice(1)); };
  const styles = { num: 'Число', bar: 'Полоса', dial: 'Стрелка', lamps: 'Лампы', turn: 'Поворотник' };
  function add(from) {
    const [kind, turn] = from.split('.'), tall = turn === 'tall', id = Array.from(crypto.getRandomValues(new Uint8Array(8)), b => (b % 36).toString(36)).join('');
    S.panels.push({ id, name: L(kind ? ScreenLayouts.find(l => l[0] === kind)[1] : 'Моя панель'), w: tall ? 480 : 960, h: tall ? 960 : 480, items: kind ? structuredClone(Panels.Ready[kind][turn]) : [] });
    Panel.id = id; Panel.pick = -1; storePanels(); render();
  }
  const changed = () => { storePanels(); paint(); };
  function fit() { const p = now(); if (!p) return; const k = Math.min((stage.clientWidth - 32) / p.w, (stage.clientHeight - 32) / p.h); paper.style.width = p.w * k + 'px'; paper.style.height = p.h * k + 'px'; }
  function drag(e, i, resize) {
    if (e.button) return;
    e.preventDefault(); e.stopPropagation();
    if (Panel.pick !== i) { Panel.pick = i; paint(); render(true); }
    const it = now().items[i], r = paper.getBoundingClientRect(), was = { ...it }, G = Panels.GRID, box = boxes.children[i]; let moved = false;
    box.setPointerCapture(e.pointerId);
    box.onpointermove = m => {
      const dx = Math.round((m.clientX - e.clientX) / r.width * G), dy = Math.round((m.clientY - e.clientY) / r.height * G), next = resize ? { w: clamp(was.w + dx, 2, G - it.x), h: clamp(was.h + dy, 2, G - it.y) } : { x: clamp(was.x + dx, 0, G - it.w), y: clamp(was.y + dy, 0, G - it.h) };
      if (Object.keys(next).every(k => it[k] === next[k])) return;
      Object.assign(it, next); moved = true; box.classList.toggle('bad', clash(it, it)); place(box, it); place(view.el.children[i], it);
    };
    box.onpointerup = box.onpointercancel = () => { box.onpointermove = null; if (!moved) return; if (clash(it, it)) { Object.assign(it, was); paint(); toast('Там уже стоит другой прибор'); } else changed(); };
  }
  // Instruments never cover each other.
  const clash = (it, own) => now().items.some(i => i !== own && it.x < i.x + i.w && i.x < it.x + it.w && it.y < i.y + i.h && i.y < it.y + it.h);
  const place = (e, it) => { if (e) for (const [k, n] of [['left', 'x'], ['top', 'y'], ['width', 'w'], ['height', 'h']]) e.style[k] = it[n] / Panels.GRID * 100 + '%'; };
  function paint() {
    const p = now(); paper.hidden = !p; if (!p) return;
    view.show(p, panelLang()); view.live(panelData()); fit();
    fill(boxes, p.items.map((it, i) => { const b = h('div.p-box' + (i === Panel.pick ? '.on' : ''), { onpointerdown: e => drag(e, i, false) }, h('i', { onpointerdown: e => drag(e, i, true) })); place(b, it); return b; }));
  }
  function free(w, d) {                                             // the first empty place
    const G = Panels.GRID;
    for (let y = 0; y + d <= G; y++) for (let x = 0; x + w <= G; x++) if (!clash({ x, y, w, h: d })) return { x, y, w, h: d };
    return null;
  }
  function insert(t) {
    const s = Panels.Kinds[t].styles[0], sizes = t === 'rpm' ? [[24, 5], [16, 5], [12, 4], [8, 3]] : t === 'lamps' ? [[16, 4], [12, 3], [8, 2]] : t.startsWith('turn') ? [[3, 4], [2, 4], [2, 2]] : [[8, 8], [8, 5], [6, 6], [6, 4], [4, 4], [4, 3], [3, 3]];
    let spot = null; for (const [w, d] of sizes) if (spot = free(w, d)) break;
    if (!spot) { toast('Нет свободного места: уменьшите или уберите другой прибор'); return; }
    now().items.push({ t, s, ...spot }); Panel.pick = now().items.length - 1; changed(); render(true);
  }
  const removeItem = () => { now().items.splice(Panel.pick, 1); Panel.pick = -1; changed(); render(true); };
  function key(e) {
    const p = now(), it = p && p.items[Panel.pick]; if (!it || /INPUT|SELECT|TEXTAREA/.test(document.activeElement.tagName) || $('#dialog').open) return;
    if (e.key === 'Delete') { removeItem(); return; }
    const d = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key]; if (!d) return;
    e.preventDefault(); const to = { ...it, x: clamp(it.x + d[0], 0, Panels.GRID - it.w), y: clamp(it.y + d[1], 0, Panels.GRID - it.h) };
    if (!clash(to, it)) { Object.assign(it, to); changed(); }
  }
  function render(onlyProps) {
    if (!now()) { Panel.id = S.panels.length ? S.panels[0].id : ''; Panel.pick = -1; }
    const p = now(), it = p && p.items[Panel.pick], devices = S.screens && S.screens.on ? S.screens.devices : [];
    fill(list, h('div.row', {}, h('button.quiet', { onclick: () => go('settings') }, '‹ Настройки')), h('h2', {}, 'Панели'), h('p.dim', {}, 'Свои окна с приборами: на этом компьютере или на телефоне.'),
      h('select', { 'aria-label': 'Новая панель', onchange: e => { if (e.target.value) add(e.target.value === '-' ? '' : e.target.value); } }, h('option', { value: '' }, 'Новая панель'), h('option', { value: '-' }, 'Пустая'),
        ScreenLayouts.map(([k, n]) => [h('option', { value: k + '.wide' }, n), h('option', { value: k + '.tall' }, document.createTextNode(L(n) + ', ' + L('вертикально')))])),
      S.panels.map(q => h('button.p-item', { 'aria-pressed': String(q === p), onclick: () => { Panel.id = q.id; Panel.pick = -1; render(); } }, h('b.ell', {}, document.createTextNode(q.name)), h('span.dim', {}, document.createTextNode(`${q.w} × ${q.h}`)))));
    if (!onlyProps) paint();
    fill(props, !p ? h('p.dim', {}, 'Создайте панель по образцу или пустую.') : [
      h('input', { 'aria-label': 'Название', value: p.name, onchange: e => { p.name = e.target.value.trim().slice(0, 60) || p.name; storePanels(); render(true); } }),
      h('div.row', {}, [['w', 'Ширина'], ['h', 'Высота']].map(([k, n]) => h('input', { type: 'number', min: 160, max: 7680, 'aria-label': n, title: n, value: p[k], onchange: e => { p[k] = Math.round(clamp(+e.target.value || p[k], 160, 7680)); changed(); render(true); } })), h('button', { title: 'Повернуть', 'aria-label': 'Повернуть', onclick: () => { [p.w, p.h] = [p.h, p.w]; changed(); render(true); } }, '⟳')),
      devices.length > 0 && h('select', { 'aria-label': 'Размер как у устройства', onchange: e => { const d = devices[e.target.value]; if (d) { p.w = clamp(d.w, 160, 7680); p.h = clamp(d.h, 160, 7680); changed(); render(true); } } }, h('option', { value: '' }, 'Размер как у устройства'), devices.map((d, i) => h('option', { value: i }, document.createTextNode(d.name)))),
      h('button.primary', { onclick: openPanel(p) }, 'Открыть окном'),
      devices.map(d => h('button', { 'aria-pressed': String(d.layout === p.id), onclick: act(async () => { S.screens = await rpc('screens.layout', { id: d.id, layout: d.layout === p.id ? 'race' : p.id }); render(true); }) }, document.createTextNode(L('Показать на') + ' ' + d.name))),
      it && h('div.p-sel', {}, h('b', {}, kindName(it.t)), Panels.Kinds[it.t].styles.length > 1 && h('div.row.wrap', {}, Panels.Kinds[it.t].styles.map(s => h('button', { 'aria-pressed': String(it.s === s), onclick: () => { it.s = s; changed(); render(true); } }, styles[s]))), h('button.danger', { onclick: removeItem }, 'Убрать прибор')),
      h('b', {}, 'Добавить прибор'), h('div.row.wrap', {}, Object.keys(Panels.Kinds).map(t => h('button', { onclick: () => insert(t) }, kindName(t)))),
      h('button.danger', { onclick: act(async () => { if (await ask({ title: 'Удалить панель?', text: 'Её окна закроются, а устройства покажут «Гонку».', ok: 'Удалить', danger: true })) { S.panels.splice(S.panels.indexOf(p), 1); Panel.id = ''; storePanels(); render(); } }) }, 'Удалить панель')]);
  }
  const size = new ResizeObserver(fit); size.observe(stage);
  stage.addEventListener('pointerdown', () => { if (Panel.pick >= 0) { Panel.pick = -1; paint(); render(true); } });
  document.addEventListener('keydown', key);
  render();
  return { el: h('div.panels', {}, list, stage, props), live() { view.live(panelData()); }, refresh() { if (!props.contains(document.activeElement) && !list.contains(document.activeElement)) render(); }, destroy() { size.disconnect(); document.removeEventListener('keydown', key); view.destroy(); } };
}

// A window with nothing but one panel.
function PanelWindow() {
  const view = Panels.View(), el = h('div.panelwindow', {}, view.el); let shown = '';
  function refresh() {
    const p = S.panels.find(p => p.id === S.panelId);
    if (!p) { rpc('window.close').catch(() => {}); return; }
    const k = JSON.stringify([p, Lang.en]); if (k !== shown) { shown = k; view.show(p, panelLang()); }
  }
  refresh();
  return { el, live: view.live, refresh, destroy: view.destroy };
}
const panelsBlock = () => h('div.card', {}, h('div.row.between', {}, h('h2', {}, 'Свои панели'), h('button.primary', { onclick: () => go('panels') }, 'Открыть редактор')),
  h('p.dim', {}, 'Окно любого размера, в котором приборы стоят там, где вам удобно: числа, полосы и стрелки. Его можно открыть на этом компьютере или вывести на телефон.'),
  S.panels.length > 0 && h('div.row.wrap', {}, S.panels.map(p => h('button', { title: 'Открыть окном', onclick: openPanel(p) }, document.createTextNode(p.name)))));
