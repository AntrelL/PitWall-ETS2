// ---- phones and other small screens -----------------------------------------------------------
// QR code of one fixed size: version 4 (33 x 33), correction level M, up to 62 bytes. An address of this program always fits.
function qrCode(text) {
  const data = new TextEncoder().encode(text), n = 33;
  if (data.length > 62) throw new Error('QR');
  const bits = []; const push = (v, k) => { while (k--) bits.push(v >> k & 1); };
  push(4, 4); push(data.length, 8); for (const b of data) push(b, 8);
  push(0, Math.min(4, 512 - bits.length)); while (bits.length % 8) bits.push(0);
  const words = []; for (let i = 0; i < bits.length; i += 8) words.push(parseInt(bits.slice(i, i + 8).join(''), 2));
  for (let i = 0; words.length < 64; i++) words.push(i % 2 ? 17 : 236);
  // Reed-Solomon over GF(256): two blocks of 32 words with 18 more each
  const exp = [], log = []; for (let i = 0, x = 1; i < 255; i++) { exp[i] = x; log[x] = i; x <<= 1; if (x > 255) x ^= 285; }
  const mul = (a, b) => a && b ? exp[(log[a] + log[b]) % 255] : 0;
  let gen = [1]; for (let i = 0; i < 18; i++) { const g = [...gen, 0]; gen.forEach((c, j) => { g[j + 1] ^= mul(c, exp[i]); }); gen = g; }
  const blocks = [words.slice(0, 32), words.slice(32)], checks = blocks.map(b => { const r = [...b, ...Array(18).fill(0)]; for (let i = 0; i < 32; i++) { const c = r[i]; gen.forEach((g, j) => { r[i + j] ^= mul(g, c); }); } return r.slice(32); });
  const out = []; for (const set of [blocks, checks]) for (let i = 0; i < set[0].length; i++) for (const b of set) out.push(b[i]);
  // Fixed patterns; null is free for the data
  const base = Array.from({ length: n }, () => Array(n).fill(null)), box = (y, x, f, r) => { for (let i = -r; i <= r; i++) for (let j = -r; j <= r; j++) if (base[y + i] && x + j >= 0 && x + j < n) base[y + i][x + j] = +f(Math.max(Math.abs(i), Math.abs(j))); };
  for (const [y, x] of [[3, 3], [3, n - 4], [n - 4, 3]]) box(y, x, d => d !== 2 && d !== 4, 4);
  box(26, 26, d => d !== 1, 2);
  for (let i = 8; i < n - 8; i++) base[6][i] = base[i][6] = +(i % 2 === 0);
  const format = Array.from({ length: 15 }, (_, i) => [i < 6 ? [i, 8] : i < 8 ? [i + 1, 8] : i === 8 ? [8, 7] : [8, 14 - i], i < 8 ? [8, n - 1 - i] : [n - 15 + i, 8]]);
  for (const p of format.flat()) base[p[0]][p[1]] = 0;
  base[n - 8][8] = 1;
  const masks = [(y, x) => (y + x) % 2, y => y % 2, (y, x) => x % 3, (y, x) => (y + x) % 3, (y, x) => ((y >> 1) + Math.floor(x / 3)) % 2, (y, x) => y * x % 2 + y * x % 3, (y, x) => (y * x % 2 + y * x % 3) % 2, (y, x) => ((y + x) % 2 + y * x % 3) % 2];
  let best = null, least = Infinity;
  masks.forEach((mask, m) => {
    const q = base.map(r => [...r]); let k = 0;
    for (let x = n - 1, up = true; x > 0; x -= 2, up = !up) { if (x === 6) x--; for (let s = 0; s < n; s++) for (const c of [x, x - 1]) { const y = up ? n - 1 - s : s; if (base[y][c] === null) { q[y][c] = (out[k >> 3] >> 7 - k % 8 & 1 || 0) ^ +!mask(y, c); k++; } } }
    let f = m, r = f << 10; for (let i = 14; i >= 10; i--) if (r >> i & 1) r ^= 1335 << i - 10;      // level M is 00
    f = (f << 10 | r) ^ 21522;
    format.forEach((ps, i) => { for (const p of ps) q[p[0]][p[1]] = f >> i & 1; });
    // The mask with the fewest long runs, squares of one colour and false corners
    let bad = 0;
    for (const g of [q, q[0].map((_, i) => q.map(r => r[i]))]) for (const row of g) {
      const s = row.join(''); for (const run of s.match(/0{5,}|1{5,}/g) || []) bad += run.length - 2;
      for (let i = 0; i + 11 <= n; i++) if (s.startsWith('10111010000', i) || s.startsWith('00001011101', i)) bad += 40;
    }
    for (let y = 1; y < n; y++) for (let x = 1; x < n; x++) if (q[y][x] === q[y - 1][x] && q[y][x] === q[y][x - 1] && q[y][x] === q[y - 1][x - 1]) bad += 3;
    bad += Math.floor(Math.abs(q.flat().reduce((a, b) => a + b) / n / n * 100 - 50) / 5) * 10;
    if (bad < least) { least = bad; best = q; }
  });
  return best;
}
function qrPicture(text) {
  const q = qrCode(text), c = h('canvas.qr', { role: 'img', 'aria-label': 'QR-код' }), k = 6, g = c.getContext('2d');
  c.width = c.height = (q.length + 8) * k; g.fillStyle = '#fff'; g.fillRect(0, 0, c.width, c.height); g.fillStyle = '#000';
  q.forEach((r, y) => r.forEach((v, x) => { if (v) g.fillRect((x + 4) * k, (y + 4) * k, k, k); }));
  return c;
}

const ScreenLayouts = [['race', 'Гонка'], ['dials', 'Стрелочные приборы'], ['classic', 'Классика'], ['revs', 'Обороты и передача'], ['times', 'Время'], ['car', 'Состояние машины']];
let screenAddress = '';
function screensBlock() {
  const s = S.screens || { on: false, addresses: [], devices: [] }, save = p => act(async () => { S.screens = await rpc('screens.set', p); S.view.refresh(); });
  // The home network first, addresses of virtual machines and VPN after it.
  const rank = a => a.includes('//192.168.') ? 0 : a.includes('//10.') ? 1 : 2, list = [...s.addresses].sort((a, b) => rank(a) - rank(b));
  const address = list.includes(screenAddress) ? screenAddress : list[0];
  return h('div.card.phones', {}, h('div.row.between', {}, h('h2', {}, 'Телефон как приборы'), h('button' + (s.on ? '' : '.primary'), { onclick: save({ on: !s.on }) }, s.on ? 'Выключить' : 'Включить')),
    h('p.dim', {}, 'Телефон или планшет в той же сети показывает обороты, передачу и время. Приложение не нужно, управлять с него ничем нельзя.'),
    s.on && (address ? h('div.phoneadd', {}, qrPicture(address), h('div', {}, h('b', {}, 'Наведите камеру телефона на код'), h('span.dim', {}, 'или наберите адрес в браузере'),
      list.length > 1 ? h('select', { 'aria-label': 'Адрес этого компьютера', onchange: e => { screenAddress = e.target.value; S.view.refresh(); } }, list.map(a => h('option', { value: a, selected: a === address }, a.split('/')[2]))) : null,
      h('code', {}, address), h('div.row.wrap', {}, h('button', { onclick: () => copyText(address, 'Адрес скопирован') }, 'Скопировать'), h('button', { title: 'Старые коды перестанут работать', onclick: save({ newKey: true }) }, 'Сменить код')))) : h('p.yellow', {}, 'Этот компьютер не подключён к сети.')),
    s.on && BOOT.os !== 'linux' && h('p.dim', {}, 'Если телефон не открывает адрес, разрешите PitWall доступ к сети в брандмауэре Windows.'),
    s.on && s.devices.map(d => h('div.phone', {}, h('i', { class: d.online ? 'on' : '', style: `aspect-ratio:${d.w}/${d.h}` }), h('div', {}, h('b.ell', {}, document.createTextNode(d.name)), h('span.dim', {}, document.createTextNode(`${d.w} × ${d.h}`))),
      h('select', { 'aria-label': 'Что показывать', onchange: act(async e => { S.screens = await rpc('screens.layout', { id: d.id, layout: e.target.value }); }) }, ScreenLayouts.map(([k, n]) => h('option', { value: k, selected: k === d.layout }, n)), S.panels.map(p => h('option', { value: p.id, selected: p.id === d.layout }, document.createTextNode(p.name)))),
      h('button.quiet', { 'aria-label': 'Убрать устройство', title: 'Убрать устройство', onclick: act(async () => { S.screens = await rpc('screens.forget', { id: d.id }); S.view.refresh(); }) }, '×'))),
    s.on && s.devices.length > 0 && h('p.dim', {}, 'Коснитесь экрана телефона, чтобы развернуть приборы. Отключите на нём автоматическую блокировку.'));
}
