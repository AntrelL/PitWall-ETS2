// ---- panels: widgets on a grid ------------------------------------------------------------------
// Drawn here for the editor, for windows of the program and for phones. The page of a phone holds nothing but this file and phone.html,
// so there are no helpers from the rest of the interface and the texts exist here in both languages.
// A panel is { id, name, look: 'modern' | 'classic', w, h, items: [{ t: what, s: 'num' | 'bar' | 'dial' | 'lamps' | 'turn', x, y, w, h }] }, places in cells of a 24 x 24 grid.
const Panels = (() => {
  const Words = {
    ru: { speed: 'км/ч', rpm: 'об/мин', gear: 'передача', time: 'время', delta: 'к эталону', lap: 'круг', left: 'до финиша, км', sector: 'сектор', fuel: 'топливо, л', water: 'вода, °C', oil: 'масло, °C', brakes: 'тормоза, °C', damage: 'повреждения, %', throttle: 'газ, %', brake: 'тормоз, %', lamps: 'лампы', turnLeft: 'поворот влево', turnRight: 'поворот вправо', clock: 'часы', force: 'перегрузка, g' },
    en: { speed: 'km/h', rpm: 'rpm', gear: 'gear', time: 'time', delta: 'to reference', lap: 'lap', left: 'to finish, km', sector: 'sector', fuel: 'fuel, l', water: 'water, °C', oil: 'oil, °C', brakes: 'brakes, °C', damage: 'damage, %', throttle: 'throttle, %', brake: 'brake, %', lamps: 'lamps', turnLeft: 'left turn', turnRight: 'right turn', clock: 'clock', force: 'G-force, g' }
  };
  const GRID = 24, Green = '#3ddc84', Yellow = '#ffcf40', Red = '#ff5449', Low = '#a9b8c8';
  const limitTo = (v, a, b) => Math.max(a, Math.min(b, v));
  const make = (cls, ...children) => { const e = document.createElement('div'); e.className = cls; e.append(...children); return e; };
  const svg = (t, a, text) => { const e = document.createElementNS('http://www.w3.org/2000/svg', t); for (const k in a) e.setAttribute(k, a[k]); if (text != null) e.textContent = text; return e; };
  const write = (e, t) => { if (e.textContent !== t) e.textContent = t; };
  const css = document.createElement('style');
  css.textContent = `.pw{position:relative;width:100%;height:100%;overflow:hidden;font-variant-numeric:tabular-nums;font-family:Bahnschrift,'DIN Alternate',Roboto,system-ui,'Segoe UI',sans-serif;color:#f3f6f9;background:radial-gradient(120% 90% at 50% 0,#26323f 0,#141b23 45%,#090c10 100%)}
.pw,.pw *{box-sizing:border-box}.pw>div{position:absolute;padding:min(.7vmin,6px)}.pw .cell{width:100%;height:100%;container-type:size;overflow:hidden;white-space:nowrap;border-radius:12px;display:flex;flex-direction:column;align-items:center;justify-content:center}
.pw .num,.pw .bar{background:linear-gradient(#ffffff14,#ffffff06);box-shadow:inset 0 0 0 1px #ffffff14,inset 0 1px 0 #ffffff1c}
.pw .cell>b{font-weight:700;line-height:1;font-size:min(58cqh,calc(150cqw / var(--n)))}.pw .cell>span{color:#9fb0c1;font-size:min(15cqh,9cqw);margin-top:5cqh}.pw .cell.shift{background:linear-gradient(#ff6a5e,#d92f24)}.pw .cell.shift>span{color:#fff}
.pw .bar .line{width:86%;height:20cqh;background:#0006;border-radius:99px;overflow:hidden;box-shadow:inset 0 1px 3px #000a}.pw .bar .line i{display:block;height:100%;width:100%;border-radius:99px;transform-origin:left;transform:scaleX(0)}.pw .bar>b{font-size:min(36cqh,16cqw);margin-bottom:7cqh}
.pw .revcell{padding:.5% 0;overflow:visible}.pw .revcell .revs{width:100%;--rh:54cqh;--rf:min(27cqh,5cqw)}
.pw svg{width:100%;height:100%;display:block}.pw .dial{padding:0;overflow:visible}.pw text{fill:#f3f6f9;text-anchor:middle;dominant-baseline:central;font-weight:600}.pw .soft{fill:#9fb0c1;font-weight:500}
.pw .lamps{flex-direction:row;gap:0 1.6%;overflow:visible}.pw .lamps svg{width:min(10.4cqw,78cqh);height:min(10.4cqw,78cqh);padding:min(2.2cqw,16.5cqh);border-radius:50%;background:#ffffff0b;box-shadow:inset 0 0 0 1px #ffffff1a;color:#6b7b8b;fill:none;stroke:currentColor;stroke-width:2.2;stroke-linecap:round;stroke-linejoin:round}
.pw .lamps svg.on{color:var(--c);background:color-mix(in srgb,var(--c) 20%,transparent);box-shadow:inset 0 0 0 1px var(--c),0 0 min(2cqw,16cqh) color-mix(in srgb,var(--c) 45%,transparent)}
.pw .turn svg{width:min(88cqw,88cqh);height:min(88cqw,88cqh);overflow:visible;fill:#ffffff12;stroke:#6b7b8b;stroke-width:1.2;stroke-linejoin:round}.pw .turn.on svg{animation:pwblink .76s steps(1) infinite}
@keyframes pwblink{0%{fill:${Green};stroke:${Green};filter:drop-shadow(0 0 3px ${Green})}50%{fill:#ffffff12;stroke:#6b7b8b;filter:none}}
.revs{--rh:24px;--rf:18px;display:flex;gap:max(4px,1.4%);padding:0 1%}.revs>div{position:relative;min-width:0;padding-bottom:calc(var(--rf) + 5px);overflow:clip;overflow-clip-margin:12px;--c:${Low}}.revs>.z1{--c:${Green}}.revs>.z2{--c:${Yellow}}.revs>.z3{--c:${Red}}
.revbar{display:flex;gap:max(2px,.12em);height:var(--rh);transform:skewX(-14deg)}.revbar i{flex:1;border-radius:2px;background:var(--c);opacity:.17}
.revs span{position:absolute;bottom:0;transform:translateX(-50%);font:700 var(--rf)/1 Bahnschrift,'DIN Alternate',system-ui,sans-serif;color:var(--c)}.revs span.start{transform:none}.revs span.end{transform:none;right:0}`;
  // The classic look: a painted metal dashboard with a chrome line, black faces with cream paint. Nothing glows, a lamp is a piece of coloured glass.
  css.textContent += `
.pw.classic{color:#eee3c8;font-family:'Gill Sans','Gill Sans MT','Century Gothic',Futura,'Trebuchet MS',sans-serif;background:radial-gradient(110% 100% at 50% -10%,#3f6350 0,#24443500 60%),linear-gradient(#234234,#10241b)}
.pw.classic::before{content:'';position:absolute;inset:min(1.1vmin,8px);border-radius:min(3.4vmin,24px);border:1.5px solid #b9b8b0;box-shadow:0 0 0 1px #07120d,inset 0 0 0 1px #07120d;opacity:.75;pointer-events:none}
.classic .num,.classic .bar{background:#0f0d0b;border-radius:5px;box-shadow:inset 0 3px 7px #000,0 0 0 2px #6d6a64,0 0 0 3px #d9d6cd,0 0 0 4px #55524c}.pw.classic>div{padding:min(2vmin,14px)}
.classic .cell>b{font-weight:400;letter-spacing:.02em;font-size:min(50cqh,calc(135cqw / var(--n)))}.classic .cell>span{color:#b5a98c;letter-spacing:.04em}.classic .cell.shift{background:#8f2417}
.classic .bar .line{border-radius:2px;background:#2a2620;height:15cqh}.classic .bar .line i{border-radius:0}
.classic .dial{overflow:visible}.classic text{fill:#eee3c8;font-weight:400}.classic .drum{fill:#eee3c8;font-weight:400}
.classic .revcell .revs{background:#0f0d0b;border-radius:5px;padding:5cqh 1.5%;box-shadow:inset 0 3px 7px #000,0 0 0 2px #6d6a64,0 0 0 3px #d9d6cd;--rh:44cqh}.classic .revbar{transform:none}.classic .revbar i{border-radius:0}
.classic .revs>.z0{--c:#d8ccae}.classic .revs>.z1{--c:#d8ccae}.classic .revs>.z2{--c:#d9a43a}.classic .revs>.z3{--c:#c63f27}.classic .revs span{font-family:inherit;font-weight:400}
.classic .lamps svg{background:radial-gradient(circle at 38% 30%,#4a453d,#1b1815 70%);box-shadow:0 0 0 2px #8f8c84,0 0 0 3px #dedbd2,0 0 0 4px #3d3a35,inset 0 2px 5px #000a;color:#8d8371}.pw.classic .lamps{gap:0 2.6%}
.classic .lamps svg.on{color:#1a120a;background:radial-gradient(circle at 38% 28%,#fff8 0,#fff0 26%),radial-gradient(circle at 50% 45%,var(--c),color-mix(in srgb,var(--c) 55%,#000) 100%);box-shadow:0 0 0 2px #8f8c84,0 0 0 3px #dedbd2,0 0 0 4px #3d3a35,inset 0 -2px 6px #0006}
.classic .turn svg{fill:#1b1815;stroke:#8f8c84}.classic .turn.on svg{animation-name:pwturn}@keyframes pwturn{0%{fill:#62a83a;stroke:#dedbd2}50%{fill:#1b1815;stroke:#8f8c84}}`;
  document.head.append(css);

  // ---- rev counter made of divisions, each of one colour. The zones that matter get more room than their share of the revs, so low revs
  // are squeezed together; the numbers under it follow the same scale and end with the limiter. Every car has its own zones.
  const zonesOf = s => s.revZones && s.revZones.length === 3 ? s.revZones : [.6, .92, .97].map(k => k * s.rpmLimit);
  const RevRoom = [16, 12, 7, 5];                                  // divisions: low, working, time to shift, danger
  function revScale(limit, z) {
    const ends = [0, ...z.map(v => limitTo(v, 0, limit)), limit], parts = [];
    let n = 0;
    RevRoom.forEach((room, i) => { if (ends[i + 1] > ends[i]) { parts.push({ from: ends[i], to: ends[i + 1], at: n, room, zone: i }); n += room; } });
    return { n, parts, at(v) { v = limitTo(v, 0, limit); const p = parts.find(p => v <= p.to); return p ? p.at + (v - p.from) / (p.to - p.from) * p.room : 0; } };
  }
  function RevBar() {
    const el = make('revs');
    let was = -1, painted = '', r = null, lamps = [];
    return { el, update(l) {
      const limit = l.state.rpmLimit, z = zonesOf(l.state), key = limit + ':' + z;
      if (key !== painted) {
        painted = key; was = -1; r = limit ? revScale(limit, z) : null;
        const step = [250, 500, 1000, 2000, 5000].find(s => limit / s <= 10) || 10000; let last = -9;
        el.replaceChildren(...(r ? r.parts : [{ zone: 0, room: 40, at: 0, to: 0 }]).map(p => {
          const bar = make('revbar'), part = make('z' + p.zone, bar);
          part.style.flex = p.room; bar.append(...Array.from({ length: p.room }, () => document.createElement('i')));
          const mark = (v, cls, at) => { const s = document.createElement('span'); s.className = cls; if (at != null) s.style.left = at + '%'; s.textContent = String(Math.round(v / 10) / 100); part.append(s); };
          for (let v = Math.ceil(p.from / step) * step; r && v < p.to; v += step) {
            const at = r.at(v); if ((at - last) / r.n < .045 || (r.n - at) / r.n < .075) continue;
            last = at; mark(v, v ? '' : 'start', (v ? limitTo(at - p.at, .7, p.room - .7) : 0) / p.room * 100);
          }
          if (r && p.to === limit) mark(limit, 'end');
          return part;
        }));
        lamps = [...el.querySelectorAll('i')];
      }
      // The division at the edge lights up gradually, so the bar moves smoothly.
      const on = r ? Math.round(r.at(l.car.rpm) * 10) / 10 : 0;
      if (on !== was) { was = on; lamps.forEach((e, i) => { const o = String(.17 + .83 * limitTo(on - i, 0, 1)); if (e.style.opacity !== o) e.style.opacity = o; }); }
    } };
  }

  // Time of day, 24 or 12 hours as chosen in the settings.
  const format = { h12: false };
  const dayTime = (h, m) => (format.h12 ? h % 12 || 12 : String(h).padStart(2, '0')) + ':' + String(m).padStart(2, '0') + (format.h12 ? h < 12 ? ' AM' : ' PM' : '');
  const nowText = () => { const d = new Date(); return dayTime(d.getHours(), d.getMinutes()); };

  // ---- what can be shown: v = value, text, n = characters to leave room for, scale for bars and dials, tone = colour of the number
  const run = l => l.race && l.race.run, hot = (v, a) => v >= a ? Red : '';
  const heat = (name, from, to, step, red) => ({ styles: ['num', 'bar', 'dial'], n: 4, v: l => l.state[name], text: v => String(Math.round(v)), tone: v => hot(v, red), scale: () => ({ min: from, max: to, step, minor: step / 2, small: true, name: String, bands: [[red, to, Red]] }) });
  const share = name => ({ styles: ['bar', 'num'], n: 3, v: l => l.car[name] * 100, text: v => String(Math.round(v)), scale: () => ({ min: 0, max: 100, colour: name === 'brake' ? Red : Green }) });
  let topSpeed = 240;
  const clock = t => { t = Math.max(0, t); return Math.floor(t / 60) + ':' + (t % 60).toFixed(1).padStart(4, '0'); };
  const Kinds = {
    rpm: { styles: ['bar', 'dial', 'num'], n: 5, v: l => l.car.rpm, text: v => String(Math.round(v)), scale(l) {
      const limit = l.state.rpmLimit || 3000, z = zonesOf({ ...l.state, rpmLimit: limit }), max = Math.ceil(limit / 500) * 500, many = max > 4000;
      return { min: 0, max, step: many ? 1000 : 500, minor: many ? 250 : 100, name: v => String(v / 1000), top: '×1000', bands: [[z[0], z[1], Green], [z[1], z[2], Yellow], [z[2], max, Red]] };
    }, middle: l => Kinds.gear.text(l.car.gear) },
    speed: { styles: ['num', 'dial', 'bar'], n: 3, v: l => Math.abs(l.car.speed * 3.6), text: v => String(Math.round(v)), scale(l) { while (Math.abs(l.car.speed * 3.6) > topSpeed) topSpeed += 80; return { min: 0, max: topSpeed, step: 40, minor: 10, name: String }; } },
    gear: { styles: ['num'], n: 2, v: l => l.car.gear, text: v => v > 0 ? String(v) : v < 0 ? 'R' : 'N', shift: l => l.state.rpmLimit > 0 && l.car.rpm >= zonesOf(l.state)[2] },
    time: { styles: ['num'], n: 7, v: l => run(l) ? run(l).elapsed : null, text: clock },
    delta: { styles: ['num'], n: 6, v: l => run(l) ? l.race.delta : null, text: v => (v >= .005 ? '+' : v <= -.005 ? '−' : '') + Math.abs(v).toFixed(2), tone: v => v >= .005 ? Yellow : Green },
    sector: { styles: ['num'], n: 7, v: l => { const p = run(l) && run(l).passes.at(-1); return p && !p.missed ? p.segment : null; }, text: v => v.toFixed(2) },
    lap: { styles: ['num'], n: 5, v: l => run(l) ? run(l).lap : null, text: (v, l) => run(l).plannedLaps ? v + '/' + run(l).plannedLaps : String(v) },
    left: { styles: ['num'], n: 5, v: l => run(l) && run(l).left != null ? run(l).left / 1000 : null, text: v => v.toFixed(1) },
    fuel: { styles: ['num', 'dial', 'bar'], n: 4, v: l => l.car.fuel, text: v => v.toFixed(0), tone: (v, l) => l.state.fuelWarning ? Yellow : '', scale(l) { const max = Math.max(1, l.state.fuelCapacity || 0); return { min: 0, max, step: max / 2, minor: max / 8, small: true, name: v => v ? v < max ? '½' : 'F' : 'E', bands: [[0, max / 8, Red]] }; } },
    water: heat('waterTemp', 40, 130, 30, 110), oil: heat('oilTemp', 40, 160, 40, 135), brakes: heat('brakeTemp', 0, 800, 400, 600),
    throttle: share('throttle'), brake: share('brake'),
    damage: { styles: ['num', 'bar'], n: 4, v: l => Math.max(...l.state.wear) * 100, text: v => v.toFixed(1), tone: v => v > 10 ? Yellow : '', scale: () => ({ min: 0, max: 100, colour: Yellow }) },
    // The game tells that the indicator is switched on, the blinking is made here. Hazard lights are both of them.
    turnLeft: { styles: ['turn'], on: l => l.state.leftBlinker || l.state.hazard, d: 'M11 3 2 12l9 9v-5.500h11v-7H11z' }, turnRight: { styles: ['turn'], on: l => l.state.rightBlinker || l.state.hazard, d: 'M13 3l9 9-9 9v-5.500H2v-7h11z' },
    force: { styles: ['circle', 'num'], n: 3, v: l => l.state.accel ? Math.hypot(l.state.accel[0], l.state.accel[2]) / 9.81 : null, text: v => v.toFixed(1) },
    clock: { styles: ['num', 'dial'], n: 5 },
    lamps: { styles: ['lamps'] }
  };
  const Lamps = [
    ['lowBeam', Green, 'M10 5c6 0 9 3 9 7s-3 7-9 7zM7 7 3 9M7 12l-4 2M7 17l-4 2'], ['highBeam', '#5fb3ff', 'M10 5c6 0 9 3 9 7s-3 7-9 7zM7 7H3M7 12H3M7 17H3'], ['hazard', Red, 'M12 4 21 20H3zM12 10l4 7H8z'],
    ['parkingBrake', Red, 'M12 5a7 7 0 1 0 0 14 7 7 0 0 0 0-14M4 6a11 11 0 0 0 0 12M20 6a11 11 0 0 1 0 12M10.5 15.500V9H13a2 2 0 0 1 0 4h-2.500'], ['fuelWarning', Yellow, 'M5 20V5h8v15zM5 11h8M13 12h3v5a1.500 1.500 0 0 0 3 0V9l-3-3'],
    ['oilWarning', Red, 'M3 10h4l2 2h5l6-3-5 8H7v-5M10 12V8M8 8h4M21 13v1'], ['waterWarning', Red, 'M12 4v9M12 6h3M12 9h3M12 13a2 2 0 1 0 0 4 2 2 0 0 0 0-4M3 19c2-2 4 2 6 0s4 2 6 0 4 2 6 0'], ['batteryWarning', Red, 'M3 8h18v11H3zM6 8V5h3v3M15 8V5h3v3M6 13h4M14 13h4M16 11v4']
  ];

  // ---- a round instrument: a needle over 270 degrees
  const turn = (v, d) => (limitTo(v, d.min, d.max) - d.min) / (d.max - d.min) * 270 - 135;
  const spot = (deg, r) => { const a = deg * Math.PI / 180; return [100 + r * Math.sin(a), 100 - r * Math.cos(a)].map(v => +v.toFixed(1)); };
  let drawn = 0;
  function dial(d, label, big) {
    const s = svg('svg', { viewBox: '0 0 200 200' }), id = 'dial' + ++drawn, full = 2 * Math.PI * 81 * .75;
    const fade = (name, kind, at, stops) => { const g = svg(kind, { id: id + name, ...at }); for (const [o, c, a] of stops) g.append(svg('stop', { offset: o, 'stop-color': c, 'stop-opacity': a == null ? 1 : a })); return g; };
    const defs = svg('defs', {}), glow = svg('filter', { id: id + 'glow', x: '-60%', y: '-60%', width: '220%', height: '220%' }); glow.append(svg('feGaussianBlur', { stdDeviation: 2.6 }));
    defs.append(fade('rim', 'linearGradient', { x1: 0, y1: 0, x2: 0, y2: 1 }, [[0, '#8b9aaa'], [.35, '#3a4551'], [.7, '#1a2027'], [1, '#56636f']]), fade('face', 'radialGradient', { cx: .5, cy: .42, r: .62 }, [[0, '#222c37'], [.7, '#10151b'], [1, '#080a0d']]),
      fade('hub', 'linearGradient', { x1: 0, y1: 0, x2: 0, y2: 1 }, [[0, '#2f3b48'], [1, '#12181f']]), glow);
    const arc = (a, b, r, at) => { const p = spot(turn(a, d), r), q = spot(turn(b, d), r); return svg('path', { d: `M${p}A${r} ${r} 0 ${turn(b, d) - turn(a, d) > 180 ? 1 : 0} 1 ${q}`, fill: 'none', ...at }); };
    s.append(defs, svg('circle', { cx: 100, cy: 100, r: 96.5, fill: `url(#${id}face)`, stroke: `url(#${id}rim)`, 'stroke-width': 4 }), arc(d.min, d.max, 81, { stroke: '#ffffff12', 'stroke-width': 6 }));
    for (const [a, b, colour] of d.bands || []) if (b > a) s.append(arc(a, b, 88.5, { stroke: colour, 'stroke-width': 3.5 }));
    // The way of the needle lights up behind it.
    const way = { 'stroke-dasharray': `0 ${full + 9}`, 'stroke-width': 6, stroke: '#4fa8ff' }, halo = arc(d.min, d.max, 81, { ...way, filter: `url(#${id}glow)`, opacity: .7 }), lit = arc(d.min, d.max, 81, way);
    s.append(halo, lit);
    const line = (v, r, len, w, colour) => { const p = spot(turn(v, d), r), q = spot(turn(v, d), r - len); s.append(svg('line', { x1: p[0], y1: p[1], x2: q[0], y2: q[1], stroke: colour, 'stroke-width': w, 'stroke-linecap': 'round' })); };
    const wide = !d.small && d.max < 1000;                          // numbers of three digits
    const tone = v => { const b = (d.bands || []).find(b => b[2] === Red && v >= b[0] && b[0] > d.min); return b ? '#ff7a70' : '#f3f6f9'; };
    for (let v = d.min; v <= d.max + 1e-6; v += d.minor) line(v, 75, 4, 1.2, '#8c9aa8');
    for (let v = d.min; v <= d.max + 1e-6; v += d.step) { line(v, 75, 8, 2.6, tone(v)); const [x, y] = spot(turn(v, d), d.small ? 54 : wide ? 53 : 56); const t = svg('text', { x, y, 'font-size': d.small ? 19 : wide ? 13.5 : 18 }, d.name(v)); t.style.fill = tone(v); s.append(t); }
    const needle = svg('g', {}), hub = d.small ? 27 : 34;
    needle.append(svg('path', { d: 'M98 74 99.300 17h1.400L102 74z', fill: Red, filter: `url(#${id}glow)`, opacity: .8 }), svg('path', { d: 'M97.800 74 99.200 16.500h1.600L102.200 74z', fill: '#ff5f54' }));
    const value = svg('text', { x: 100, y: 101, 'font-size': d.small ? 29 : big ? 50 : 34 });
    s.append(needle, svg('circle', { cx: 100, cy: 100, r: hub, fill: `url(#${id}hub)`, stroke: '#0a0d11', 'stroke-width': 3 }), svg('circle', { cx: 100, cy: 100, r: hub + 1.5, fill: 'none', stroke: '#ffffff1f', 'stroke-width': 1 }), value);
    s.append(svg('text', { x: 100, y: d.small ? 165 : 158, class: 'soft', 'font-size': d.small ? 17 : 12.5 }, label)); if (d.top) s.append(svg('text', { x: 100, y: 172, class: 'soft', 'font-size': 10 }, d.top));
    return { el: s, d, value, shown: null, to: d.min, move(v) { const at = turn(v, d); needle.setAttribute('transform', `rotate(${at.toFixed(2)} 100 100)`); for (const e of [halo, lit]) e.setAttribute('stroke-dasharray', `${((at + 135) / 270 * full).toFixed(1)} ${full + 9}`); } };
  }

  // The same instrument as it was made in the sixties: chrome ring, matt black face, cream paint, a plain needle on an axle, numbers in a drum.
  const Paint = { [Green]: '#a9b98a', [Yellow]: '#d9a43a', [Red]: '#c63f27' }, Cream = '#eee3c8';
  function face(old = true) {
    const s = svg('svg', { viewBox: '0 0 200 200' }), id = 'old' + ++drawn, put = (t, a, text) => { const e = svg(t, a, text); s.append(e); return e; }, defs = put('defs', {});
    const fade = (name, kind, at, stops) => { const g = svg(kind, { id: id + name, ...at }); for (const [o, c] of stops) g.append(svg('stop', { offset: o, 'stop-color': c })); defs.append(g); };
    fade('chrome', 'linearGradient', { x1: .2, y1: 0, x2: .8, y2: 1 }, old ? [[0, '#ffffff'], [.22, '#b9b8b2'], [.45, '#77756f'], [.58, '#d8d6cf'], [.8, '#8b8983'], [1, '#f2f0ea']] : [[0, '#8b9aaa'], [.35, '#3a4551'], [.7, '#1a2027'], [1, '#56636f']]);
    fade('lip', 'linearGradient', { x1: 0, y1: 0, x2: 0, y2: 1 }, [[0, '#050505'], [1, '#6f6d67']]);
    fade('face', 'radialGradient', { cx: .5, cy: .4, r: .65 }, old ? [[0, '#1d1c1a'], [1, '#0c0b0a']] : [[0, '#1b242e'], [1, '#090d12']]);
    put('circle', { cx: 100, cy: 103, r: 97, fill: '#0006' }); put('circle', { cx: 100, cy: 100, r: 97, fill: `url(#${id}chrome)` }); put('circle', { cx: 100, cy: 100, r: 91.5, fill: `url(#${id}lip)` }); put('circle', { cx: 100, cy: 100, r: 89, fill: `url(#${id}face)` });
    const paint = old ? Cream : '#f3f6f9', line = (deg, from, len, w, colour = paint) => { const p = spot(deg, from), q = spot(deg, from - len); put('line', { x1: p[0], y1: p[1], x2: q[0], y2: q[1], stroke: colour, 'stroke-width': w }); };
    const hand = (tail, tip, w, colour = paint) => { const d = `M${100 - w} ${100 + tail} ${100 - w * .45} ${100 - tip + 5} 100 ${100 - tip} ${100 + w * .45} ${100 - tip + 5} ${100 + w} ${100 + tail}z`, shade = put('path', { d, fill: '#000', opacity: .5 }), e = put('path', { d, fill: colour }); return deg => { e.setAttribute('transform', `rotate(${deg.toFixed(2)} 100 100)`); shade.setAttribute('transform', `translate(1 2.500) rotate(${deg.toFixed(2)} 100 100)`); }; };
    const cap = r => { put('circle', { cx: 100, cy: 100, r, fill: '#161513', stroke: '#55534e', 'stroke-width': 1.2 }); put('circle', { cx: 100, cy: 100, r: r * .32, fill: '#55534e' }); };
    return { s, put, line, hand, cap };
  }
  function oldDial(d, label) {
    const { s, put, line, hand, cap } = face(), wide = !d.small && d.max < 1000;
    const arc = (a, b, colour) => { const p = spot(turn(a, d), 82), q = spot(turn(b, d), 82); put('path', { d: `M${p}A82 82 0 ${turn(b, d) - turn(a, d) > 180 ? 1 : 0} 1 ${q}`, fill: 'none', stroke: colour, 'stroke-width': 6 }); };
    for (const [a, b, colour] of d.bands || []) if (b > a && colour !== Green) arc(a, b, Paint[colour]);
    for (let v = d.min; v <= d.max + 1e-6; v += d.minor) line(turn(v, d), 85, d.small ? 9 : 7, d.small ? 1.8 : 1.3);
    for (let v = d.min; v <= d.max + 1e-6; v += d.step) { line(turn(v, d), 85, d.small ? 15 : 13, d.small ? 4 : 3.2); const [x, y] = spot(turn(v, d), d.small ? 53 : wide ? 56 : 58); put('text', { x, y, 'font-size': d.small ? 23 : wide ? 18 : 24 }, d.name(v)); }
    put('text', { x: 100, y: d.small ? 164 : 140, 'font-size': d.small ? 17 : 13, 'letter-spacing': .5 }, label.replace(/, [лl]$/, '')); if (d.top) put('text', { x: 100, y: 156, 'font-size': 10 }, d.top);
    const move = hand(22, 76, d.small ? 3.6 : 2.6); cap(d.small ? 12 : 10);
    return { el: s, d, value: document.createElement('b'), shown: null, to: d.min, move: v => move(turn(v, d)) };
  }
  // A clock with hands, the same in both looks but for the colours.
  function clockFace(old) {
    const { s, put, line, hand, cap } = face(old);
    for (let i = 0; i < 60; i++) if (i % 5) line(i * 6, 85, 5, 1); else line(i * 6, 85, i % 15 ? 11 : 13, i % 15 ? 2.4 : 4);
    for (const [n, a] of [[12, 0], [3, 90], [6, 180], [9, 270]]) { const [x, y] = spot(a, 56); put('text', { x, y, 'font-size': 24 }, n); }
    const hour = hand(12, 46, 4.6), minute = hand(14, 74, 3.4), second = hand(20, 78, 1, old ? Paint[Red] : '#ff5f54'); cap(7);
    return { el: s, tick() { const t = new Date(), m = t.getMinutes() + t.getSeconds() / 60; hour((t.getHours() % 12 + m / 60) * 30); minute(m * 6); second(t.getSeconds() * 6); } };
  }

  function widget(it, words, old) {
    const k = Kinds[it.t], cell = make('cell ' + it.s), label = words[it.t], number = document.createElement('b'), under = document.createElement('span');
    under.textContent = label; cell.style.setProperty('--n', k.n || 1);
    const say = l => { const v = k.v(l); if (v == null) { if (it.t !== 'time') { write(number, '–'); number.style.color = ''; } else if (!number.textContent) write(number, clock(0)); return null; } if (it.t !== 'time') write(number, k.text(v, l)); const c = k.tone ? k.tone(v, l) : ''; number.style.color = old && Paint[c] || c; return v; };
    if (it.s === 'lamps') {
      const all = Lamps.map(([, , d]) => { const s = svg('svg', { viewBox: '0 0 24 24' }); s.append(svg('path', { d })); return s; });
      cell.append(...all);
      return { cell, live(l) { Lamps.forEach(([name, colour], i) => { all[i].style.setProperty('--c', colour); all[i].classList.toggle('on', !!l.state[name]); }); } };
    }
    if (it.s === 'circle') {                                       // where the driver is pushed to, 1.5 g at the edge
      const s = svg('svg', { viewBox: '0 0 200 200' }), dot = svg('circle', { cx: 100, cy: 100, r: 9, fill: '#5fb3ff' }), value = svg('text', { x: 100, y: 190, 'font-size': 19 }), faint = { fill: 'none', stroke: 'currentColor', 'stroke-opacity': .28, 'stroke-width': 1.5 };
      if (old) { s.append(svg('circle', { cx: 100, cy: 88, r: 86, fill: '#14110f', stroke: '#cfccc3', 'stroke-width': 4 })); dot.setAttribute('fill', '#e4572e'); }
      for (const r of [26, 52, 78]) s.append(svg('circle', { cx: 100, cy: 88, r, ...faint }));
      s.append(svg('path', { d: 'M22 88h156M100 10v156', ...faint }), svg('text', { x: 162, y: 79, class: 'soft', 'font-size': 12 }, '1 g'), dot, value); cell.append(s); cell.classList.add('dial');
      let to = [0, 0], at = [0, 0];
      return { cell, live(l) { const v = k.v(l), a = l.state.accel; write(value, v == null ? '–' : k.text(v) + ' g'); if (v != null) { const f = Math.min(1, 1.5 / (v || 1)) * 52 / 9.81; to = [-a[0] * f, -a[2] * f]; } },
        frame(ms) { const f = 1 - Math.exp(-ms / 60); at = at.map((q, i) => q + (to[i] - q) * f); dot.setAttribute('cx', (100 + at[0]).toFixed(1)); dot.setAttribute('cy', (88 + at[1]).toFixed(1)); } };
    }
    if (it.s === 'turn') { const a = svg('svg', { viewBox: '0 0 24 24' }); a.append(svg('path', { d: k.d })); cell.append(a); return { cell, live: l => cell.classList.toggle('on', !!k.on(l)) }; }
    if (it.s === 'bar' && it.t === 'rpm') { const r = RevBar(); cell.className = 'cell revcell'; cell.append(r.el); return { cell, live: l => r.update(l) }; }
    if (it.s === 'bar') {
      const fill = document.createElement('i'); cell.append(number, make('line', fill), under);
      return { cell, live(l) { const v = say(l), d = k.scale(l); if (v == null) return; const band = (d.bands || []).find(b => v >= b[0] && v <= b[1]); fill.style.transform = `scaleX(${limitTo((v - d.min) / (d.max - d.min), 0, 1).toFixed(3)})`; const c = band ? band[2] : d.colour || Low; fill.style.background = old ? Paint[c] || Cream : c; } };
    }
    if (it.s === 'dial' && it.t !== 'clock') {
      let now = null, key = '';
      return { cell, live(l) {
        const d = k.scale(l), id = JSON.stringify([d.max, d.bands]), v = k.v(l);
        if (id !== key) { key = id; const before = now && now.shown; now = old ? oldDial(d, label) : dial(d, label, !!k.middle); now.shown = before; cell.replaceChildren(now.el); }
        now.to = v; write(now.value, k.middle ? k.middle(l) : k.text(v, l));
      }, frame(ms) {
        if (!now) return;
        now.shown = now.shown == null ? now.to : now.shown + (now.to - now.shown) * (1 - Math.exp(-ms / 45));          // needles have a little weight
        now.move(now.shown);
      } };
    }
    if (it.t === 'clock' && it.s === 'dial') { const c = clockFace(old); let was = 0; c.tick(); cell.append(c.el); return { cell, live() {}, frame() { const t = Math.floor(Date.now() / 1000); if (t !== was) { was = t; c.tick(); } } }; }
    if (it.t === 'clock') { cell.append(number, under); return { cell, live() {}, frame() { const t = nowText(); if (number.textContent !== t) { number.textContent = t; cell.style.setProperty('--n', t.length); } } }; }
    let base = null, at = 0, moving = false;                      // the clock runs by itself between two messages
    cell.append(number, under);
    return { cell, live(l) { const v = say(l); if (k.shift) cell.classList.toggle('shift', k.shift(l)); if (it.t === 'time') { if (v == null) { base = null; return; } base = v; at = performance.now(); moving = l.connection === 'live'; } },
      frame: it.t === 'time' ? () => { if (base != null) write(number, clock(base + (moving ? Math.min(.3, (performance.now() - at) / 1000) : 0))); } : null };
  }

  // One panel on a page. show() draws the template, live() takes the live event of the program.
  function View() {
    const el = make('pw');
    let parts = [], last = null, before = performance.now(), going = true;
    (function frame() { if (!going) return; const now = performance.now(); for (const p of parts) if (p.frame) p.frame(now - before); before = now; requestAnimationFrame(frame); })();
    const live = l => { last = l; if (l.car && l.state) for (const p of parts) p.live(l); };
    return { el, live, show(panel, lang) {
      const old = panel.look === 'classic'; el.className = old ? 'pw classic' : 'pw';
      parts = panel.items.filter(i => Kinds[i.t] && Kinds[i.t].styles.includes(i.s)).map(i => widget(i, Words[lang] || Words.en, old));
      el.replaceChildren(...panel.items.filter(i => Kinds[i.t] && Kinds[i.t].styles.includes(i.s)).map((i, n) => { const box = make('', parts[n].cell); box.style.cssText = `left:${i.x / GRID * 100}%;top:${i.y / GRID * 100}%;width:${i.w / GRID * 100}%;height:${i.h / GRID * 100}%`; return box; }));
      if (last) live(last);
    }, destroy() { going = false; } };
  }

  // ---- ready templates for a wide and a tall screen
  const items = list => list.map(([t, s, x, y, w, h]) => ({ t, s, x, y, w, h }));
  const grid = (cols, list, top = 5) => items([['rpm', 'bar', 0, 0, 24, top], ...list.map((t, i) => { const rows = Math.ceil(list.length / cols), w = 24 / cols, y = r => top + Math.round((24 - top) * r / rows), r = Math.floor(i / cols); return [t, 'num', i % cols * w, y(r), w, y(r + 1) - y(r)]; })]);
  const Ready = {
    race: { wide: grid(3, ['speed', 'gear', 'delta', 'time', 'sector', 'lap']), tall: grid(2, ['speed', 'gear', 'delta', 'time', 'sector', 'lap'], 3) },
    dials: { wide: items([['rpm', 'dial', 0, 0, 8, 19], ['speed', 'dial', 16, 0, 8, 19], ['turnLeft', 'turn', 8, 1, 2, 4], ['delta', 'num', 10, 1, 4, 4], ['turnRight', 'turn', 14, 1, 2, 4], ['fuel', 'dial', 8, 5, 4, 9], ['water', 'dial', 12, 5, 4, 9], ['time', 'num', 8, 14, 8, 5], ['lamps', 'lamps', 3, 19, 18, 5]]),
      tall: items([['turnLeft', 'turn', 0, 0, 4, 2], ['turnRight', 'turn', 20, 0, 4, 2], ['rpm', 'dial', 4, 0, 16, 9], ['speed', 'dial', 0, 9, 12, 6], ['delta', 'num', 12, 9, 12, 3], ['time', 'num', 12, 12, 12, 3], ['fuel', 'dial', 0, 15, 8, 5], ['water', 'dial', 8, 15, 8, 5], ['oil', 'dial', 16, 15, 8, 5], ['lamps', 'lamps', 0, 20, 24, 4]]) },
    classic: { look: 'classic', wide: items([['speed', 'dial', 0, 0, 8, 19], ['rpm', 'dial', 16, 0, 8, 19], ['turnLeft', 'turn', 10, 0, 2, 3], ['turnRight', 'turn', 12, 0, 2, 3], ['fuel', 'dial', 8, 3, 4, 8], ['water', 'dial', 12, 3, 4, 8], ['oil', 'dial', 8, 11, 4, 8], ['clock', 'dial', 12, 11, 4, 8], ['lamps', 'lamps', 4, 19, 16, 5]]),
      tall: items([['turnLeft', 'turn', 8, 0, 4, 2], ['turnRight', 'turn', 12, 0, 4, 2], ['speed', 'dial', 0, 2, 24, 8], ['rpm', 'dial', 0, 10, 24, 8], ['fuel', 'dial', 0, 18, 6, 3], ['water', 'dial', 6, 18, 6, 3], ['oil', 'dial', 12, 18, 6, 3], ['clock', 'dial', 18, 18, 6, 3], ['lamps', 'lamps', 1, 21, 22, 3]]) },
    revs: { wide: grid(2, ['gear', 'speed'], 6), tall: grid(1, ['gear', 'speed'], 3) },
    times: { wide: grid(2, ['delta', 'time', 'sector', 'left']), tall: grid(1, ['delta', 'time', 'sector', 'left'], 3) },
    car: { wide: grid(3, ['fuel', 'water', 'oil', 'brakes', 'damage', 'speed']), tall: grid(2, ['fuel', 'water', 'oil', 'brakes', 'damage', 'speed'], 3) }
  };
  return { View, Lamps, format, dayTime, nowText, RevBar, zonesOf, Kinds, Words, Ready, GRID };
})();
