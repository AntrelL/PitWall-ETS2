// ---- end-to-end check inside the real window: PitWall-ETS2.exe --selftest <part> --data <dir>---------
async function selftest(part) {
  const [kind, size] = part.split('-');
  const begin = performance.now();
  const report = [], sleep = ms => new Promise(r => setTimeout(r, ms));
  const check = (name, ok, extra) => report.push({ name, ok: !!ok, extra: extra === undefined ? null : extra, at: Math.round(performance.now() - begin) });
  const shot = async name => { await sleep(350); await rpc('dev.capture', { name }); };
  const click = source => { const text = L(source), b = [...document.querySelectorAll('button')].find(b => (b.textContent.trim() === text || b.getAttribute('aria-label') === text) && !b.disabled); if (!b) throw new Error('Нет кнопки ' + text); b.click(); };
  const overflow = () => [...document.querySelectorAll('#top *,#view *')].filter(e => !(e instanceof SVGElement) && !e.closest('.ell') && !/SELECT|OPTION|INPUT|TEXTAREA|CANVAS/.test(e.tagName) && e.scrollWidth > e.clientWidth + 2 && getComputedStyle(e).overflowX === 'visible' && e.clientWidth > 0 && getComputedStyle(e).display !== 'inline').slice(0, 5).map(e => e.tagName + '.' + e.className);
  window.addEventListener('error', e => check('js error', false, e.message));
  window.addEventListener('unhandledrejection', e => check('rejection', false, String(e.reason)));
  const finish = () => rpc('dev.quit', { ok: report.every(r => r.ok), report });
  setTimeout(() => { check('time limit', false, report.length ? 'after ' + report[report.length - 1].name : ''); finish(); }, 75000);
  try {
    const until = async (f, ms) => { for (let t = 0; t < ms; t += 50) { if (f()) return true; await sleep(50); } return false; };
    if (kind === 'library') {
      const lib = async f => { let s; for (let i = 0; i < 100; i++) { s = await rpc('state'); if (f(s)) return s; await sleep(100); } return s; };
      check('connected', await until(() => S.link.ready && S.runs.length === 6, 15000), S.link); check('no demo', !S.demo);
      let s = await lib(s => s.tracks.length === 3); check('own track sent to the driver', s.tracks.some(t => t.id === 'engineers-own'), s.tracks.map(t => t.id));
      await sleep(4000);                                         // six runs are copied one by one
      const invite = S.link.invite, off = () => rpc('link.listen', { mode: 'off' }), theirs = S.runs.map(r => r.id).sort();
      await off(); s = await lib(s => !s.link.remote);
      check('library copied', s.tracks.length === 3 && JSON.stringify(s.runs.map(r => r.id).sort()) === JSON.stringify(theirs), [s.tracks.length, s.runs.length]);
      const run = await rpc('runs.get', { id: theirs[0] }); check('copied run opens', run.trace.t.length > 1000 && run.id === theirs[0]);
      const mine = s.tracks.find(t => t.id === 'engineers-own'); await sleep(1100); await rpc('tracks.save', { track: { ...mine, name: 'Edited offline' } });
      await rpc('link.connect', { invite }); await until(() => S.link.ready, 8000);
      s = await lib(s => s.link.ready && s.tracks.some(t => t.name === 'Edited offline')); check('offline edit reaches the driver', s.link.ready && s.tracks.length === 3 && s.tracks.some(t => t.name === 'Edited offline'), s.tracks.map(t => t.name));
      await rpc('tracks.delete', { id: 'engineers-own' }); await rpc('runs.delete', { ids: [theirs[0]] }); await sleep(1800);
      await off(); s = await lib(s => !s.link.remote); check('deleted on both sides', s.tracks.length === 2 && s.runs.length === 5, [s.tracks.length, s.runs.length]);
      return await finish();
    }
    if (kind === 'world') {
      // Not a part of the usual run: needs the game and "gamePath" in <data>/config.json.
      const first = S.world.status; check('roads of the game', await until(() => S.world.status === 'ready', 40000), [first, S.world]);
      go('map'); await sleep(400); const m = S.view.map, idle = () => until(() => !World.wanted.size && World.blocks && !m.dirty && performance.now() - quiet > 400, 8000); let quiet = performance.now(), seen = -1; const watch = setInterval(() => { if (World.version !== seen) { seen = World.version; quiet = performance.now(); } }, 30);
      const cost = () => { const t = performance.now(); m.layer.scale = 0; m.anim = null; m.render(); return Math.round(performance.now() - t); }, look = async (name, x, z, scale) => { m.setFollow(false); m.anim = null; m.cx = x; m.cz = z; m.scale = scale; m.dirty = true; quiet = performance.now(); await sleep(150); await idle(); const first = cost(), t = performance.now(); m.cx += 20; m.render(); check('painted ' + name, first < 1500, { firstMs: first, movedMs: Math.round(performance.now() - t), tiles: World.tiles.size }); await shot('world-' + name); };
      m.fit(EUROPE); await look('europe', m.cx, m.cz, m.scale); await look('alps', -14000, 20000, .03); await look('sicily', 14500, 70500, .06); await look('bern', -13600, 19900, .11); await look('town', -13600, 19900, .35); await look('streets', -13830, 19890, 1.6);
      const n = World.near(-13830, 19880, 60); check('line snaps to a road', n && n.off < 60, n);
      const way = await rpc('roads.route', { points: [[-13806, 19855], [-13857, 19905]] }); check('way through the network', way.legs[0].onRoad, way.legs[0].length);
      // Britain, the ferry to it, and a quick look at both kinds of way on the page of the map.
      const city = n => { const c = CITIES.find(c => c[0] === n); return [c[2], c[3]]; }, goes = async (a, b, fast) => (await rpc('roads.route', { points: [city(a), city(b)], fast })).legs[0], sum = [];
      for (const [a, b, ferry] of [['London', 'Glasgow', false], ['London', 'Paris', true]]) for (const fast of [false, true]) { const l = await goes(a, b, fast); sum.push([a, b, fast, l.onRoad, l.ferry, Math.round(l.length)]); check(`${a} - ${b} ${fast ? 'fast' : 'short'}`, l.onRoad && l.ferry === ferry, sum[sum.length - 1]); }
      const shown = await goes('London', 'Paris', true), draw0 = m.draw; m.draw = q => { q.line(shown.path, '#5fb3ff', 4); }; m.fit(shown.path); await look("ferry", m.cx, m.cz, m.scale * .6); await look('dover', -32000, -6600, .12); m.draw = draw0;
      go('settings'); await sleep(400); check('settings overflow', !overflow().length, overflow()); await shot('world-settings'); clearInterval(watch);
      return await finish();
    }
    check('live', await until(() => S.live && S.live.connection === 'live' && (kind !== 'link' && kind !== 'radio' || S.demo), kind === 'link' || kind === 'radio' ? 15000 : 5000));
    check('demo seeded', S.tracks.length === 2 && S.runs.length === 6);
    const byName = n => S.tracks.find(t => t.name === n), ring = byName('Демо-кольцо');
    // "link" and "radio" share a driver, and choosing a track ends the waiting for a start: "radio" leaves the choice to "link" when that one runs.
    if (kind === 'radio' && S.link.remote) await until(() => S.selectedTrack === ring.id, 3000);
    if (kind !== 'radio' || S.selectedTrack !== ring.id) await selectTrack(ring.id);
    await until(() => S.live.race.phase === 'idle', 2000); await sleep(100);
    const page = async (k, wait = 500) => { go(k); await sleep(wait); check(k + ' overflow', !overflow().length, overflow()); await shot(k); };
    if (kind === 'update') {
      if (S.version === '0.0.1') {
        await rpc('update.check');
        if (!await until(() => S.update.status === 'available', 20000)) { check('update offered', false, S.update); return await finish(); }
        await rpc('update.install'); await sleep(25000); check('restarted', false, S.update);   // the new copy writes the report
      } else { await rpc('update.check'); check('updated copy runs', await until(() => S.update.status === 'upToDate', 20000), { version: S.version, update: S.update }); }
    }
    if (kind === 'screens') {
      click('Ждать старт'); await until(() => S.live.race.staging && S.live.race.staging.distance < 9, 30000); await shot('startbox'); await until(() => S.live.race.phase === 'running', 45000); await sleep(1500); await shot('launch'); await sleep(10500);
      for (const k of ['race', 'board', 'garage', 'team', 'map', 'pit', 'tracks', 'runs', 'settings']) await page(k);
    }
    if (kind === 'radio') {
      // The engineer of a second pair. Transmissions really travel to the driver's program and back.
      check('quiet at first', masterVolume() === .5); S.ui.volume = 1;
      go('radio'); await sleep(300); check('off at first', Radio.state === 'off' && $('.r-talk').disabled); await shot('off');
      click('Включить'); check('turns on', await until(() => Radio.state === 'idle' && Radio.stream, 8000), [Radio.state, Radio.error]); await sleep(300); check('overflow', !overflow().length, overflow());
      const wave = Float32Array.from({ length: 800 }, (_, i) => .5 * Math.sin(i / 5)), back = fromMulaw(toMulaw(wave)); check('codec', Math.max(...wave.map((v, i) => Math.abs(v - back[i]))) < .02);
      const heard = []; on('radio', d => heard.push(d)); const button = $('.r-talk'), hold = d => button.dispatchEvent(new PointerEvent(d, { pointerId: 1, button: 0 })); button.setPointerCapture = () => {};
      const at = performance.now(); hold('pointerdown'); check('transmits', Radio.state === 'tx'); check('voice reaches the other computer', await until(() => heard.some(d => d.type === 'voice'), 1500), heard.length); const delay = performance.now() - at; check('delay', delay < 400, delay);
      await sleep(2200); await shot('talk'); hold('pointerup'); await until(() => heard.some(d => d.type === 'end'), 1000); check('button up ends it', Radio.state === 'idle' && heard[heard.length - 1].type === 'end' && heard[0].type === 'start', heard.map(d => d.type).slice(-3));
      const voice = heard.filter(d => d.type === 'voice'), loud = Math.max(...voice.map(d => Math.max(...fromMulaw(unpack(d.data)).map(Math.abs)))); check('nothing lost', voice.length > 48 && voice.length < 75, voice.length); check('voice is loud', loud > .3, loud);
      const buf = new Float32Array(2048), rms = () => { Radio.meter.getFloatTimeDomainData(buf); return Math.sqrt(buf.reduce((s, v) => s + v * v, 0) / buf.length); }, take = [...heard]; await sleep(300); check('silence when nobody talks', rms() < 1e-4, rms());
      Radio.replay(take); check('receives', await until(() => Radio.state === 'rx', 500)); let top = 0; for (let i = 0; i < 25; i++) { await sleep(40); top = Math.max(top, rms()); } check('heard', top > .05, top); await shot('receive');
      Radio.press(); check('busy while receiving', Radio.state === 'busy'); check('closes after the end', await until(() => Radio.state === 'idle', 5000), Radio.state); await sleep(500); check('squelch closes', rms() < 1e-4, rms());
      Radio.replay(take.slice(0, 20)); await sleep(500); check('lost end is not forever', await until(() => Radio.state === 'idle', 3500), Radio.state);
      const at0 = S.live.car, far = m => [{ id: 'p', name: 'P', kind: 'pit', x: at0.x + m, z: at0.z }], keep = S.markers; S.markers = []; const none = Radio.weakness(); S.markers = far(300); const near0 = Radio.weakness(); S.markers = far(3400); const mid = Radio.weakness(); S.markers = far(9000); const edge = Radio.weakness(); S.markers = keep;
      check('signal weakens with distance', none === 0 && near0 === 0 && mid > .4 && mid < .6 && edge === 1, [none, near0, mid, edge]);
      const own = radioMhz(radioSet()); $('.r-memory button:nth-child(2)').click(); await sleep(300); check('another channel', radioMhz(radioSet()) !== own); Radio.replay(take); await sleep(400); check('another frequency is not heard', Radio.state === 'idle'); await sleep(2600);
      const quiet = Radio.live; S.ui.radio = { ...radioSet(), scan: true }; Radio.replay(take); await sleep(400); check('all channels are heard', Radio.state === 'rx' && radioMhz(radioSet()) !== own && Radio.live === own, [Radio.state, Radio.live]);
      await until(() => Radio.state === 'idle', 5000); check('answers where it was called', Radio.next() === own); Radio.called.at -= 7000; check('then returns to its own channel', Radio.next() === quiet && quiet !== own, Radio.next()); S.ui.radio = { ...radioSet(), scan: false };
      const f = $('.r-freq'); f.value = '461,33'; f.dispatchEvent(new Event('change')); await sleep(200); check('step 12.5 kHz', Math.abs(radioMhz(radioSet()) - 461.325) < 1e-6 && (await rpc('state')).ui.radio.memory[1] === radioMhz(radioSet()), radioSet().memory);
      Radio.unplugged(Radio.stream); check('microphone pulled out', !Radio.stream && Radio.error); check('and found again', await until(() => Radio.stream && !Radio.error, 4000), Radio.error);
      const car0 = S.live.car, node = Radio.car, link0 = S.link, cabin = async (car, remote) => { for (let i = 0; i < 8; i++) { S.live.car = { ...car0, ...car }; S.link = { ...S.link, remote }; Radio.cabin();   /* events put the real values back meanwhile */ await sleep(50); } return [node.engine[1].o.frequency.value, node.load.gain.value, node.wind.gain.value]; };
      const slow = await cabin({ rpm: 1000, throttle: 0, speed: 0 }, ''), fast = await cabin({ rpm: 6000, throttle: 1, speed: 50 }, ''), pit = await cabin({ rpm: 6000, throttle: 1, speed: 50 }, 'x'); S.link = link0;
      check('car noise follows the car', fast[0] > slow[0] * 2 && fast[1] > slow[1] && fast[2] > slow[2] && slow[1] > 0, [slow, fast]); S.link = { ...S.link, remote: '' }; S.gameSound = true; const real = await cabin({ rpm: 6000, throttle: 1, speed: 50 }, ''), realGain = node.game.gain.value, inside = new AnalyserNode(Radio.ctx, { fftSize: 2048 }); Radio.game.connect(inside);
      const tone8 = Int16Array.from({ length: 320 }, (_, i) => 8000 * Math.sin(2 * Math.PI * 200 * i / RATE)), box = new Float32Array(2048), level = () => { inside.getFloatTimeDomainData(box); return Math.sqrt(box.reduce((s, v) => s + v * v, 0) / box.length); }; let most = 0;
      for (let i = 0; i < 12; i++) { Radio.hear(pack(new Uint8Array(tone8.buffer))); await sleep(35); most = Math.max(most, level()); }
      check('real sound of the game instead', real[1] < 1e-4 && real[2] < 1e-4 && realGain > .02 && most > .1 && most < .25, [real, realGain, most]); await sleep(500); check('it stops with the pieces', level() < 1e-3, level()); S.gameSound = false; S.link = link0;
      check('no car noise from the pit wall', pit[1] < fast[1] * .05 && pit[2] < fast[2] * .05, pit); S.live.car = car0;
      // The driver's side: spoken prompts and beeps.
      const said = [], say = Radio.say; Radio.say = t => said.push(t); const st = (forward, o = {}) => Radio.guide({ phase: 'approach', staging: { forward, side: 0, distance: Math.abs(forward), inBox: Math.abs(forward) < 1.5, stopped: false, headingError: 0, ...o } });
      for (let d = 60; d > -3; d -= .5) st(d, d > 9 && d < 20 ? { side: 3 } : {}); Radio.say = say; check('prompts', JSON.stringify(said) === JSON.stringify(['50', '30', '20', '20, левее', '10, левее', '10', '5', '3', '2', 'Стоп', 'Назад 2', 'Назад 3']), said);
      const ru = { lang: 'ru-RU' }, gb = { lang: 'en-GB' }; check('prompts choose a voice', Radio.voice([gb, ru]).voice === ru && !Radio.voice([gb, ru]).en && Radio.voice([gb]).en && !Radio.voice([]).voice && Lang.find('20, левее', 0) === '20, left', Lang.find('20, левее', 0));
      const beeps = [], tone = Radio.tone, link = S.link; let clock = 0; S.link = { ...link, remote: false }; Radio.tone = (l, d) => beeps.push([l[0][0], +(clock + d + (Radio.ctx.outputLatency || Radio.ctx.baseLatency || 0)).toFixed(2)]); Radio.cues = null;
      for (; clock < 8.2; clock += .045) Radio.countdown(clock < 2 ? { phase: 'staged', countdown: { light: 2 - clock } } : clock < 8 ? { phase: 'lights', countdown: { light: 2 - clock, go: 8 - clock } } : { phase: 'running' });
      Radio.tone = tone; S.link = link; const due = [[440, 1], [620, 2], [620, 3], [620, 4], [620, 5], [620, 6], [1000, 8]];
      check('start signals on time', beeps.length === 7 && beeps.every((b, i) => b[0] === due[i][0] && Math.abs(b[1] - due[i][1]) < .03), beeps);
      for (const from of ['engineer', 'driver']) await rpc('pit.message', { text: 'Бокс', from }); check('both sides write into the log', await until(() => S.log.some(e => e.text === 'Инженер: Бокс') && S.log.some(e => e.text === 'Пилот: Бокс'), 1500), S.log.slice(0, 3));
      const gain = v => { S.ui.volume = v; return loudness(); }, loud0 = S.ui.volume; check('master volume', gain(0) === 0 && gain(1) === 1 && Math.abs(gain(.5) - .25) < 1e-9 && !radioSet().voice); S.ui.volume = loud0; go('race'); $('.volumebox button').click(); check('volume panel opens', !$('.volume').hidden && !overflow().length, overflow()); await shot('volume'); $('.volumebox button').click(); go('radio');
      check('zones set by car.exe arrive', await until(() => S.live.state.revZones.join() === '3100,5200,7100', 6000), S.live.state.revZones);
      // The driver's mode of the program.
      go('settings'); await sleep(200); click('Пилот'); check('driver screen', await until(() => S.viewName === 'driver' && document.querySelectorAll('nav button').length === 5, 1500)); await sleep(300); check('driver overflow', !overflow().length, overflow()); await shot('driver');
      go('settings'); await sleep(200); click('Инженер'); check('engineer again', await until(() => document.querySelectorAll('nav button').length === 10, 1500), document.querySelectorAll('nav button').length); go('radio'); await sleep(200);
      click('Выключить'); check('turns off', await until(() => Radio.state === 'off' && !Radio.stream, 1000));
    }
    if (kind === 'grid') {
      // Numbers for the eye: calm under a trembling hand, immediate on a real move, exact at the ends.
      let t = 10, shown = new Set(); calmed.clear(); for (let i = 0; i < 80; i++) shown.add(percent('x', .3 + (i % 2 ? .012 : -.012), t += .05));
      check('steady hand, steady number', shown.size <= 2, [...shown]); let n = 0; while (Math.abs(percent('x', .8, t += .05) - 80) > 2 && n < 40) n++; check('real move shows at once', n <= 3, n);
      percent('x', 0, t += .05); check('zero is exact', percent('x', 0, t += .05) === 0);
      // The car glides: 20 positions a second arriving unevenly become even steps of 60 frames, a jump of the game is not smeared.
      const gl = new Glide(), steps = []; let sent = 0, seen = null;
      for (let now = 1000; now < 5000; now += 1000 / 60) { while (1000 + sent * 50 + (sent % 3) * 9 <= now) { gl.push({ t: 7 + sent * .05, x: sent, z: 0, h: ((.99 + sent * .001) % 1), speed: 20 }, 1000 + sent * 50 + (sent % 3) * 9); sent++; } const c = gl.at(now); if (now > 2500) steps.push(c.x - seen); seen = c.x; }
      check('car glides evenly', Math.min(...steps) > .2 && Math.max(...steps) < .47, [Math.min(...steps), Math.max(...steps)]);
      gl.push({ t: 7 + sent * .05, x: 9000, z: 0, h: 0, speed: 20 }, 5000); check('a jump is immediate', gl.at(5001).x === 9000);
      // Six places in two columns: the program and the map agree, the driver stops in the chosen one.
      const track = structuredClone(trackById(S.selectedTrack)); track.grid = { slots: 6, first: 5, spacing: 9, tolerance: 1, poleRight: false };
      S.tracks = (await rpc('tracks.save', { track })).tracks; await selectTrack(track.id); go('race'); await sleep(300);
      const pick = $('select[aria-label="Место на решётке"]'); check('place can be chosen', pick.options.length === 6 && pick.offsetWidth > 0); pick.value = 3; pick.dispatchEvent(new Event('change'));
      check('place chosen', await until(() => S.live.race.slot === 3, 1000)); click('Ждать старт');
      check('same place in the program and on the map', await until(() => { const s = S.live.race.staging, p = gridSlot(trackById(track.id), 3); return s && Math.hypot(s.x - p.x, s.z - p.z) < .05; }, 1000), [S.live.race.staging, gridSlot(trackById(track.id), 3)]);
      await until(() => S.live.race.staging && S.live.race.staging.distance < 14, 110000); await shot('approach');
      check('stops in the place', await until(() => S.live.race.phase === 'lights', 15000), S.live.race); check('grid overflow', !overflow().length, overflow()); await shot('grid');
      const m = S.view.map; m.fit(Array.from({ length: 6 }, (_, i) => gridSlot(trackById(track.id), i)).map(p => [p.x, p.z])); m.scale = 11; await sleep(200); await shot('grid-map');
      check('starts', await until(() => S.live.race.phase === 'running', 9000)); await sleep(1500); check('place is fixed during a run', await rpc('race.slot', { slot: 1 }).then(() => false, () => true)); await rpc('race.stop');
      go('tracks'); await sleep(500); check('editor overflow', !overflow().length, overflow()); await shot('grid-editor');
    }
    if (kind === 'garage') {
      go('garage'); const v = S.view.api; await until(() => GarageState.data, 3000);
      const d = () => GarageState.data, id = 'demo.gt', file = 'transmission/seq6.sii';
      check('demo car found', d().cars.length === 1 && d().cars[0].id === id && S.live.state.carId === id, d().cars.map(c => c.id));
      check('nothing installed', d().status === 'none' && S.live.state.setup.state === 'unknown', [d().status, S.live.state.setup]);
      await v.store({ active: 'a', setups: [{ id: 'a', name: 'Дождь', values: {} }] }); v.render();
      const input = name => document.querySelector(`.garage input[aria-label="${name}"]`), type = async (e, x) => { e.value = x; e.dispatchEvent(new Event('change')); await sleep(300); };
      await type(input('Главная передача'), 4.4); check('value stored', d().setups[id].setups[0].values[file].differential_ratio === 4.4 && d().status === 'changed', d().setups);
      await type(input('Крутящий момент'), 1e9); check('limited to the allowed range', d().setups[id].setups[0].values['engine/flat6.sii'].torque === 20000, d().setups[id]); await type(input('Крутящий момент'), 3100);
      await type(input('Баланс тормозов вперёд'), 1.3);
      let refused = false; try { await rpc('garage.save', { car: id, active: 'a', setups: [{ id: 'a', name: 'x', values: { [file]: { differential_ratio: 'a }' } } }] }); } catch { refused = true; } check('bad value refused', refused);
      check('game still factory', await until(() => S.live.state.setup.state === 'factory', 1000), S.live.state.setup);
      // Zones of the rev counter: calculated for this engine, then set by hand.
      check('zones calculated', S.live.state.revZones.length === 3 && Math.abs(S.live.state.revZones[1] - 6500) < 20, S.live.state.revZones);
      await type(input('Переключение, от'), 6500); check('own zones in use', await until(() => S.live.state.revZones[1] === 6500, 1000), S.live.state.revZones); check('setups untouched by zones', d().setups[id].setups.length === 1);
      await type(input('Опасная, от'), 100); check('wrong order refused', S.live.state.revZones[2] > 7000, S.live.state.revZones); await shot('garage-zones');
      click('↺ Рассчитать по двигателю'); check('calculated again', await until(() => Math.abs(S.live.state.revZones[1] - 6500) < 20, 1000), S.live.state.revZones);
      // A point of the curve follows the mouse.
      const c = $('.powerchart'); check('chart has a curve', c.height > 100); await shot('garage-changed');
      click('Установить в игру'); check('installed', await until(() => d().status === 'installed', 3000), [d().status, d().error]);
      check('confirmed by the game', await until(() => S.live.state.setup.state === 'setup', 1000), S.live.state.setup); await shot('garage-installed');
      check('garage overflow', !overflow().length, overflow());
      // History, a preset and a new setup made from it.
      const hist = d().setups[id].setups[0].history; check('changes are kept', hist.length >= 3 && hist.some(e => e.key === 'differential_ratio' && e.now === 4.4 && e.by === 'engineer'), hist);
      click('Сохранить настройку как пресет'); await sleep(100); $('#dialog input').value = 'Мокрая'; click('Сохранить'); check('preset saved', await until(() => d().presets.length === 1, 2000), d().presets); await sleep(200);
      click('Взять'); check('setup from a preset', await until(() => d().setups[id].setups.length === 2, 2000) && d().missing.length === 0 && v.stored().active === d().setups[id].setups[1].id && d().setups[id].setups[1].values[file].differential_ratio === 4.4, d().setups[id]);
      $('.garage .setup').scrollTop = 1e6; await shot('garage-presets'); check('presets overflow', !overflow().length, overflow());
      // Accounts of the team.
      go('team'); await sleep(200); click('Деньги'); await sleep(300); const line = async (kind, sum) => { $('.teamform select').value = kind; $('.teamform input.num').value = sum; $('.teamform button').click(); await sleep(250); };
      await line('fuel', '1 200'); await line('prize', '5000'); await line('repair', '+300'); await line('fine', 'x');
      check('journal of the team', S.team.entries.length === 3 && S.team.totals.all.balance === 4100 && S.team.totals.all.expense === 1200, S.team); check('team overflow', !overflow().length, overflow()); await shot('team');
      $('.team tbody button').click(); check('entry deleted', await until(() => S.team.entries.length === 2, 1000)); go('garage'); await until(() => $('.garage .setuphead'), 2000); const w = S.view.api;
      await w.store({ ...w.stored(), active: '' }); w.render(); await sleep(200); click('Установить в игру'); check('mod removed', await until(() => d().status === 'none', 3000), d().status);
    }
    if (kind === 'mods') {
      // Not a part of the usual run: put real mods into <data>/demo/mod first. Every car gets a setup and goes into the mod.
      go('garage'); const v = S.view.api; await until(() => GarageState.data, 10000);
      for (const c of GarageState.data.cars) {
        const values = {};
        for (const kind of ['engine', 'transmission', 'chassis']) for (const p of c[kind].filter(p => p.readable)) {
          const q = p.values, out = values[`${kind}/${p.file}`] = {};
          if (q.torque) out.torque = Math.round(q.torque * 1.1); if (q.differential_ratio) out.differential_ratio = +(q.differential_ratio * 1.05).toFixed(3); if (q.ratios_forward) out.ratios_forward = q.ratios_forward.map(r => +(r * 1.01).toFixed(3)); if (q.kerb_weight) out.kerb_weight = q.kerb_weight.map(w => Math.round(w * .9));
        }
        v.setCar(c.id); await sleep(200); await shot('car-' + c.id + '-factory');
        await v.store({ active: 'a', setups: [{ id: 'a', name: 'Проба', values }] }); v.render(); await sleep(200); await shot('car-' + c.id);
        GarageState.data = await rpc('garage.install', { car: c.id }); check(c.name + ' installed', GarageState.data.status === 'installed' && !GarageState.data.error, GarageState.data.error);
        check(c.id + ' overflow', !overflow().length, overflow());
      }
    }
    if (kind === 'link') {
      // This copy is the engineer; the driver is another copy of the program with its own data.
      check('engineer side', S.link.remote && S.link.ready && S.demo && !S.dataDir.includes('driver'), S.link);
      check('delay measured', await until(() => S.link.delay >= 0, 4000) && S.link.delay < 250, S.link.delay);
      await rpc('race.reference', { id: '' }); click('Ждать старт'); check('driver starts', await until(() => S.live.race.phase === 'running', 45000), S.live.race.phase); await sleep(1500); await shot('race');
      { const l = structuredClone(S.live), on = () => [...document.querySelectorAll('.lamprow .on')].map(e => e.dataset.lamp).join(); Object.assign(l.state, { leftBlinker: true, rightBlinker: false, hazard: false, lowBeam: true, highBeam: true, parkingBrake: true, fuelWarning: false, oilWarning: false, waterWarning: false, batteryWarning: false, accel: [-9.81, 0, 0] });
        S.view.live(l); check('lamps on the race page', on() === 'lowBeam,turnLeft,highBeam,parkingBrake', on()); check('g-force on the race page', $('.gforce').textContent === 'Перегрузка 1.0 g', $('.gforce').textContent); check('race overflow with lamps', !overflow().length, overflow());
        const view = S.view, real = view.live; view.live = () => {}; for (const [d, name, cls] of [[6, 'Занос 6°', 'blue'], [-24, 'Занос 24°', 'yellow']]) { l.car.drift = d; l.car.slip = 0; for (let i = 0; i < 30; i++) { real(l); await sleep(40); } const e = $('.slip .sliptext'); check('drift ' + d, e.textContent === name && e.classList.contains(cls), e.className + ' ' + e.textContent); await shot('drift' + d); }
        // Around the limit the mark must neither blink nor stay for ever.
        const e = $('.slip .sliptext'); let turns = 0, was = ''; for (let i = 0; i < 60; i++) { l.car.drift = 3.5 + 1.4 * Math.sin(i * .9); real(l); const now = e.textContent.startsWith('Занос'); if (was !== '' && was !== now) turns++; was = now; await sleep(33); } check('drift does not blink', turns <= 1, turns);
        l.car.drift = 0; for (let i = 0; i < 50; i++) { real(l); await sleep(40); } check('drift goes away', e.textContent === 'Без скольжения', e.textContent); view.live = real; }
      let last = S.live, frames = 0, gap = 0, at = performance.now(); const count = () => { if (S.live !== last) { last = S.live; frames++; const t = performance.now(); gap = Math.max(gap, t - at); at = t; } };
      const timer = setInterval(count, 4); at = performance.now(); const full = await rpc('runs.get', { id: S.runs[0].id }); await sleep(2000); clearInterval(timer);
      check('live data keeps coming', frames > 25 && gap < 400, { frames, gap }); check('run received', full.trace.t.length > 1000, full.trace.t.length);
      if (S.hudAvailable) await rpc('pit.hud', { on: true }); await rpc('pit.message', { text: 'Бокс' }); check('message in the log', await until(() => S.log.some(e => e.text.includes('Бокс')), 1500)); await rpc('pit.hud', { on: false });
      for (const [m, p] of [['saves.list', {}], ['game.setPath', { path: 'C:\\' }], ['garage.addFolder', {}], ['demo.set', { on: false }]]) { let e = ''; try { await rpc(m, p); } catch (x) { e = x.message; } check(m + ' refused', e === 'Это можно сделать только на компьютере пилота', e); }
      go('garage'); check('garage of the driver', await until(() => GarageState.data && GarageState.data.cars.length === 1, 3000)); await shot('garage');
      const t = await rpc('tracks.save', { track: { ...structuredClone(ring), id: '', name: 'От инженера' } }); check('track saved at the driver', t.tracks.some(x => x.name === 'От инженера')); await rpc('tracks.delete', { id: t.id });
      go('settings'); await sleep(400); check('settings overflow', !overflow().length, overflow()); await shot('settings');
      click('12 часов'); check('12 hours', await until(() => S.ui.h12 && /^\d+:\d\d [AP]M$/.test(Panels.nowText()) && Panels.dayTime(0, 5) === '12:05 AM' && Panels.dayTime(12, 5) === '12:05 PM', 1000), Panels.nowText()); go('race'); await sleep(400); check('clock on the map', $('.daytime b').textContent === Panels.nowText(), $('.daytime').textContent); await shot('race-clock12');
      go('settings'); await sleep(300); click('24 часа'); check('24 hours', await until(() => /^\d\d:\d\d$/.test(Panels.nowText()) && Panels.dayTime(0, 5) === '00:05', 1000), Panels.nowText()); await sleep(200);
      click('Включить', $('.phones')); check('phone code', await until(() => $('.phones canvas.qr') && S.screens.on, 2000), S.screens); check('phone card overflow', !overflow().length, overflow()); await shot('phone-card');
      go('panels'); const fresh = $('.p-list select'); fresh.value = 'dials.wide'; fresh.dispatchEvent(new Event('change')); await sleep(400); check('panel from a template', S.panels.length === 1 && $('.p-paper svg') && document.querySelectorAll('.p-box').length === 9 && document.querySelectorAll('.p-paper .turn').length === 2, S.panels);
      { const c = $('.p-paper .lamps').getBoundingClientRect(); check('lamps inside', [...document.querySelectorAll('.p-paper .lamps svg')].every(e => { const r = e.getBoundingClientRect(); return r.top >= c.top - 1 && r.bottom <= c.bottom + 1 && r.left >= c.left - 1 && r.right <= c.right + 1; })); await shot('panels-dials'); }
      // Every hole but the clock is filled, so nothing fits; without the clock there is one place.
      const own1 = S.panels[0].items; own1.push({ t: 'throttle', s: 'bar', x: 0, y: 19, w: 3, h: 5 }, { t: 'brake', s: 'bar', x: 21, y: 19, w: 3, h: 5 }); click('Тормоз'); await sleep(100); check('full panel refuses', own1.length === 11, own1.length); own1.splice(own1.findIndex(i => i.t === 'time'), 1); click('Газ'); await sleep(100);
      const its = S.panels[0].items, cover = its.some((a, i) => its.some((b, j) => i < j && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h)); check('instrument added to a free place', its.length === 11 && its[10].t === 'throttle' && !cover && $('.p-sel'), its); check('panels overflow', !overflow().length, overflow()); await sleep(500); await shot('panels');
      const panelWindow = async want => { for (let i = 0; i < 40; i++) { const w = (await rpc('window.list')).windows.find(w => w.page.startsWith('panel:')); if (!!w === want) return w || true; await sleep(100); } return null; };
      click('Открыть окном'); const own = await panelWindow(true); check('panel window', own, own); await sleep(5000);
      if (own) { const at = own.rect; check('panel window size', at[2] - at[0] < 1300 && at[3] - at[1] < 640, at); await rpc('dev.capture', { name: 'panel-window', window: own.id }); }
      click('Удалить панель'); await sleep(200); click('Удалить'); check('panel deleted with its window', await panelWindow(false) && !S.panels.length, S.panels.length);
      // The pits change the dashboard of the driver, and panels travel as text.
      click('Пилота'); check('panels of the driver', Panel.side === 'driver' && !('addresses' in S.driverPanels.screens), S.driverPanels); const more = $('.p-list select'); more.value = 'classic.wide'; more.dispatchEvent(new Event('change')); await sleep(900);
      const there = await rpc('driver.panels'); check('saved at the driver', there.panels.length === 1 && there.panels[0].look === 'classic' && !S.panels.length, there); check('classic look', $('.p-paper .classic svg')); check('driver panels overflow', !overflow().length, overflow()); await shot('panels-classic');
      const text = panelToText({ ...there.panels[0], name: 'Моя «ё»' }), back = panelFromText(text); check('panel as text', back.name === 'Моя «ё»' && back.look === 'classic' && JSON.stringify(back.items) === JSON.stringify(there.panels[0].items.map(({ t, s, x, y, w, h }) => ({ t, s, x, y, w, h }))), back);
      for (const bad of ['', 'PITWALL1.@@', '{"items":[]}', '{"pitwallPanel":1,"w":null,"h":5,"items":[]}']) { let e = ''; try { panelFromText(bad); } catch (x) { e = x.message; } check('wrong text refused', e === 'Это не панель PitWall', bad); }
      check('unknown instruments dropped', panelFromText('{"pitwallPanel":1,"w":900,"h":400,"items":[{"t":"constructor","s":"num","x":0,"y":0,"w":5,"h":5},{"t":"gear","s":"num","x":90,"y":-4,"w":5,"h":5}]}').items.map(i => i.t + i.x + i.y).join() === 'gear190');
      click('Забрать себе'); await sleep(600); check('copied to own panels', S.panels.length === 1 && S.panels[0].look === 'classic', S.panels.length);
      { let e = ''; try { await rpc('driver.game.setPath', { path: 'C:/' }); } catch (x) { e = x.message; } check('only panels of the driver', e === 'Это можно сделать только на компьютере пилота', e); }
      await rpc('driver.panels.save', { panels: [] }); await rpc('panels.save', { panels: [] }); S.panels = []; await sleep(200); go('settings');
      const invite = S.link.invite; await rpc('link.connect', { invite: invite.replace('TEST-TEST-TEST', 'TEST-TEST-TESS') });
      check('wrong key', await until(() => S.link.error === 'Неверный ключ', 6000) && !S.link.ready, S.link); check('shown as offline', await until(() => S.live && S.live.connection === 'offline', 1000));
      let e = ''; try { await rpc('race.arm'); } catch (x) { e = x.message; } check('no driver, no start', e === 'Нет связи с пилотом', e);
      await rpc('link.connect', { invite }); check('connected again', await until(() => S.link.ready && S.live && S.live.connection === 'live' && S.runs.length >= 6, 8000), S.link);
      await rpc('link.listen', { mode: 'off' }); check('disconnected', await until(() => !S.link.remote && S.live && S.live.connection !== 'live', 3000), S.link);
    }
    if (kind === 'english') {
      // Every page in English; a text without a translation fails the check.
      const race = () => until(() => S.live && S.live.race.phase === 'running', 45000);
      await rpc('lang.set', { lang: 'en' }); check('switched', await until(() => Lang.en && $('nav button').textContent === 'Race', 2000)); Lang.missing.clear();
      const runs = S.runs.filter(r => r.finished); await rpc('race.arm');
      for (const k of ['race', 'board', 'garage', 'team', 'map', 'pit', 'tracks', 'runs', 'settings']) { go(k); await sleep(700); check(k + ' overflow', !overflow().length, overflow()); await shot(k); }
      await S.view.api?.ready; openReplay(runs[0].id, runs[1].id); await S.view.api.ready; S.view.api.seek(30); await shot('replay');
      go('race'); check('running', await race()); await sleep(1500); await rpc('dev.hud', { name: 'hud-running', message: 'Box' }); await sleep(300); await shot('running');
      const left = () => [...document.querySelectorAll('body *')].flatMap(e => [...e.childNodes].filter(n => n.nodeType === 3 && /[А-Яа-я]/.test(n.data) && e.tagName !== 'SCRIPT').map(n => n.data)).filter(t => t !== 'Русский');
      check('no Russian text', !left().length && !Lang.missing.size, [...left(), ...Lang.missing].slice(0, 20));
      await rpc('lang.set', { lang: 'ru' }); check('switched back', await until(() => $('nav button').textContent === 'Гонка', 2000));
    }
    if (kind === 'map') {
      // Motion: a section slides in, the mark stops under its button, dialogs and messages leave nothing behind.
      const moves = () => $('#view').getAnimations({ subtree: true }).length, under = () => { const b = $('nav button[aria-current]').getBoundingClientRect(), m = $('nav .mark').getBoundingClientRect(); return Math.abs(b.left - m.left) + Math.abs(b.width - m.width) < 1; };
      go('settings'); check('section slides in', calm.matches || moves() > 0, moves()); const page = $('#view').firstChild, t0 = performance.now(); let starts = 0; page.addEventListener('animationstart', () => ++starts);
      const ended = await until(() => !page.getAnimations().length && under(), 3000), took = Math.round(performance.now() - t0); await sleep(300);
      check('motion ends once', ended && starts <= 1 && $('#view').firstChild === page && !page.getAnimations().length, { took, starts, same: $('#view').firstChild === page });
      const answer = ask({ title: 'x', ok: 'ok' }); await sleep(300); check('dialog visible', getComputedStyle($('#dialog')).opacity === '1');
      $('#dialog button[type=submit]').click(); await answer; await sleep(400); check('dialog gone', getComputedStyle($('#dialog')).display === 'none');
      toast('x', { ms: 100 }); await sleep(600); check('message gone', ![...document.querySelectorAll('.toast')].some(t => t.textContent === 'x'));
      go('map'); await sleep(300); const v = S.view, m = v.map;
      m.fit(EUROPE); await shot('europe'); check('cities drawn', m.shown.length > 60, m.shown.length);
      const s0 = m.scale, r = m.canvas.getBoundingClientRect(), at = [r.left + 200, r.top + 200], w0 = m.event({ offsetX: 200, offsetY: 200 });
      m.canvas.dispatchEvent(new WheelEvent('wheel', { deltaY: -700, clientX: at[0], clientY: at[1], cancelable: true })); await sleep(700);
      const w1 = m.event({ offsetX: 200, offsetY: 200 }); check('wheel zooms around the cursor', m.scale > s0 * 2 && Math.hypot(w1.x - w0.x, w1.z - w0.z) * m.scale < 1.5, [m.scale / s0, (w1.x - w0.x) * m.scale]);
      const input = $('.atlas input[type=search]'); input.value = 'Berlin'; input.dispatchEvent(new Event('input')); const found = document.querySelectorAll('.atlas .item'); check('search', found.length === 1, found.length); found[0].click(); await sleep(900);
      const berlin = CITIES.find(c => c[0] === 'Berlin'); check('flies to the city', Math.hypot(m.cx - berlin[2], m.cz - berlin[3]) < 1, [m.cx, m.cz]);
      await v.api.saveMarkers([{ id: 'a', name: Lang.en ? 'Service' : 'Сервис', kind: 'service', x: berlin[2] + 2000, z: berlin[3] - 1500 }, { id: 'b', name: Lang.en ? 'Pit lane' : 'Пит-лейн', kind: 'pit', x: berlin[2] - 1500, z: berlin[3] - 1800 }, { id: 'c', name: Lang.en ? 'Fuel station' : 'Заправка', kind: 'fuel', x: berlin[2] - 2500, z: berlin[3] + 900 }, { id: 'd', name: Lang.en ? 'Sharp bend' : 'Опасный поворот', kind: 'danger', x: berlin[2] + 2600, z: berlin[3] + 1200 }]); const kept = (await rpc('state')).markers; check('marker stored', kept.length === 4 && kept[1].kind === 'pit', kept); await sleep(300); await shot('markers');
      const pit = S.markers[1], cv = $('.map canvas'), send = (t, x, y) => cv.dispatchEvent(new PointerEvent(t, { pointerId: 1, button: 0, clientX: x, clientY: y, bubbles: true })), box = cv.getBoundingClientRect(), [mx, my] = v.map.toScreen(pit.x, pit.z), capture = cv.setPointerCapture; cv.setPointerCapture = () => {};
      const pull = () => { send('pointerdown', box.x + mx, box.y + my); send('pointermove', box.x + mx + 30, box.y + my + 20); send('pointermove', box.x + mx + 60, box.y + my + 40); send('pointerup', box.x + mx + 60, box.y + my + 40); };
      send('pointerdown', box.x + mx, box.y + my); send('pointerup', box.x + mx, box.y + my); await sleep(100); pull(); await sleep(300); cv.setPointerCapture = capture;
      const moved = (await rpc('state')).markers[1], want = 60 / v.map.scale; check('selected marker is dragged', Math.abs(moved.x - pit.x - want) < want * .1 && moved.id === 'b', [pit, moved, want]);
      // The panel of layers: a hidden kind of markers is neither drawn nor clicked, the choice is stored, a new marker shows its layer again.
      $('.layerbtn').click(); const tile = n => [...document.querySelectorAll('.layerpanel button')].find(b => b.textContent === L(n)); await sleep(100); await shot('layers');
      check('layer panel', document.querySelectorAll('.layerpanel button').length === 15 && $('.layerbtn').getAttribute('aria-expanded') === 'true' && !overflow().length, overflow());
      tile('Питы').click(); await sleep(200); const kept1 = (await rpc('state')).ui.layers; check('markers of one kind hidden', !markShown({ kind: 'pit' }) && markShown({ kind: 'fuel' }) && tile('Питы').getAttribute('aria-pressed') === 'false' && kept1.pit === false && kept1.fuel === true, kept1);
      loadLayers({ marks: false, roads: false }); check('layers of older versions', !MapLayers.pit && !MapLayers.plain && !MapLayers.roads && MapLayers.gates); loadLayers(kept1);
      tile('Питы').click(); await sleep(200); check('and shown again', markShown({ kind: 'pit' })); $('.layerbtn').dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true })); check('Escape closes the panel', $('.layerpanel').classList.contains('hidden'));
      // Name and colour of the driver, the azimuth agrees with the way the car really moves.
      const name = $('input[aria-label="Имя пилота"]'); name.value = 'Антон'; name.dispatchEvent(new Event('change')); await sleep(150); $('.swatches button[aria-label="Оранжевый"]').click(); await sleep(200);
      const kept0 = (await rpc('state')).ui.drivers; check('driver named and coloured', kept0.length === 1 && kept0[0].name === 'Антон' && kept0[0].color === '#ff9447' && driversNow()[0].color === '#ff9447', kept0);
      await until(() => S.live.car.speed > 15, 20000); const from = { ...S.live.car }; await until(() => Math.hypot(S.live.car.x - from.x, S.live.car.z - from.z) > 4, 3000); const to = S.live.car, way = (Math.atan2(to.x - from.x, from.z - to.z) * 180 / Math.PI + 360) % 360, off = Math.abs((azimuth(to.h) - way + 540) % 360 - 180);
      check('compass shows the direction of travel', off < 15, [azimuth(to.h), way]); check('map overflow', !overflow().length, overflow()); await shot('compass');
      const goal = byName('Демо-кольцо').path[Math.floor(byName('Демо-кольцо').path.length * .5)];
      await v.api.guide({ name: 'Road', x: goal[0], z: goal[1] }); check('guided along the road', await until(() => S.guide.length > 5 && S.live.target && S.live.target.left > 0, 2000) && S.live.target.left > Math.hypot(S.live.car.x - goal[0], S.live.car.z - goal[1]) - 30, [S.guide.length, S.live.target]);
      m.fit([goal, [S.live.car.x, S.live.car.z]]); await shot('guide');
      await v.api.guide({ name: 'Berlin', x: berlin[2], z: berlin[3] }); check('driver guided', await until(() => S.live.target && S.live.target.name === 'Berlin', 1000)); await shot('berlin');
      await rpc('dev.hud', { name: 'hud-target', target: [berlin[2], berlin[3], 'Berlin'] }); await sleep(200);
      v.api.setRuler(true); v.map.onpointer('click', { x: 0, z: 0 }); v.map.onpointer('click', { x: 3000, z: 4000 }); check('ruler', $('.dist').textContent === '5.00 км', $('.dist').textContent);
      // A second window follows what happens in the first one.
      const id = await rpc('window.open', { page: 'board' }); await sleep(3500);
      check('two windows', (await rpc('window.list')).windows.length === 2); await rpc('dev.capture', { name: 'second-window', window: id });
      await rpc('tracks.select', { id: '' }); await sleep(300); await rpc('dev.capture', { name: 'second-window-synced', window: id });
      if ((await rpc('window.list')).monitors.length > 1) {
        await rpc('window.arrange', { page: 'board' }); await sleep(1200);
        const [a, b] = (await rpc('window.list')).windows.map(w => w.rect); check('one window per monitor', a[2] <= b[0] + 20 || b[2] <= a[0] + 20, [a, b]);
        await shot('station-main'); await rpc('dev.capture', { name: 'station-second', window: id });
      }
    }
    if (kind === 'race') {
    click('Ждать старт');
    check('approach', await until(() => S.live.race.phase === 'approach', 1000)); await shot('race-approach'); await rpc('dev.hud', { name: 'hud-approach' });
    check('lights', await until(() => S.live.race.phase === 'lights' && S.live.race.lights >= 3, 40000), S.live.race.phase); await shot('race-lights'); await rpc('dev.hud', { name: 'hud-lights' });
    check('running', await until(() => S.live.race.phase === 'running', 9000));
    await sleep(6000); check('delta', S.live.race.delta != null, S.live.race.delta); await shot('race-running'); await rpc('dev.hud', { name: 'hud-running', message: 'Бокс в конце круга' }); await sleep(200);
    }
    if (kind === 'editor') {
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
    await v.api.save(); check('saved', S.tracks.length === 3 && !Draft.dirty);
    // The way through points, along the roads the demo driver has made.
    const demo = byName('Демо-кольцо').path, far = i => demo[Math.floor(demo.length * i)];
    await v.api.open(newTrack()); v.api.setMode('points'); await v.api.findWay([far(.1), far(.4), far(.7)]);
    const len = pathLength(closedPath(Draft.track)), lap = pathLength(closedPath(byName('Демо-кольцо')));
    check('route by points', Draft.track.points.length === 3 && Draft.track.path.length > 15 && len > lap * .6 && len < lap * 1.4 && Draft.track.path.every(q => nearest([...demo, demo[0]], ...q).off < 40), [len, lap]);
    v.map.fit(); const mid = far(.25), [px, py] = v.map.toScreen(...mid), way = nearest(Draft.track.path, ...mid);
    v.api.onpointer('click', { x: way.x, z: way.z, px, py }); await until(() => Draft.track.points.length === 4, 2000);
    check('point in the middle', Draft.track.points.length === 4 && Math.hypot(Draft.track.points[1][0] - way.x, Draft.track.points[1][1] - way.z) < 1, Draft.track.points);
    const [ax, ay] = v.map.toScreen(...Draft.track.points[1]); v.api.onpointer('context', { px: ax, py: ay }); check('point removed', await until(() => Draft.track.points.length === 3, 2000)); check('points overflow', !overflow().length && $('.tracks .mapbar').offsetHeight < 50, overflow()); await shot('points');
    await v.api.findWay([far(.1), [far(.1)[0] + 90000, 0]]); check('no road there', Draft.track.path.length >= 2); v.api.setMode('select');
    const closing = v.api.open(byName('Проверка')); await sleep(100); if ($('#dialog').open) click('Не сохранять'); await closing;
    }
    if (kind === 'editor') {
      // A rally stage: from A to B, and the same road the other way.
      const rally = byName('Демо-ралли'); await selectTrack(rally.id); await S.view.api.open(rally); await sleep(300); await shot('rally');
      const g0 = Draft.track.gates[0].id; click('Развернуть трассу'); check('stage reversed', Draft.track.gates[3].id === g0 && Math.abs(angleDiff(Draft.track.gates[3].heading, rally.gates[0].heading)) > .499); click('Отменить');
      go('race'); click('Ждать старт'); check('stage runs', await until(() => S.live.race.phase === 'running' && S.live.race.run.passes.length > 0, 60000), S.live.race.phase); await shot('rally-race');
    }
    if (kind === 'event') {
      // This copy holds the race; the guest knows only its demo tracks, so the new one has to reach it.
      check('guest came', await until(() => (S.live.room || []).length === 2, 8000), S.room); const line = structuredClone(ring);
      Object.assign(line, { id: '', name: 'Спринт', circuit: false, path: [], points: [], gates: line.gates.slice(0, 2), grid: { slots: 1, first: 5, spacing: 9, tolerance: 1.5, poleRight: false } });
      let made = await rpc('tracks.save', { track: line }); S.tracks = made.tracks; await selectTrack(made.id); let refused = ''; try { await rpc('room.gather'); } catch (e) { refused = e.message; } check('too few places', refused.startsWith('На решётке'), refused);
      line.id = made.id; line.grid.slots = 2; S.tracks = (await rpc('tracks.save', { track: line })).tracks; go('race'); await sleep(300); click('Собрать на старт');
      const other = () => (S.live.room || []).find(d => !d.own), me = () => S.live.room.find(d => d.own); check('guest took the track', await until(() => other() && other().event && other().event === S.live.event.id && other().track.name === 'Спринт', 5000), [other(), S.live.event]);
      await sleep(300); check('race overflow while gathering', !overflow().length, overflow()); await shot('event-gather');
      const seen = new Set(); check('common start', await until(() => { if (S.live.race.phase === 'lights') seen.add(S.live.race.lights); return S.live.race.phase === 'running' && other().run.state === 'running'; }, 45000), [S.live.event, S.live.race.phase, other()]); check('lights come one by one', [1, 2, 3, 4, 5].every(n => seen.has(n)), [...seen]);
      await sleep(1500); const apart = Math.abs(me().run.elapsed - other().run.elapsed); check('started together', apart < .35, apart); await shot('event-race');
      check('result kept', await until(() => S.races.length === 1, 45000), S.live.event); const r = S.races[0]; check('both finished', r && r.rows.length === 2 && r.rows.every(q => q.finished && q.total > 10) && r.rows[1].gap >= 0 && r.own >= 0 && runById(r.run), r); check('no new start by itself', S.live.race.phase === 'idle', S.live.race.phase);
      TeamState.tab = 'results'; go('team'); await sleep(400); check('results overflow', document.querySelectorAll('.results tbody tr').length === 2 && !overflow().length, overflow()); await shot('event-results');
    }
    if (kind === 'room') {
      // This copy joins the race of another one. First as a rival, then with the key of the same team.
      go('team'); await sleep(300); check('squad overflow', !overflow().length, overflow()); const dialog = async (button, text) => { click(button); await sleep(150); $('#dialog input').value = text; $('#dialog button[type=submit]').click(); await sleep(350); };
      await dialog('Новая команда', 'Blue'); await dialog('Добавить участника', 'Антон'); check('team made', S.team.teams.length === 1 && S.team.teams[0].key.length === 14 && S.team.self === S.team.people[0].id && driverStyle(0).name === 'Антон', S.team);
      await rpc('room.join', { invite: '127.0.0.1:47910 TEST-TEST-TEST' }); check('two in the race', await until(() => S.room.ready && (S.live.room || []).length === 2, 8000), [S.room, S.live.room]);
      const other = () => (S.live.room || []).find(d => !d.own); check('rival on the map', await until(() => driversNow().length === 2, 3000) && other().name === 'Rival' && other().team === 'Red', other()); check('nothing private of a rival', other() && !other().mate && !JSON.stringify(other()).includes('fuel'), other());
      const seen = [other().car[1], other().car[2]]; check('rival moves', await until(() => Math.hypot(other().car[1] - seen[0], other().car[2] - seen[1]) > 5, 30000), other().car); await shot('room-team');
      if (S.live.race.phase === 'idle') await rpc('race.arm'); check('place in the race', await until(() => { const me = S.live.room.find(d => d.own); return me && me.place > 0; }, 5000), S.live.room); await until(() => S.live.race.phase === 'running' && S.live.race.run.passes.length > 0, 45000); go('race'); await sleep(600); check('table on the race page', document.querySelectorAll('.standings tr').length === 2 && !overflow().length, overflow()); await shot('room-race');
      await rpc('team.save', { teams: S.team.teams.map(t => ({ ...t, key: 'team-team-team' })) }); check('team mate opens', await until(() => other() && other().mate && other().mate.fuel > 0, 3000), other()); await sleep(300); await shot('room-mate');
      await rpc('room.leave'); check('alone again', await until(() => !S.live.room && driversNow().length === 1, 2000), S.live.room);
    }
    if (kind === 'pit') {
    // A race with a stop: the driver is called in, the clock is charged with the work, the money is in the journal.
    const spot = ring.path[40]; await rpc('markers.save', { markers: [{ id: 'box', name: 'Питы', kind: 'pit', x: spot[0], z: spot[1] }] }); S.markers = (await rpc('state')).markers;
    await rpc('pit.save', { order: { fuel: 'litres', amount: 5, repair: true } }); S.pit = (await rpc('state')).pit;
    if (S.live.race.phase === 'idle') await rpc('race.arm'); check('run for the stop', await until(() => S.live.race.phase === 'running' && S.live.race.run.elapsed > 1, 45000), S.live.race.phase);
    go('pit'); await sleep(400); check('pit overflow', !overflow().length, overflow()); const paid = S.team.entries.length; click('Позвать в бокс');
    check('work begins in the box', await until(() => S.live.pit.phase === 'save', 60000), S.live.pit); await sleep(300); const held = S.live.race.run.elapsed, plan = S.live.pit.plan; await shot('pit-stop'); await sleep(500); check('clock stands', S.live.race.held && S.live.race.run.elapsed === held, [held, S.live.race.run && S.live.race.run.elapsed]);
    check('pit stop done', await until(() => S.live.pit.phase === 'idle', 20000), S.live.pit); await sleep(200); const after = S.live.race.run && S.live.race.run.elapsed; check('clock pays for the work', S.live.race.phase === 'running' && after > held + plan.seconds - .1 && after < held + plan.seconds + 1.5, [held, plan.seconds, after]);
    check('stop in the journal', await until(() => S.team.entries.length > paid && S.team.entries.some(e => e.kind === 'fuel' && e.sum < 0), 2000), S.team.entries); check('fuel is in the tank', plan.litres > 4.9, plan);
    await until(() => S.live.race.phase === 'running' && S.live.race.run.distance > 900, 12000); go('race'); await sleep(300); await rpc('race.stop'); await sleep(600);
    const stopped = S.runs.find(r => (r.stops || []).length); check('stop is kept with the run', stopped && Math.abs(stopped.stops[0].seconds - plan.seconds) < .01, S.runs[0]);
    if (stopped) { openReplay(stopped.id); await S.view.api.ready; check('replay overflow', !overflow().length, overflow()); await shot('pit-replay'); }
    }
    if (kind === 'archive') {
    go('runs'); await sleep(200); check('runs table', document.querySelectorAll('tbody tr').length === S.runs.length); check('runs overflow', !overflow().length, overflow()); await shot('runs');
    const n = S.runs.length; document.querySelectorAll('tbody input')[0].click(); click('Удалить'); check('deleted', await until(() => S.runs.length === n - 1, 1000));
    click('Вернуть'); check('restored', await until(() => S.runs.length === n, 1000));
    const [a, b] = S.runs.filter(r => r.finished).map(r => r.id);
    openReplay(a, b); await S.view.api.ready; S.view.api.seek(60);
    const st = S.view.api.state(), last = st.ref.delta.filter(x => x != null).pop();
    check('delta ends with the time gap', Math.abs(last - (runById(a).total - runById(b).total)) < .1, [last, runById(a).total - runById(b).total]);
    check('replay overflow', !overflow().length, overflow()); await shot('replay');
    S.view.api.setPlaying(true); await sleep(1000); S.view.api.setPlaying(false); check('playback', Math.abs(S.view.api.state().time - 61) < .4, S.view.api.state().time);
    let refused = false; try { await rpc('game.command', { commands: ['quit'] }); } catch { refused = true; } check('unknown console command refused', refused);
    }
  } catch (e) { check('exception', false, String(e) + '\n' + (e.stack || '')); }
  await finish();
}
