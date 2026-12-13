// Before/after listening and plots for a render.
//
// Both versions play in sync through their own gain, so switching between them is instant and keeps the
// position: the easiest way to hear what a change does.

export class ABPlayer extends EventTarget {
  constructor() {
    super();
    this.ctx = null;
    this.buffers = null;  // {dry, wet} AudioBuffers
    this.which = 'wet';
    this.playing = false;
    this.loop = true;
    this.volume = 0.7;
    this.offset = 0;      // Seconds into the buffers when stopped
  }

  async load(dryUrl, wetUrl) {
    this.stop();
    this.ctx ??= new AudioContext();
    const get = async (url) => this.ctx.decodeAudioData(await (await fetch(url)).arrayBuffer());
    const [dry, wet] = await Promise.all([get(dryUrl), get(wetUrl)]);
    this.buffers = { dry, wet };
    this.offset = 0;
    return this.buffers;
  }

  get duration() { return this.buffers ? this.buffers.wet.duration : 0; }

  get position() {
    if (!this.playing) return this.offset;
    const t = this.ctx.currentTime - this.startedAt;
    return this.loop ? t % this.duration : Math.min(t, this.duration);
  }

  play(from = this.offset) {
    if (!this.buffers) return;
    this.stop(false);
    this.ctx ??= new AudioContext();  // Closed by release(); the decoded buffers work in a new one
    this.ctx.resume();
    this.master = this.ctx.createGain();
    this.master.gain.value = this.volume;
    this.master.connect(this.ctx.destination);
    this.gains = {};
    this.nodes = [];
    for (const k of ['dry', 'wet']) {
      const src = this.ctx.createBufferSource();
      src.buffer = this.buffers[k];
      src.loop = this.loop;
      const g = this.ctx.createGain();
      g.gain.value = k === this.which ? 1 : 0;
      src.connect(g).connect(this.master);
      src.start(0, from);
      this.gains[k] = g;
      this.nodes.push(src);
    }
    this.nodes[1].onended = () => { if (this.playing && !this.loop) { this.stop(); this.offset = 0; } };
    this.startedAt = this.ctx.currentTime - from;
    this.playing = true;
    this.dispatchEvent(new Event('state'));
  }

  stop(notify = true) {
    if (this.playing) this.offset = this.position;
    for (const n of this.nodes ?? []) { n.onended = null; try { n.stop(); } catch { /* not started */ } }
    this.master?.disconnect();
    this.nodes = [];
    this.playing = false;
    if (notify) this.dispatchEvent(new Event('state'));
  }

  // Stops and closes the audio context, so the browser lets go of the sound card (the virtual pedal needs it
  // for itself: WASAPI exclusive mode). The next play() opens a new one.
  async release() {
    this.stop();
    const ctx = this.ctx;
    this.ctx = null;
    await ctx?.close().catch(() => {});
  }

  seek(t) {
    this.offset = Math.max(0, Math.min(t, this.duration - 0.01));
    if (this.playing) this.play(this.offset);
  }

  select(which) {
    this.which = which;
    if (!this.playing) return;
    const now = this.ctx.currentTime;
    for (const k of ['dry', 'wet']) this.gains[k].gain.setTargetAtTime(k === which ? 1 : 0, now, 0.005);
  }

  setVolume(v) {
    this.volume = v;
    if (this.master) this.master.gain.value = v;
  }
}

// ---- Measurements ----

export function levels(buf) {
  const x = buf.getChannelData(0);
  let peak = 0, sum = 0;
  for (let i = 0; i < x.length; i++) { const a = Math.abs(x[i]); if (a > peak) peak = a; sum += x[i] * x[i]; }
  const db = (v) => (v > 0 ? (20 * Math.log10(v)).toFixed(1) : '-inf');
  return { peak: db(peak), rms: db(Math.sqrt(sum / Math.max(1, x.length))) };
}

// In-place radix-2 FFT of re/im (length a power of two)
function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const ang = -2 * Math.PI / len;
    const wr = Math.cos(ang), wi = Math.sin(ang);
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const a = i + k, b = a + len / 2;
        const tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
        const nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}

// Average power spectrum in dB (Hann window, 50 % overlap, up to 400 frames)
export function spectrum(buf, size = 4096) {
  const x = buf.getChannelData(0);
  const hop = size / 2;
  const frames = Math.max(1, Math.floor((x.length - size) / hop) + 1);
  const step = Math.max(1, Math.floor(frames / 400));
  const power = new Float64Array(size / 2);
  const win = new Float32Array(size).map((_, i) => 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (size - 1)));
  let count = 0;
  for (let f = 0; f < frames; f += step) {
    const re = new Float64Array(size), im = new Float64Array(size);
    for (let i = 0; i < size; i++) re[i] = (x[f * hop + i] ?? 0) * win[i];
    fft(re, im);
    for (let k = 0; k < size / 2; k++) power[k] += re[k] * re[k] + im[k] * im[k];
    count++;
  }
  const norm = 4 / (size * size * 0.25);  // Hann coherent gain 0.5: a full-scale sine reads about 0 dB
  return { db: Array.from(power, (p) => 10 * Math.log10(p / count * norm + 1e-20)), rate: buf.sampleRate, size };
}

// ---- Plots ----

function setup(canvas) {
  const dpr = window.devicePixelRatio || 1;
  const w = canvas.clientWidth, h = canvas.clientHeight || canvas.height;
  canvas.width = w * dpr;
  canvas.height = h * dpr;
  const g = canvas.getContext('2d');
  g.scale(dpr, dpr);
  g.clearRect(0, 0, w, h);
  g.font = '11px system-ui, sans-serif';
  return { g, w, h };
}

const COLORS = { dry: 'rgba(154,163,173,0.75)', wet: 'rgba(47,196,178,0.85)', grid: '#262c33', text: '#7c8792' };

// The waveform: before (grey) and after (teal), or one sample alone (opts.single). opts.view: {t0, t1}, the
// seconds shown (zoom); opts.labels: [{on, end, text, chosen}] shaded under it; opts.sel: {a, b}, a selection
const peaks = new WeakMap();  // AudioBuffer -> its peak, for a scale that doesn't change while zooming
function peakOf(buf) {
  if (!peaks.has(buf)) { let p = 1e-6; for (const v of buf.getChannelData(0)) p = Math.max(p, Math.abs(v)); peaks.set(buf, p); }
  return peaks.get(buf);
}
export function drawWave(canvas, buffers, position = null, opts = {}) {
  const { g, w, h } = setup(canvas);
  if (!buffers) return;
  const dur = buffers.wet.duration;
  const t0 = opts.view?.t0 ?? 0, t1 = opts.view?.t1 ?? dur, span = Math.max(1e-6, t1 - t0);
  const xOf = (t) => (t - t0) / span * w;
  const top = 16, mid = top + (h - top - 14) / 2, half = (h - top - 14) / 2;
  // Labels: shaded spans, their notes along the top
  for (const [i, l] of (opts.labels ?? []).entries()) {
    const a = xOf(l.on), b = xOf(l.end);
    if (b < 0 || a > w) continue;
    g.fillStyle = l.chosen ? 'rgba(240,176,74,0.22)' : i % 2 ? 'rgba(79,140,255,0.10)' : 'rgba(79,140,255,0.17)';
    g.fillRect(a, 0, b - a, h - 14);
    g.fillStyle = l.chosen ? '#f0b04a' : '#8fb3ff';
    g.fillRect(a, 0, 1, h - 14);
    g.save(); g.beginPath(); g.rect(a, 0, Math.max(0, b - a), top); g.clip();
    g.fillText(l.text, a + 3, 11);
    g.restore();
  }
  if (opts.sel) {
    const a = xOf(Math.min(opts.sel.a, opts.sel.b)), b = xOf(Math.max(opts.sel.a, opts.sel.b));
    g.fillStyle = 'rgba(255,255,255,0.13)';
    g.fillRect(a, 0, Math.max(1, b - a), h - 14);
  }
  g.strokeStyle = COLORS.grid;
  g.beginPath(); g.moveTo(0, mid); g.lineTo(w, mid); g.stroke();
  // Time marks: a round step giving 6 to 15 of them
  const steps = [0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 30, 60, 120];
  const step = steps.find((s) => span / s <= 15) ?? 300;
  const digits = step < 0.01 ? 3 : step < 0.1 ? 2 : step < 1 ? 1 : 0;
  g.fillStyle = COLORS.text;
  for (let s = Math.ceil(t0 / step) * step; s <= t1 + 1e-9; s += step) {
    const x = xOf(s);
    g.fillRect(x, h - 14, 1, 4);
    g.fillText(`${s.toFixed(digits)}s`, x + 3, h - 3);
  }
  // Scale to the louder of the two, so quiet DI recordings fill the view
  const kinds = opts.single ? ['dry'] : ['dry', 'wet'];
  const scale = half * 0.95 / Math.max(...kinds.map((k) => peakOf(buffers[k])));
  for (const k of kinds) {
    const x = buffers[k].getChannelData(0), rate = buffers[k].sampleRate;
    const i0 = t0 * rate, per = span * rate / w;
    g.fillStyle = COLORS[k];
    g.strokeStyle = COLORS[k];
    if (per < 2) {
      // Zoomed in to the samples: a line through them
      g.lineWidth = 1.2;
      g.beginPath();
      for (let i = Math.max(0, Math.floor(i0)); i <= Math.min(x.length - 1, Math.ceil(i0 + span * rate)); i++) {
        const px = (i - i0) / per, py = mid - x[i] * scale;
        if (i === Math.max(0, Math.floor(i0))) g.moveTo(px, py); else g.lineTo(px, py);
      }
      g.stroke();
      continue;
    }
    for (let px = 0; px < w; px++) {
      let lo = 0, hi = 0;
      const a = Math.max(0, Math.floor(i0 + px * per)), end = Math.min(x.length, Math.floor(i0 + (px + 1) * per));
      for (let i = a; i < end; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; }
      if (end > a) g.fillRect(px, mid - hi * scale, 1, Math.max(1, (hi - lo) * scale));
    }
  }
  if (!opts.single) legend(g, w);
  if (position !== null && position >= t0 && position <= t1) {
    g.fillStyle = '#fff';
    g.fillRect(xOf(position), 0, 1.5, h);
  }
}

export function drawSpectrum(canvas, specs) {
  const { g, w, h } = setup(canvas);
  if (!specs) return;
  const f0 = 20, f1 = 20000, top = 0, bottom = -110;
  const fx = (f) => Math.log(f / f0) / Math.log(f1 / f0) * w;
  const dy = (db) => (top - db) / (top - bottom) * (h - 14);
  g.strokeStyle = COLORS.grid;
  g.fillStyle = COLORS.text;
  for (const f of [50, 100, 200, 500, 1000, 2000, 5000, 10000]) {
    g.beginPath(); g.moveTo(fx(f), 0); g.lineTo(fx(f), h - 14); g.stroke();
    g.fillText(f >= 1000 ? `${f / 1000}k` : `${f}`, fx(f) + 2, h - 3);
  }
  for (let db = -20; db > bottom; db -= 20) {
    g.beginPath(); g.moveTo(0, dy(db)); g.lineTo(w, dy(db)); g.stroke();
    g.fillText(`${db} dB`, 3, dy(db) - 2);
  }
  for (const k of ['dry', 'wet']) {
    const s = specs[k];
    if (!s) continue;  // One sample alone: just its own
    g.strokeStyle = COLORS[k];
    g.lineWidth = 1.5;
    g.beginPath();
    let started = false;
    for (let px = 0; px < w; px += 1) {
      // Highest bin in this pixel's frequency range, so narrow peaks stay visible
      const fa = f0 * Math.pow(f1 / f0, px / w), fb = f0 * Math.pow(f1 / f0, (px + 1) / w);
      const ka = Math.max(1, Math.floor(fa * s.size / s.rate)), kb = Math.max(ka + 1, Math.ceil(fb * s.size / s.rate));
      let v = -Infinity;
      if (kb - ka <= 1) {
        // Narrower than a bin (low frequencies): interpolate, or the curve becomes a staircase
        const k = fa * s.size / s.rate, k0 = Math.floor(k), t = k - k0;
        if (k0 + 1 < s.db.length) v = s.db[k0] * (1 - t) + s.db[k0 + 1] * t;
      } else {
        for (let k2 = ka; k2 < kb && k2 < s.db.length; k2++) v = Math.max(v, s.db[k2]);
      }
      if (!isFinite(v)) continue;
      const y = Math.min(h - 14, dy(v));
      if (started) g.lineTo(px, y); else { g.moveTo(px, y); started = true; }
    }
    g.stroke();
  }
  legend(g, w);
}

function legend(g, w) {
  g.fillStyle = COLORS.dry; g.fillRect(w - 128, 8, 10, 10);
  g.fillStyle = COLORS.text; g.fillText('before', w - 114, 17);
  g.fillStyle = COLORS.wet; g.fillRect(w - 66, 8, 10, 10);
  g.fillStyle = COLORS.text; g.fillText('after', w - 52, 17);
}

// ---- Live listening ----
//
// The helper keeps the render tool running with the chain; this asks it for the next block of audio (before
// and after) every ~43 ms and queues it a little ahead of the playhead. Changes made meanwhile ride along with
// the next request, so they're heard about LEAD seconds later.

const CHUNK = 2048;
const LEAD = 0.25;  // Seconds of audio kept queued: lower = quicker response, higher = fewer dropouts

export class LivePlayer extends EventTarget {
  constructor() {
    super();
    this.ctx = null;
    this.running = false;
    this.which = 'wet';
    this.volume = 0.7;
    this.pending = [];  // Commands for the next request
  }

  async start(chain, input, commands) {
    await this.stop();
    const r = await fetch('/api/live/start', {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ chain, input, commands }),
    });
    const info = await r.json();
    if (!r.ok || !info.ok) throw new Error(info.error || 'live render did not start');
    this.ctx ??= new AudioContext({ latencyHint: 'interactive' });
    await this.ctx.resume();
    this.rate = info.rate;
    this.chain = chain;
    this.master = this.ctx.createGain();
    this.master.gain.value = this.volume;
    this.master.connect(this.ctx.destination);
    this.gains = { dry: this.ctx.createGain(), wet: this.ctx.createGain() };
    for (const k of ['dry', 'wet']) {
      this.gains[k].gain.value = k === this.which ? 1 : 0;
      this.gains[k].connect(this.master);
    }
    this.sources = [];
    this.pending = [];
    this.next = this.ctx.currentTime + 0.08;
    this.running = true;
    this.busy = false;
    this.timer = setInterval(() => this.pump(), 20);
    this.statusTimers = new Set();
    this.dispatchEvent(new Event('state'));
  }

  async stop() {
    if (!this.running) return;
    this.running = false;
    clearInterval(this.timer);
    for (const t of this.statusTimers ?? []) clearTimeout(t);
    for (const s of this.sources) { try { s.stop(); } catch { /* done */ } }
    this.master?.disconnect();
    this.dispatchEvent(new Event('state'));
    await fetch('/api/live/stop', { method: 'POST', body: '{}' }).catch(() => {});
  }

  // As ABPlayer.release: stops, and closes the audio context so the sound card is free
  async release() {
    await this.stop();
    const ctx = this.ctx;
    this.ctx = null;
    await ctx?.close().catch(() => {});
  }

  // A command for the live engine. A newer `set` of the same parameter, or `range` of the same route, replaces
  // one still waiting.
  queue(cmd) {
    if (!this.running) return;
    const m = cmd.match(/^(set|range) (\S+) /);
    if (m) this.pending = this.pending.filter((c) => !c.startsWith(`${m[1]} ${m[2]} `));
    this.pending.push(cmd);
  }

  async pump() {
    if (!this.running || this.busy) return;
    this.busy = true;
    try {
      while (this.running && this.next - this.ctx.currentTime < LEAD) {
        const commands = this.pending;
        this.pending = [];
        const r = await fetch('/api/live/chunk', {
          method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ commands, frames: CHUNK }),
        });
        if (!r.ok) throw new Error('live render stopped');
        const errors = JSON.parse(r.headers.get('X-Live-Errors') || '[]');
        for (const e of errors) this.dispatchEvent(new CustomEvent('error', { detail: e }));
        const status = r.headers.get('X-Live-State') || '';
        const data = new Float32Array(await r.arrayBuffer());
        const n = data.length / 2;
        if (!this.running) break;
        if (this.next < this.ctx.currentTime) this.next = this.ctx.currentTime + 0.03;  // Fell behind: restart the queue
        for (const [k, offset] of [['dry', 0], ['wet', n]]) {
          const buf = this.ctx.createBuffer(1, n, this.rate);
          buf.copyToChannel(data.subarray(offset, offset + n), 0);
          const src = this.ctx.createBufferSource();
          src.buffer = buf;
          src.connect(this.gains[k]);
          src.start(this.next);
          src.onended = () => { this.sources = this.sources.filter((x) => x !== src); };
          this.sources.push(src);
        }
        this.next += n / this.rate;
        // The status is the engine at the end of this chunk: show it when that is heard, not ~LEAD early
        const latency = this.ctx.outputLatency || this.ctx.baseLatency || 0;
        const t = setTimeout(() => {
          this.statusTimers.delete(t);
          if (this.running) this.dispatchEvent(new CustomEvent('status', { detail: status }));
        }, Math.max(0, (this.next + latency - this.ctx.currentTime) * 1000));
        this.statusTimers.add(t);
      }
    } catch (e) {
      this.dispatchEvent(new CustomEvent('error', { detail: e.message }));
      this.stop();
    }
    this.busy = false;
  }

  select(which) {
    this.which = which;
    if (!this.running) return;
    for (const k of ['dry', 'wet']) this.gains[k].gain.setTargetAtTime(k === which ? 1 : 0, this.ctx.currentTime, 0.005);
  }

  setVolume(v) {
    this.volume = v;
    if (this.master) this.master.gain.value = v;
  }
}
