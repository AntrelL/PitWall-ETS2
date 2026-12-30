// ---- radio: push to talk, one speaker at a time -----------------------------------------------------
// Works in the main window. Voice is 8 kHz mu-law in frames of 40 ms: a real set carries no more than 3 kHz anyway.
// The sound of the set is made where it is heard; only a clean compressed voice travels.
const RADIO = { on: false, channel: 0, memory: [446, 446.1, 446.2, 446.3, 446.4, 446.5], volume: .8, noise: .35, cabin: .5, squelch: true, distance: true, roger: false, scan: false, prompts: true, voice: false, mic: '', key: BOOT.os === 'linux' ? 'x11:105' : 'key:163', keyName: 'Right Ctrl' };
const RadioNames = { off: 'Выключена', idle: 'Свободно', tx: 'Идёт передача', rx: 'Приём', busy: 'Занято' };
const radioSet = () => ({ ...RADIO, ...(S.ui && S.ui.radio) });
// The common volume of the program, 0 to 1. Squared, because the ear hears loudness that way.
const masterVolume = () => S.ui && S.ui.volume !== undefined ? S.ui.volume : .5, loudness = () => masterVolume() ** 2;
const radioMhz = r => r.memory[r.channel] || 446;
const sameMhz = (a, b) => Math.abs(a - b) < STEP / 2, radioHears = (r, mhz) => sameMhz(mhz, radioMhz(r)) || r.scan && r.memory.some(f => sameMhz(f, mhz));
const AHEAD = .15;                                          // seconds, more than two updates of the telemetry
const ANSWER = 6;                                          // seconds in which the talk button answers on the channel of the last call
const FRAME = 320, RATE = 8000, BAND = [440, 470], STEP = .0125, TALK_LIMIT = 60;

function toMulaw(f) {
  const out = new Uint8Array(f.length);
  for (let i = 0; i < f.length; i++) {
    let s = Math.round(clamp(f[i], -1, 1) * 32635); const sign = s < 0 ? 0x80 : 0; if (sign) s = -s; s += 132;
    let e = 7; for (let m = 0x4000; !(s & m) && e > 0; m >>= 1) e--;
    out[i] = ~(sign | e << 4 | s >> e + 3 & 15) & 255;
  }
  return out;
}
function fromMulaw(b) {
  const out = new Float32Array(b.length);
  for (let i = 0; i < b.length; i++) { const v = ~b[i] & 255, e = v >> 4 & 7, s = ((v & 15) * 8 + 132 << e) - 132; out[i] = (v & 128 ? -s : s) / 32768; }
  return out;
}
const pack = b => btoa(String.fromCharCode(...b)), unpack = t => Uint8Array.from(atob(t), c => c.charCodeAt(0));

// Runs on the audio thread. "mic" cuts the voice into frames; "set" is the receiver: a queue against uneven delivery and a calculated FM link.
// The voice modulates a carrier, the carrier fades and gets noise, a discriminator turns it back into sound. So hiss, clicks near the limit
// of the range, flutter that follows the speed of the car and the burst when the carrier goes away come out by themselves. Both change between the rate of the sound card
// and 8 kHz themselves: Firefox does not connect a microphone to a context of another rate.
const RADIO_WORKLET = `
class Mic extends AudioWorkletProcessor {
  constructor() { super(); this.on = false; this.b = new Float32Array(${FRAME}); this.n = 0; this.sum = this.count = this.phase = 0; this.port.onmessage = e => { if (!e.data && this.on && this.n) this.flush(); this.on = e.data; if (!this.on) this.port.postMessage(null); }; }
  flush() { this.port.postMessage(this.b.slice().fill(0, this.n)); this.n = 0; }
  process(i) { const x = i[0][0]; if (this.on) for (let k = 0; k < 128; k++) { this.sum += x ? x[k] : 0; this.count++; this.phase += ${RATE} / sampleRate; if (this.phase < 1) continue; this.phase -= 1; this.b[this.n++] = this.sum / this.count; this.sum = this.count = 0; if (this.n === ${FRAME}) this.flush(); } return true; }
}
// The sound of the game comes in pieces of uneven length. Without a piece it fades out instead of clicking.
class Game extends AudioWorkletProcessor {
  constructor() { super(); this.q = []; this.at = this.have = this.phase = this.was = this.now = this.gain = 0; this.play = false; this.port.onmessage = ({ data: d }) => { if (!d) { this.q = []; this.at = this.have = 0; this.play = false; return; } this.q.push(d); this.have += d.length; while (this.have > ${RATE} * .25 && this.q.length > 1) { this.have -= this.q.shift().length - this.at; this.at = 0; } }; }
  next() { if (!this.play && this.have > ${RATE} * .05) this.play = true; if (!this.have) this.play = false; this.gain += ((this.play ? 1 : 0) - this.gain) * .02; if (!this.play) return this.now * .98; const v = this.q[0][this.at++]; this.have--; if (this.at === this.q[0].length) { this.q.shift(); this.at = 0; } return v * this.gain; }
  process(i, o) { const out = o[0][0]; for (let k = 0; k < out.length; k++) { this.phase += ${RATE} / sampleRate; while (this.phase >= 1) { this.phase -= 1; this.was = this.now; this.now = this.next(); } out[k] = this.was + (this.now - this.was) * this.phase; } return true; }
}
const IF = ${RATE * 3}, TURN = 2 * Math.PI * 2500 / IF, EMPH = .9;     // 24 kHz, deviation 2.5 kHz, 6 dB an octave as in land mobile sets
class Set extends AudioWorkletProcessor {
  constructor() {
    super(); this.phase = this.was = this.now = 0; this.q = []; this.at = 0; this.open = this.play = this.ending = false; this.tail = this.lost = 0;
    this.noise = .35; this.squelch = true; this.weak = this.speed = 0;
    this.spare = null; this.fade = [0, 0, 0, 0]; this.power = 10; this.shadow = this.low = 0; this.muted = false; this.gate = 0; this.carrier = 0; this.last = this.lastIn = this.voice = this.sound = 0; this.re = 1; this.im = 0;
    // Filter of the intermediate frequency: Butterworth, 5.5 kHz to each side.
    const w = Math.tan(Math.PI * 5500 / IF), n = 1 / (1 + Math.SQRT2 * w + w * w); this.f = [w * w * n, 2 * (w * w - 1) * n, (1 - Math.SQRT2 * w + w * w) * n]; this.zr = [0, 0]; this.zi = [0, 0];
    this.port.onmessage = ({ data: m }) => {
      if (m.frame) { this.q.push(m.frame); if (this.q.length > 12) this.q.splice(0, this.q.length - 4); }
      if (m.open) { this.open = true; this.ending = this.play = this.muted = false; this.tail = this.lost = this.low = 0; this.power = 10; this.q = []; this.at = 0; if (Math.abs(m.speed) > 1) this.shadow = this.gauss(); }
      if (m.end) this.ending = true;
      for (const k of ['noise', 'weak', 'speed', 'squelch']) if (m[k] !== undefined) this[k] = m[k];
    };
  }
  close() { this.open = this.ending = this.play = false; this.q = []; this.at = 0; this.tail = 640; this.port.postMessage('closed'); }
  process(i, o) {
    const out = o[0][0];
    for (let k = 0; k < out.length; k++) {
      this.phase += ${RATE} / sampleRate;
      while (this.phase >= 1) { this.phase -= 1; this.was = this.now; this.now = this.next(); }
      out[k] = this.was + (this.now - this.was) * this.phase;
    }
    return true;
  }
  gauss() { if (this.spare !== null) { const v = this.spare; this.spare = null; return v; } const r = Math.sqrt(-2 * Math.log(1 - Math.random())), a = 2 * Math.PI * Math.random(); this.spare = r * Math.sin(a); return r * Math.cos(a); }
  filter(x, z) { const [b, a1, a2] = this.f, y = b * x + z[0]; z[0] = 2 * b * x - a1 * y + z[1]; z[1] = b * x - a2 * y; return y; }
  next() {
    let s = 0;
    if (this.open) {
      if (!this.play && (this.q.length > 2 || this.ending)) this.play = true;
      if (this.play && this.q.length) { s = this.q[0][this.at++]; if (this.at === this.q[0].length) { this.q.shift(); this.at = 0; } this.lost = 0; }
      else if (this.play && this.ending) this.close();
      else if (this.play && ++this.lost > ${RATE} * .8) this.close();
    }
    if (!this.open && this.tail > 0) this.tail--;
    if (!this.open && !this.tail && this.squelch) { this.voice = this.sound = this.gate = 0; return 0; }
    // The transmitter: treble up, deviation limited.
    const lift = (s - EMPH * this.lastIn) * 1.37; this.lastIn = s;
    const v0 = this.voice, v1 = this.voice = Math.tanh(lift * 1.7) * .85;
    // The way through the air: a steady part and reflections. The car crosses their pattern faster the faster it drives.
    const a = Math.min(.5, 2 * Math.PI * Math.max(.6, Math.abs(this.speed) * 1.53) / ${RATE}), h = this.fade, k = 30 * (1 - this.weak) ** 2 + .8, g = Math.sqrt(2 / a);
    h[0] += (this.gauss() - h[0]) * a; h[1] += (h[0] - h[1]) * a; h[2] += (this.gauss() - h[2]) * a; h[3] += (h[2] - h[3]) * a;
    const on = this.open && this.lost < 80 ? 1 : 0, steady = Math.sqrt(k / (k + 1)), loose = g / Math.sqrt(k + 1), ar = on * (steady + loose * h[1]), ai = on * loose * h[3];
    // Hills and buildings: the level wanders by some decibels every 60 m of the way, on top of the fast reflections.
    const way = Math.max(.5, Math.abs(this.speed)) / 60 / ${RATE}; this.shadow += Math.sqrt(2 * way) * this.gauss() - way * this.shadow;
    const level = 32 - 8 * this.noise - 19 * this.weak ** .8 - 7 * this.weak ** 16 + 5.5 * Math.min(1, this.weak * 1.5) * this.shadow;
    const ratio = 10 ** (level / 10), dirt = this.noise > 0 || this.weak > 0 || !on ? Math.sqrt(1.1 / ratio) : 0;
    // The squelch judges the average of 0.1 s, not every flutter, and waits 0.2 s before it closes: the noise swallows the voice first.
    this.power += ((ar * ar + ai * ai) * ratio - this.power) * .00125;
    this.low = this.power < 2 ? this.low + 1 : 0;
    this.muted = this.open && this.squelch && (this.muted ? this.power < 4.5 : this.low > ${RATE} * .2);
    let sum = 0;
    for (let i = 1; i <= 3; i++) {
      this.carrier += TURN * (v0 + (v1 - v0) * i / 3); if (this.carrier > Math.PI) this.carrier -= 2 * Math.PI; else if (this.carrier < -Math.PI) this.carrier += 2 * Math.PI;
      const c = Math.cos(this.carrier), d = Math.sin(this.carrier), x = this.filter(ar * c - ai * d + dirt * this.gauss(), this.zr), y = this.filter(ar * d + ai * c + dirt * this.gauss(), this.zi);
      sum += Math.atan2(y * this.re - x * this.im, x * this.re + y * this.im); this.re = x; this.im = y;
    }
    this.sound = EMPH * this.sound + sum / 3 / TURN / 1.37;
    this.gate += ((this.muted ? 0 : on ? .4 + .6 * Math.min(1, this.power / 10) : this.open || this.tail ? .28 : .2) - this.gate) * .03;      // the loudspeaker is switched, not faded
    // The amplifier rounds the clicks off: straight up to the level of a loud voice, then it bends.
    const v = this.sound * .9, m = Math.abs(v); return (m < .5 ? v : Math.sign(v) * (.5 + .35 * Math.tanh((m - .5) / .35))) * this.gate;
  }
}
registerProcessor('pitwall-mic', Mic); registerProcessor('pitwall-set', Set); registerProcessor('pitwall-game', Game);`;

const Radio = {
  state: 'off', level: 0, error: '', views: new Set(), test: null, from: null, starting: null,
  get here() { return BOOT.main; },
  show(state) { if (state) this.state = state; const b = $('nav button[data-view=radio]'); if (b) b.dataset.radio = this.state; for (const f of this.views) f(); },
  // Brings the set in line with the settings. Called after every change of them.
  async apply() {
    if (!this.here) return;
    const r = radioSet();
    if (!r.on) { this.close(); return; }
    if (!this.ctx) {
      this.starting ||= this.start(r).finally(() => { this.starting = null; });
      await this.starting; if (!this.ctx) return;
    } else if (this.micId !== r.mic) await this.microphone(r.mic);
    this.out.gain.value = r.volume * 1.4 * loudness(); this.set.port.postMessage({ noise: r.noise, squelch: r.squelch }); this.cabin();
    this.show();
  },
  async start(r) {
    const ctx = new AudioContext({ latencyHint: 'interactive' }), url = URL.createObjectURL(new Blob([RADIO_WORKLET], { type: 'text/javascript' }));
    try { await ctx.audioWorklet.addModule(url); } finally { URL.revokeObjectURL(url); }
    const filter = (type, frequency, Q = .7, gain = 0) => new BiquadFilterNode(ctx, { type, frequency, Q, gain }), chain = (...n) => { n.reduce((a, b) => (a.connect(b), b)); return n; };
    this.ctx = ctx; this.set = new AudioWorkletNode(ctx, 'pitwall-set', { numberOfInputs: 0, outputChannelCount: [1] }); this.mic = new AudioWorkletNode(ctx, 'pitwall-mic', { outputChannelCount: [1] });
    this.out = new GainNode(ctx, { gain: r.volume * 1.4 * loudness() }); this.meter = new AnalyserNode(ctx, { fftSize: 2048 });
    // Straight up to 0.6, then bends towards 1: bursts of noise must not clip.
    const limit = new WaveShaperNode(ctx, { curve: Float32Array.from({ length: 4097 }, (_, i) => { const v = (i / 2048 - 1), a = Math.abs(v) * 3; return Math.sign(v) * (a < .6 ? a : .6 + .38 * Math.tanh((a - .6) / .38)); }) }), before = new GainNode(ctx, { gain: 1 / 3 });
    // The small loudspeaker: no bass, no treble, a hump in the middle.
    this.speaker = filter('highpass', 380); chain(this.set, this.speaker, filter('highpass', 300), filter('peaking', 1700, .9, 6), filter('lowpass', 2900), filter('lowpass', 3200), filter('lowpass', 3400), this.out, before, limit, this.meter, ctx.destination);
    const curve = Float32Array.from({ length: 1025 }, (_, i) => Math.tanh((i / 512 - 1) * 1.6)), silent = new GainNode(ctx, { gain: 0 });
    this.input = filter('highpass', 280);
    // The microphone of the driver sits in a helmet, close to the lips: thick and a little dull. Engine and wind get into it.
    this.helmet = [filter('peaking', 650, .8), filter('highshelf', 1900)];
    const hiss = ctx.createBuffer(1, ctx.sampleRate * 3, ctx.sampleRate), h = hiss.getChannelData(0); for (let i = 0; i < h.length; i++) h[i] = Math.random() * 2 - 1;
    const wind = new AudioBufferSourceNode(ctx, { buffer: hiss, loop: true }), engine = [.5, 1, 2].map((order, i) => { const o = new OscillatorNode(ctx, { type: 'sawtooth', frequency: 60 }), v = new GainNode(ctx, { gain: [.7, 1, .35][i] }); o.connect(v); o.start(); return { o, v, order }; });
    this.car = { engine, load: new GainNode(ctx, { gain: 0 }), tone: filter('lowpass', 700), wind: new GainNode(ctx, { gain: 0 }), game: new GainNode(ctx, { gain: 0 }) };
    this.game = new AudioWorkletNode(ctx, 'pitwall-game', { numberOfInputs: 0, outputChannelCount: [1] }); chain(this.game, this.car.game, this.input);
    for (const e of engine) e.v.connect(this.car.load); chain(this.car.load, this.car.tone, this.input); chain(wind, filter('bandpass', 700, .5), this.car.wind, this.input); wind.start();
    chain(this.input, ...this.helmet, filter('lowpass', 3300), filter('lowpass', 3300, 1.2), new DynamicsCompressorNode(ctx, { threshold: -34, ratio: 12, knee: 6, attack: .004, release: .16 }), new GainNode(ctx, { gain: 2.4 }), new WaveShaperNode(ctx, { curve }), this.mic, silent, ctx.destination);
    this.mic.port.onmessage = e => this.frame(e.data);
    this.set.port.onmessage = () => { if (this.state === 'rx') { this.from = null; this.show('idle'); } };
    this.cabin(); this.show('idle'); await this.microphone(r.mic);
  },
  async microphone(id) {
    const turn = this.micTurn = (this.micTurn || 0) + 1;         // a newer request wins
    this.micId = id; this.error = ''; if (this.stream) { this.stream.getTracks().forEach(t => t.stop()); this.source.disconnect(); this.stream = null; }
    try {
      const stream = await navigator.mediaDevices.getUserMedia({ audio: { deviceId: id ? { exact: id } : undefined, echoCancellation: false, noiseSuppression: true, autoGainControl: true } });
      if (!this.ctx || turn !== this.micTurn) { stream.getTracks().forEach(t => t.stop()); return; }
      stream.getAudioTracks()[0].addEventListener('ended', () => this.unplugged(stream));
      this.stream = stream; this.source = this.ctx.createMediaStreamSource(stream); this.source.connect(this.input);
    } catch (e) { if (turn !== this.micTurn) return; this.error = e.name === 'NotAllowedError' ? BOOT.os === 'linux' ? 'Доступ к микрофону запрещён в браузере' : 'Доступ к микрофону запрещён в Windows' : 'Микрофон не найден'; }
    this.show();
  },
  // The microphone was pulled out: end the transmission, take the one the system offers now. Plugged in again, the chosen one returns.
  unplugged(stream) {
    if (stream !== this.stream) return;
    if (this.state === 'tx') this.release();
    this.source.disconnect(); this.stream = null; this.error = 'Микрофон не найден'; this.show(); this.plugged();
  },
  plugged() { clearTimeout(this.plugging); this.plugging = setTimeout(async () => { if (!this.ctx || this.stream) return; await this.microphone(radioSet().mic); if (!this.stream && radioSet().mic) await this.microphone(''); }, 700); },
  // Sound around the driver's microphone. The real one of the game comes from the program while the button is held (src/app/game_sound.h).
  // When the system cannot give it, engine and wind are made from the telemetry: an engine of six cylinders fires three times a turn.
  cabin() {
    if (!this.ctx || !this.car) return;
    const c = S.live && S.live.connection === 'live' && S.live.car, driver = !!c && !(S.link && S.link.remote), level = driver ? radioSet().cabin ** 2 * .06 : 0, real = !!S.gameSound, made = real ? 0 : level, t = this.ctx.currentTime, to = (p, v) => p.setTargetAtTime(v, t, .06);
    to(this.helmet[0].gain, driver ? 4 : 0); to(this.helmet[1].gain, driver ? -5 : 0);
    const rpm = driver ? Math.max(0, c.rpm) : 0, pull = driver ? c.throttle : 0;
    for (const e of this.car.engine) to(e.o.frequency, Math.max(10, rpm / 20 * e.order));
    to(this.car.tone.frequency, 500 + rpm * .12 + pull * 700); to(this.car.load.gain, rpm > 100 ? made * (.05 + .09 * pull + rpm * 8e-6) : 0); to(this.car.wind.gain, driver ? made * Math.min(.5, (c.speed / 60) ** 2 * .22) : 0);
    to(this.car.game.gain, real && !(S.link && S.link.remote) ? radioSet().cabin ** 2 * .2 : 0);
  },
  // Pieces of 16-bit sound, 8 kHz.
  hear(text) { const b = unpack(text), n = new Int16Array(b.buffer), f = Float32Array.from(n, v => v / 32768); this.game.port.postMessage(f, [f.buffer]); },
  listen(on) { if (S.link && S.link.remote) return; if (this.game) this.game.port.postMessage(null); rpc('ui.talk', { on }).catch(() => {}); },
  close() {
    if (this.state === 'tx') this.release();
    if (this.stream) this.stream.getTracks().forEach(t => t.stop());
    if (this.ctx) this.ctx.close();
    this.stream = this.ctx = null; this.from = null; clearTimeout(this.limit); this.show('off');
  },
  tone(list, delay = .01) { if (!this.ctx) return; let t = this.ctx.currentTime + delay; for (const [f, s, v = .25] of list) { if (f) { const o = new OscillatorNode(this.ctx, { frequency: f, type: 'square' }), g = new GainNode(this.ctx, { gain: v }); o.connect(g).connect(this.speaker); o.start(t); o.stop(t + s); } t += s; } },
  // ---- talking
  press(test = false) {
    if (!this.ctx || this.state === 'tx') return;
    if (this.state === 'rx') { this.tone([[480, .12], [0, .08], [480, .12]]); this.show('busy'); setTimeout(() => { if (this.state === 'busy') this.show(this.from === null ? 'idle' : 'rx'); }, 500); return; }
    if (!this.stream) { toast(this.error || 'Микрофон не найден', { error: true }); return; }
    if (window.speechSynthesis) speechSynthesis.cancel(); this.talk = uid(); this.mhz = this.next(); this.test = test ? [] : null; this.tone([[1200, .015, .2]]);
    this.show('tx'); this.listen(true); this.transmit({ type: 'start' }); this.mic.port.postMessage(true);
    this.limit = setTimeout(() => { this.release(); this.tone([[700, .1], [0, .05], [500, .2]]); toast(`Передача остановлена: превышен предел ${TALK_LIMIT} секунд`); }, TALK_LIMIT * 1000);
  },
  // The frequency the button would talk on now. With all channels on, a call is answered where it came from.
  next() { const r = radioSet(); return r.scan && this.called && performance.now() - this.called.at < ANSWER * 1000 && radioHears(r, this.called.mhz) ? this.called.mhz : radioMhz(r); },
  // The frequency in use at this moment.
  get live() { return this.state === 'tx' ? this.mhz : this.state === 'rx' && this.called ? this.called.mhz : this.next(); },
  release() { if (this.state !== 'tx') return; clearTimeout(this.limit); this.level = 0; this.mic.port.postMessage(false); this.listen(false); this.show('idle'); },
  frame(f) {
    if (!f) { this.transmit({ type: 'end', roger: radioSet().roger }); const t = this.test; this.test = null; if (t) this.replay(t); return; }
    this.level = Math.max(...f.map(Math.abs)); this.transmit({ type: 'voice', data: pack(toMulaw(f)) });
  },
  transmit(m) {
    m = { ...m, talk: this.talk, mhz: this.mhz };
    if (this.test) { this.test.push(m); return; }
    rpc('radio.send', m).catch(() => {});                  // nobody is connected: the voice goes into the air, as with a real set
  },
  // Plays messages in the pace of speech.
  replay(list) { let at = 0; for (const m of list) { setTimeout(() => this.receive({ ...m, from: -1 }), at); if (m.type === 'voice') at += FRAME / RATE * 1000; } },
  // 0 near the pits, 1 at the edge of the range. The pits are the nearest marker of that type; without one the signal is always good.
  weakness() {
    const c = S.live && S.live.car, pits = (S.markers || []).filter(m => m.kind === 'pit');
    if (!radioSet().distance || !c || !pits.length) return 0;
    return clamp((Math.min(...pits.map(p => Math.hypot(p.x - c.x, p.z - c.z))) - 800) / 5200, 0, 1);
  },
  get speed() { const c = S.live && S.live.car; return c ? c.speed : 0; },
  // ---- listening
  receive(m) {
    if (!this.ctx || !radioHears(radioSet(), m.mhz) || this.state === 'tx') return;      // who talks does not hear
    if (this.from === null) {
      if (m.type === 'end') return;
      if (window.speechSynthesis) speechSynthesis.cancel(); this.from = m.talk; this.called = { mhz: m.mhz, at: performance.now() }; this.set.port.postMessage({ open: true, weak: this.weakness(), speed: this.speed }); this.show('rx');
    }
    if (m.talk !== this.from) return;                      // two at once: the first one is heard
    if (m.type === 'voice') { const f = fromMulaw(unpack(m.data)); this.level = Math.max(...f.map(Math.abs)); this.set.port.postMessage({ frame: f, weak: this.weakness(), speed: this.speed }, [f.buffer]); }
    this.called.at = performance.now();
    if (m.type === 'end') {
      if (m.roger) { const n = Math.round(RATE * .16), f = new Float32Array(n + 400); for (let i = 0; i < n; i++) f[i + 400] = .28 * Math.sin(2 * Math.PI * (i < n / 2 ? 1050 : 1400) * i / RATE); this.set.port.postMessage({ frame: f }); }
      this.level = 0; this.set.port.postMessage({ end: true });
    }
  },
  // ---- the engineer's computer voice, only on the driver's side
  get prompting() { const r = radioSet(); return this.here && this.ctx && r.on && r.prompts && !(S.link && S.link.remote); },
  // Without a Russian voice the prompts are in English: an English voice cannot read Russian.
  voice(all) {
    const find = l => all.find(v => v.lang.toLowerCase().startsWith(l)), ru = !Lang.en && find('ru');
    return ru ? { voice: ru, en: false } : { voice: find('en'), en: true };
  },
  say(text, urgent = false) {
    if (!window.speechSynthesis || !this.prompting || !radioSet().voice || this.state === 'tx' || this.from !== null) return;
    if (urgent) speechSynthesis.cancel(); else if (speechSynthesis.pending) return;
    const { voice, en } = this.voice(speechSynthesis.getVoices()); if (!voice) return;
    const u = new SpeechSynthesisUtterance(en ? Lang.find(text, 0) : text); u.voice = voice; u.lang = voice.lang; u.volume = clamp(radioSet().volume * loudness(), 0, 1); u.rate = 1.15;
    this.said = u.text; speechSynthesis.speak(u);
  },
  // Metres to the place on the grid, once for every step, then what to correct.
  guide(race) {
    const s = race.staging, was = this.stage; if (!s || race.phase === 'running' || race.phase === 'idle' || race.phase === 'lights') { this.stage = null; return; }
    const t = trackById(S.selectedTrack), tol = gridOf(t).tolerance;
    if (race.phase === 'staged') { if (was !== 'hold') this.say('Держи', true); this.stage = 'hold'; return; }
    if (!t || !t.standingStart || s.distance > 55) { this.stage = null; return; }
    const step = s.inBox ? 0 : s.forward < 0 ? -Math.ceil(-s.forward) : [1, 2, 3, 5, 10, 20, 30, 50].find(n => s.forward <= n + .3), side = Math.abs(s.side) > tol * .7 && s.distance < 32 ? Math.sign(s.side) : 0, key = step + ':' + side;
    if (step === undefined || key === was) return;
    this.stage = key;
    this.say(step === 0 ? (s.stopped ? s.headingError > 0 ? 'Довернуть правее' : 'Довернуть левее' : 'Стоп') : step < 0 ? 'Назад ' + -step : String(step) + (side ? side > 0 ? ', левее' : ', правее' : ''), true);
  },
  // The start by ear: "get ready" a second before the first light, five lights, the start. Each sound is ordered a moment ahead for its exact
  // time, earlier by the delay of the sound card; the game's clock decides, so a pause or a false start stops the row.
  countdown(race) {
    if (race.phase === 'running') { if (this.cues && this.cues.size && !this.cues.has('go')) this.cue('go', 0); this.cues = null; return; }
    if (race.phase !== 'staged' && race.phase !== 'lights' || !race.countdown) { this.cues = null; return; }
    this.cues ||= new Set(); const { light, go } = race.countdown;
    this.cue('ready', light - 1); for (let i = 0; i < 5; i++) this.cue(i, light + i); if (go !== undefined) this.cue('go', go);
  },
  cue(name, due) {
    if (this.cues.has(name) || due > AHEAD) return;
    this.cues.add(name); if (due < -.3 || !this.prompting) return;   // the radio was turned on half-way
    this.tone(name === 'ready' ? [[440, .09], [0, .07], [440, .09]] : name === 'go' ? [[1000, .55]] : [[620, .14]], Math.max(0, due - (this.ctx.outputLatency || this.ctx.baseLatency || 0)));
  }
};
if (navigator.mediaDevices && navigator.mediaDevices.addEventListener) navigator.mediaDevices.addEventListener('devicechange', () => { if (!Radio.ctx) return; if (Radio.stream && Radio.micId !== radioSet().mic) Radio.microphone(radioSet().mic).then(() => { if (!Radio.stream) Radio.plugged(); }); else Radio.plugged(); });
// A browser may keep the sound off until the first click.
document.addEventListener('pointerdown', () => { if (Radio.ctx && Radio.ctx.state === 'suspended') Radio.ctx.resume(); });
on('cabin', d => { if (d.works !== undefined) { S.gameSound = d.works; Radio.cabin(); if (S.viewName === 'radio' && S.view) S.view.refresh(); } if (d.sound && Radio.ctx) Radio.hear(d.sound); });
on('radio', d => { if (d.from !== BOOT.id && Radio.here) Radio.receive(d); });
on('ptt', d => { if (!Radio.here) return; if (d.learned !== undefined) { if (Radio.onlearn) Radio.onlearn(d); } else if (d.down) Radio.press(); else Radio.release(); });
on('live', l => { if (Radio.ctx) Radio.cabin(); if (Radio.ctx && l.race && S.tracks) { Radio.guide(l.race); Radio.countdown(l.race); } });
on('race', e => {
  if (!Radio.ctx) return;
  if (e.type === 'phase') return;
  if (e.type === 'pit' && e.say) Radio.say(e.say, true); else if (['warning', 'lap', 'finish'].includes(e.type)) Radio.say(e.text);
});

function RadioView() {
  const state = h('div.r-state'), meter = h('i'), freq = h('input.num.r-freq', { inputmode: 'decimal', 'aria-label': 'Частота, МГц', onchange: () => tune(parseFloat(freq.value.replace(',', '.'))) });
  const save = act(async v => { S.ui.radio = { ...radioSet(), ...v }; await rpc('ui.set', { radio: S.ui.radio }); await Radio.apply(); render(); });
  const tune = f => { const r = radioSet(), memory = [...r.memory]; if (isFinite(f)) memory[r.channel] = +(Math.round(clamp(f, ...BAND) / STEP) * STEP).toFixed(4); save({ memory }); };
  const hold = (name, test, cls) => { const b = h('button' + cls, { onpointerdown: e => { if (e.button) return; b.setPointerCapture(e.pointerId); Radio.press(test); }, onpointerup: () => Radio.release(), onpointercancel: () => Radio.release() }, name); return b; };
  const talk = hold('Говорить', false, '.r-talk'), check = hold('Проверка микрофона', true, '');
  const body = h('div.r-side'), front = h('div.card.r-set'); let mics = [], learning = false;
  Radio.onlearn = d => { learning = false; if (d.learned) save({ key: d.learned, keyName: d.name }); else render(); };
  const range = (name, key) => h('label.r-range', {}, h('span', {}, name), h('input', { type: 'range', min: 0, max: 1, step: .05, value: radioSet()[key], 'aria-label': name, onchange: e => save({ [key]: +e.target.value }) }));
  const tick = (name, key, title) => h('label.check', { title }, h('input', { type: 'checkbox', checked: radioSet()[key], onchange: e => save({ [key]: e.target.checked }) }), name);
  const noVoice = () => {
    const all = window.speechSynthesis ? speechSynthesis.getVoices() : [], { voice, en } = Radio.voice(all);
    return !voice ? h('div.note.warn', {}, BOOT.os === 'linux' ? 'В системе нет голоса, слышны только сигналы. Поставьте speech-dispatcher и espeak-ng.' : 'В системе нет голоса, слышны только сигналы. Добавьте его в параметрах Windows: Время и язык → Речь.')
      : en && !Lang.en ? h('div.note', {}, 'Русского голоса в системе нет, поэтому подсказки звучат по-английски.') : null;
  };
  function render() {
    const r = radioSet();
    fill(front, h('div.row.between', {}, state, h('button', { 'aria-pressed': String(r.on), onclick: () => save({ on: !r.on }) }, r.on ? 'Выключить' : 'Включить')),
      h('div.r-dial', {}, h('button.icon', { 'aria-label': 'Ниже на 12,5 кГц', onclick: () => tune(radioMhz(radioSet()) - STEP) }, '−'), freq, h('span.dim', {}, 'МГц'), h('button.icon', { 'aria-label': 'Выше на 12,5 кГц', onclick: () => tune(radioMhz(radioSet()) + STEP) }, '+')),
      h('div.r-memory', { role: 'group', 'aria-label': 'Каналы' }, r.memory.map((f, i) => h('button', { 'aria-pressed': String(i === r.channel), onclick: () => save({ channel: i }) }, h('span', {}, ['К1', 'К2', 'К3', 'К4', 'К5', 'К6'][i]), h('b.num', {}, f.toFixed(4))))),
      h('div.bar', {}, meter), talk, h('p.dim', {}, 'Передавать может только один: во время приёма передача недоступна. Для связи нужна одинаковая частота.'),
      tick('Слушать все каналы', 'scan', `В течение ${ANSWER} секунд после вызова ответ идёт на канале вызова`));
    fill(body, h('div.card', {}, h('h2', {}, 'Кнопка передачи'), h('p.dim', {}, 'Работает и во время игры. Можно назначить клавишу, кнопку мыши или кнопку руля.'),
        h('div.row', {}, h('b.grow', {}, learning ? 'Нажмите кнопку…' : r.keyName || 'Не назначена'), h('button', { onclick: act(async () => { learning = !learning; render(); await rpc('ui.learn', { on: learning }); }) }, learning ? 'Отмена' : 'Назначить'), r.key && !learning && h('button', { onclick: () => save({ key: '', keyName: '' }) }, 'Убрать'))),
      h('div.card', {}, h('h2', {}, 'Звук'), h('label.field', {}, 'Микрофон', h('select', { onchange: e => save({ mic: e.target.value }) }, h('option', { value: '' }, BOOT.os === 'linux' ? 'Как в системе' : 'Как в Windows'), mics.map(m => h('option', { value: m.deviceId, selected: m.deviceId === r.mic }, m.label || 'Микрофон')))),
        Radio.error && h('div.note.warn', {}, Radio.error), range('Громкость', 'volume'), range('Помехи', 'noise'), !S.link.remote && range('Шум машины', 'cabin'), !S.link.remote && r.on && h('p.dim', {}, r.cabin <= 0 ? 'Шум машины выключен.' : S.gameSound ? 'За голосом слышен настоящий звук игры.' : 'Звук игры не найден, шум мотора и ветра создаёт программа.'),
        tick('Шумоподавление', 'squelch', 'Если выключить, в паузах слышен шум эфира'), tick('Ослабление сигнала с расстоянием', 'distance', 'Расстояние до ближайшей метки «Питы» на карте: до 800 м связь чистая, к 6 км прерывается'), tick('Сигнал в конце передачи', 'roger', 'Сообщает собеседнику, что передача закончена'), h('div.row', {}, check, h('span.dim', {}, 'Удерживайте кнопку и говорите. Затем прозвучит запись, обработанная как в рации.'))),
      !S.link.remote && h('div.card', {}, h('h2', {}, 'Подсказки пилоту'), tick('Сигналы старта', 'prompts', 'Приготовиться, пять огней и старт'), tick('Голос компьютера', 'voice', 'Системный синтезатор речи, для проверки без инженера'), r.voice && h('p.dim', {}, 'Метры до места на решётке, круги, предупреждения и сообщения инженера.'), r.voice && noVoice()),
      !Radio.here && h('div.note', {}, 'Рация работает в главном окне программы. Здесь доступны только настройки.'));
    paint();
  }
  function paint() {
    const s = Radio.here ? Radio.state : radioSet().on ? 'idle' : 'off'; front.dataset.state = s; setText(state, RadioNames[s]);
    if (document.activeElement !== freq) freq.value = Radio.live.toFixed(4);
    front.querySelectorAll('.r-memory button').forEach((b, i) => b.classList.toggle('live', s !== 'off' && sameMhz(radioSet().memory[i], Radio.live)));
    talk.disabled = check.disabled = s === 'off' || !Radio.here; meter.style.transform = `scaleX(${s === 'tx' || s === 'rx' ? clamp(Radio.level, 0, 1) : 0})`;
  }
  const devices = async () => { if (!navigator.mediaDevices) return; mics = (await navigator.mediaDevices.enumerateDevices()).filter(d => d.kind === 'audioinput' && d.deviceId !== 'default' && d.deviceId !== 'communications' && d.deviceId); render(); };
  let state0 = '', had = !!Radio.stream; const changed = () => { if (state0 !== Radio.state + Radio.error) { state0 = Radio.state + Radio.error; if (had !== !!Radio.stream) { had = !!Radio.stream; devices(); } } paint(); };
  const voices = () => render(); if (window.speechSynthesis) speechSynthesis.addEventListener('voiceschanged', voices);
  Radio.views.add(changed); const timer = setInterval(paint, 50); render(); devices().catch(() => {});
  return { el: h('div.page', {}, h('div.radio', {}, front, body)), live() {}, refresh() { if (!body.contains(document.activeElement) && !front.contains(document.activeElement)) render(); }, destroy() { clearInterval(timer); if (window.speechSynthesis) speechSynthesis.removeEventListener('voiceschanged', voices); Radio.views.delete(changed); Radio.onlearn = null; if (learning) rpc('ui.learn', { on: false }).catch(() => {}); } };
}
