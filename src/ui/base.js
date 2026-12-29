'use strict';
// ---- DOM, RPC, formatting -------------------------------------------------------
const $ = s => document.querySelector(s);
function h(tag, props, ...children) {
  const [name, ...classes] = tag.split('.');
  const e = document.createElement(name || 'div');
  if (classes.length) e.className = classes.join(' ');
  for (const [k, v] of Object.entries(props || {})) {
    if (v == null || v === false) continue;
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'class') e.className += ' ' + v;
    else if (k === 'value' || k === 'checked' || k === 'disabled' || k === 'selected') e[k] = v;
    else e.setAttribute(k, v === true ? '' : k === 'title' || k === 'placeholder' || k === 'aria-label' ? L(String(v)) : v);
  }
  for (const c of children.flat(9)) if (c != null && c !== false) e.append(typeof c === 'string' ? L(c) : c);
  return e;
}
const fill = (e, ...c) => { e.replaceChildren(...c.flat(9).filter(x => x != null && x !== false).map(x => typeof x === 'string' ? L(x) : x)); return e; };

// ---- the program behind the page: WebView2 on Windows, a WebSocket to the local program elsewhere
const wire = window.chrome && chrome.webview ? { send: t => chrome.webview.postMessage(t), listen: f => chrome.webview.addEventListener('message', e => f(e.data)) } : (() => {
  const s = new WebSocket(`ws://${location.host}/ws?k=${BOOT.key}&id=${BOOT.id}`), waiting = []; let f = () => {};
  s.onopen = () => { for (const t of waiting.splice(0)) s.send(t); };
  s.onmessage = e => f(JSON.parse(e.data));
  s.onclose = () => { document.body.replaceChildren(h('div.gone', {}, h('h2', {}, 'PitWall закрыт'), h('p.dim', {}, 'Программа остановлена или открыта в другом окне. Запустите её снова.'))); };
  return { send: t => s.readyState === 1 ? s.send(t) : waiting.push(t), listen: g => { f = g; } };
})();
// What a browser does itself instead of the program.
const pageMethods = window.chrome && chrome.webview ? {} : {
  'window.open': p => { window.open(`/?k=${BOOT.key}&page=${p.page}`, '_blank', `popup,width=${(p.params || {}).w || 1280},height=${(p.params || {}).h || 800}`); return 0; },
  'window.close': () => { window.close(); return true; },
  'window.fullscreen': () => { if (document.fullscreenElement) document.exitFullscreen(); else document.documentElement.requestFullscreen(); return true; }
};

const pending = new Map();
let rpcId = 0;
function rpc(method, params = {}) {
  if (pageMethods[method]) return Promise.resolve(pageMethods[method](params));
  if (method === 'window.page') document.title = params.title + ' - PitWall';
  return new Promise((resolve, reject) => {
    const id = ++rpcId;
    pending.set(id, { resolve, reject });
    wire.send(JSON.stringify({ id, method, params }));
  });
}
const listeners = {};
const on = (event, f) => (listeners[event] ||= []).push(f);
wire.listen(m => {
  if (m.event) { for (const f of listeners[m.event] || []) f(m.data); return; }
  const p = pending.get(m.id);
  if (!p) return;
  pending.delete(m.id);
  m.error ? p.reject(new Error(m.error)) : p.resolve(m.result);
});
// Runs an action from a click handler: failures always reach the user.
const act = f => async (...a) => { try { return await f(...a); } catch (e) { toast(e.message, { error: true }); } };

// A small number with a quieter unit: "25%", "59.8 / 70 l".
function setNum(e, text) {
  const s = L(text);
  if (e.shown === s) return;
  e.shown = s;
  const m = /^([−+]?\d[\d.\s/]*)(\D.*)$/.exec(s);
  if (m) e.replaceChildren(m[1].trimEnd(), h('i.unit', {}, (/\s$/.test(m[1]) ? '\u00a0' : '') + m[2])); else e.textContent = s;
}
function toast(text, { error = false, action, onaction, ms = error ? 7000 : 4000 } = {}) {
  const t = h('div.toast' + (error ? '.error' : ''), {}, h('span', {}, text));
  const leave = () => { t.classList.add('out'); setTimeout(() => t.remove(), 160); };
  if (action) t.append(h('button', { onclick: () => { leave(); onaction(); } }, action));
  $('#toasts').append(t);
  setTimeout(leave, action ? 9000 : ms);
}
function ask({ title, text, ok, danger, input }) {
  return new Promise(resolve => {
    const d = $('#dialog');
    const field = input != null ? h('input', { value: input, 'aria-label': title }) : null;
    const done = v => { d.onclose = null; d.close(); resolve(v); };
    fill(d, h('form', { method: 'dialog', class: 'stack', onsubmit: e => { e.preventDefault(); done(field ? field.value.trim() : true); } },
      h('h2', {}, title), text && h('p.dim', {}, text), field,
      h('div.row', { style: 'justify-content:flex-end' },
        h('button', { type: 'button', onclick: () => done(null) }, 'Отмена'),
        h('button.' + (danger ? 'danger' : 'primary'), { type: 'submit' }, ok))));
    // The close event is delayed: it may belong to a previous dialog while this one is open.
    d.onclose = () => { if (!d.open) resolve(null); };
    d.showModal();
    if (field) field.select();
  });
}

const pad = (n, l = 2) => String(n).padStart(l, '0');
function fmtTime(s, digits = 3) {
  if (s == null || !isFinite(s)) return '—';
  const k = 10 ** digits, v = Math.round(Math.abs(s) * k), sec = Math.floor(v / k);
  const tail = digits ? '.' + pad(v % k, digits) : '';
  return (s < 0 ? '−' : '') + Math.floor(sec / 60) + ':' + pad(sec % 60) + tail;
}
function fmtGap(s, d = 3) {
  if (s == null || !isFinite(s)) return '';
  const v = Math.abs(s).toFixed(d);
  return (+v === 0 ? '' : s < 0 ? '−' : '+') + v;
}
const fmtDate = iso => { const m = /(\d+)-(\d+)-(\d+)T(\d+):(\d+)/.exec(iso || ''); return m ? (Lang.en ? `${m[1]}-${m[2]}-${m[3]}` : `${m[3]}.${m[2]}.${m[1]}`) + ` ${m[4]}:${m[5]}` : '—'; };
const kmh = v => v * 3.6;
const fmtDist = m => m >= 1000 ? (m / 1000).toFixed(2) + ' км' : Math.round(m) + ' м';
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const plural = (n, a, b, c) => { if (Lang.en) return n + ' ' + L(n === 1 ? a : c); const d = n % 10, e = n % 100; return n + ' ' + (d === 1 && e !== 11 ? a : d >= 2 && d <= 4 && (e < 12 || e > 14) ? b : c); };

// ---- geometry: same conventions as src/core/geometry.h ---------------------------
const dirOf = h => [-Math.sin(2 * Math.PI * h), -Math.cos(2 * Math.PI * h)];
const headingOf = (dx, dz) => { const h = Math.atan2(-dx, -dz) / (2 * Math.PI); return h - Math.floor(h); };
const angleDiff = (a, b) => { const d = a - b; return d - Math.floor(d + .5); };
function nearest(path, x, z) {
  let best = null, run = 0;
  for (let i = 0; i + 1 < path.length; i++) {
    const [ax, az] = path[i], dx = path[i + 1][0] - ax, dz = path[i + 1][1] - az, len = Math.hypot(dx, dz);
    const f = len > 1e-9 ? clamp(((x - ax) * dx + (z - az) * dz) / (len * len), 0, 1) : 0;
    const off = Math.hypot(x - ax - dx * f, z - az - dz * f);
    if (!best || off < best.off) best = { off, dist: run + len * f, x: ax + dx * f, z: az + dz * f, heading: headingOf(dx, dz) };
    run += len;
  }
  return best;
}
const pathLength = p => p.reduce((s, q, i) => i ? s + Math.hypot(q[0] - p[i - 1][0], q[1] - p[i - 1][1]) : 0, 0);
function simplify(p, eps) {                    // Douglas-Peucker, iterative
  if (p.length < 3) return p.slice();
  const keep = new Uint8Array(p.length); keep[0] = keep[p.length - 1] = 1;
  const stack = [[0, p.length - 1]];
  while (stack.length) {
    const [a, b] = stack.pop();
    let far = 0, at = -1;
    const dx = p[b][0] - p[a][0], dz = p[b][1] - p[a][1], l2 = dx * dx + dz * dz;
    for (let i = a + 1; i < b; i++) {
      const f = l2 ? clamp(((p[i][0] - p[a][0]) * dx + (p[i][1] - p[a][1]) * dz) / l2, 0, 1) : 0;
      const o = Math.hypot(p[i][0] - p[a][0] - dx * f, p[i][1] - p[a][1] - dz * f);
      if (o > far) { far = o; at = i; }
    }
    if (far > eps) { keep[at] = 1; stack.push([a, at], [at, b]); }
  }
  return p.filter((_, i) => keep[i]);
}

// ---- application state -----------------------------------------------------------
const S = { hist: [], markers: [], ui: {}, tracks: [], runs: [], roads: null, live: null, game: {}, selectedTrack: '', view: null };
const trackById = id => S.tracks.find(t => t.id === id);
const runById = id => S.runs.find(r => r.id === id);
const isFinish = (circuit, i, n) => !circuit && i === n - 1;
const gateLabel = (g, i, circuit, n) => g.name || (i === 0 ? (circuit ? 'Старт / финиш' : 'Старт') : isFinish(circuit, i, n) ? 'Финиш' : 'Точка ' + i);
// Purple: best ever; green: faster than the reference run; yellow: slower.
function sectorClass(p, n, ref, best) {
  if (p.missed) return 'red';
  const s = (p.gate === 0 ? n : p.gate) - 1, r = ref && ref.find(q => q.lap === p.lap && q.gate === p.gate && !q.missed);
  if (best && best[s] > 0 && p.segment <= best[s] + 5e-4) return 'purple';
  if (!r) return best && best[s] > 0 ? 'yellow' : 'purple';
  return p.segment < r.segment ? 'green' : 'yellow';
}
