// ---- end-to-end check inside the real window: PitWall-ETS2.exe --selftest <part> --data <dir>---------
async function selftest(part) {
  const begin = performance.now();
  const report = [], sleep = ms => new Promise(r => setTimeout(r, ms));
  const check = (name, ok, extra) => report.push({ name, ok: !!ok, extra: extra === undefined ? null : extra, at: Math.round(performance.now() - begin) });
  const shot = async name => { await sleep(350); await rpc('dev.capture', { name }); };
  const click = text => { const b = [...document.querySelectorAll('button')].find(b => (b.textContent.trim() === text || b.getAttribute('aria-label') === text) && !b.disabled); if (!b) throw new Error('Нет кнопки ' + text); b.click(); };
  const overflow = () => [...document.querySelectorAll('#top *,#view *')].filter(e => !e.closest('.ell') && !/SELECT|OPTION|INPUT|TEXTAREA|CANVAS/.test(e.tagName) && e.scrollWidth > e.clientWidth + 2 && getComputedStyle(e).overflowX === 'visible' && e.clientWidth > 0 && getComputedStyle(e).display !== 'inline').slice(0, 5).map(e => e.tagName + '.' + e.className);
  window.addEventListener('error', e => check('js error', false, e.message));
  window.addEventListener('unhandledrejection', e => check('rejection', false, String(e.reason)));
  const finish = () => rpc('dev.quit', { ok: report.every(r => r.ok), report });
  setTimeout(() => { check('time limit', false); finish(); }, 50000);
  try {
    const until = async (f, ms) => { for (let t = 0; t < ms; t += 50) { if (f()) return true; await sleep(50); } return false; };
    check('live', await until(() => S.live && S.live.connection === 'live', 5000));
    check('demo seeded', S.tracks.length === 1 && S.runs.length === 6);
    await selectTrack(S.tracks[0].id);
    await until(() => S.live.race.phase === 'idle', 2000); await sleep(100);
    if (part === 'race') {
    click('Ждать старт');
    check('approach', await until(() => S.live.race.phase === 'approach', 1000)); await shot('race-approach'); await rpc('dev.hud', { name: 'hud-approach' });
    check('lights', await until(() => S.live.race.phase === 'lights' && S.live.race.lights >= 3, 40000), S.live.race.phase); await shot('race-lights'); await rpc('dev.hud', { name: 'hud-lights' });
    check('running', await until(() => S.live.race.phase === 'running', 9000));
    await sleep(6000); check('delta', S.live.race.delta != null, S.live.race.delta); check('race overflow', !overflow().length, overflow()); await shot('race-running'); await rpc('dev.hud', { name: 'hud-running', message: 'Бокс в конце круга' }); await sleep(200);
    }
    if (part === 'editor') {
    go('tracks'); await sleep(300);
    const v = S.view, c = v.map, before = Draft.track.gates.length;
    v.api.setMode('gate');
    const p = Draft.track.path[80], ev = { x: p[0] + 3, z: p[1], px: 0, py: 0 };
    v.api.onpointer('hover', ev); v.api.onpointer('down', ev); v.api.onpointer('up', ev);
    check('gate added in route order', Draft.track.gates.length === before + 1 && v.api.sel() > 0 && v.api.sel() < before, v.api.sel());
    v.api.setMode('select'); check('tracks overflow', !overflow().length, overflow()); await shot('tracks');
    click('Отменить'); check('undo', Draft.track.gates.length === before);
    click('Вернуть'); check('redo', Draft.track.gates.length === before + 1);
    // Mouse drag through real DOM events.
    v.api.step(Draft.undo, Draft.redo);
    const g0 = { ...Draft.track.gates[1] }, [sx, sy] = c.toScreen(g0.x, g0.z), r = c.canvas.getBoundingClientRect();
    const fire = (type, x, y) => c.canvas.dispatchEvent(new PointerEvent(type, { clientX: r.left + x, clientY: r.top + y, button: 0, pointerId: 1, bubbles: true }));
    const cap = c.canvas.setPointerCapture; c.canvas.setPointerCapture = () => {};
    fire('pointerdown', sx, sy); fire('pointermove', sx + 30, sy); fire('pointerup', sx + 30, sy); c.canvas.setPointerCapture = cap;
    check('gate dragged', Math.abs((Draft.track.gates[1].x - g0.x) * c.scale - 30) < 1.5, (Draft.track.gates[1].x - g0.x) * c.scale);
    v.api.step(Draft.undo, Draft.redo); check('drag is one undo step', Math.abs(Draft.track.gates[1].x - g0.x) < 1e-6);
    const opening = v.api.open(newTrack()); await sleep(100); if ($('#dialog').open) click('Не сохранять'); await opening;
    check('new track', Draft.track.id === '' && !Draft.track.gates.length);
    v.api.change(t => { t.name = 'Проверка'; t.circuit = false; t.path = [[0, 0], [0, -400], [300, -400]]; });
    click('Разделить на секторы'); await sleep(100); $('#dialog input').value = '3'; click('Разделить'); await sleep(100);
    check('split sprint', Draft.track.gates.length === 4 && Math.abs(Draft.track.gates[0].heading) < 1e-6, Draft.track.gates.map(g => [g.x, g.z, g.heading]));
    await v.api.save(); check('saved', S.tracks.length === 2 && !Draft.dirty);
    }
    if (part === 'archive') {
    go('runs'); await sleep(200); check('runs table', document.querySelectorAll('tbody tr').length === S.runs.length); check('runs overflow', !overflow().length, overflow()); await shot('runs');
    const n = S.runs.length; document.querySelectorAll('tbody input')[0].click(); click('Удалить'); check('deleted', await until(() => S.runs.length === n - 1, 1000));
    click('Вернуть'); check('restored', await until(() => S.runs.length === n, 1000));
    const [a, b] = S.runs.filter(r => r.finished).map(r => r.id);
    openReplay(a, b); await S.view.api.ready; S.view.api.seek(60);
    const st = S.view.api.state(), last = st.ref.delta.filter(x => x != null).pop();
    check('delta ends with the time gap', Math.abs(last - (runById(a).total - runById(b).total)) < .1, [last, runById(a).total - runById(b).total]);
    check('replay overflow', !overflow().length, overflow()); await shot('replay');
    S.view.api.setPlaying(true); await sleep(1000); S.view.api.setPlaying(false); check('playback', Math.abs(S.view.api.state().time - 61) < .4, S.view.api.state().time);
    for (const k of ['pit', 'profile', 'settings']) { go(k); await sleep(700); check(k + ' overflow', !overflow().length, overflow()); await shot(k); }
    let refused = false; try { await rpc('game.command', { commands: ['quit'] }); } catch { refused = true; } check('unknown console command refused', refused);
    }
  } catch (e) { check('exception', false, e.stack || String(e)); }
  await finish();
}
