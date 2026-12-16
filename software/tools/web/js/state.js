// What the page knows about the pedal: the chain's parameters, their values, the routes, the sources.
//
// Filled from the pedal's own `list` and `dump` (or, with no pedal, from the helper running the same commands
// on the PC), so it always matches the firmware. With no pedal connected, `apply` runs commands on this
// model instead, so presets and renders still work offline.

// Every source the firmware knows, in its order (lib/mod/ModMatrix.h): the @src line has a value for each. A chain
// has only some of the LFOs and envelopes (`list`: "lfos 4", "envelopes 2"): PedalState.lfos(), .envs()
export const LFO_NAMES = ['lfoA', 'lfoB', 'lfoC', 'lfoD', 'lfoE', 'lfoF', 'lfoG', 'lfoH'];
export const ENV_NAMES = ['env1', 'env2', 'env3', 'env4'];
export const SOURCES = ['knob1', 'knob2', 'knob3', 'knob4', 'knob5', 'knob6', 'exp', 'fs1', 'fs2', 'tog1', 'tog2',
  ...LFO_NAMES, ...ENV_NAMES, 'beat', 'engaged'];
export const MODES = ['abs', 'offset', 'trigger', 'range', 'long', 'double'];
// Footswitch routes on a parameter: what a press does (lib/mod/ModMatrix.h)
export const PRESS_MODES = [['trigger', 'flips on each press'], ['abs', 'while held'], ['long', 'long press'], ['double', 'double tap']];
const FLIPS = ['trigger', 'long', 'double'];  // Modes that flip between the ends

// ---- Parameter curves, as in lib/params/ParamRegistry.cpp ----

export function toPos(p, v) {
  if (p.max <= p.min) return 0;
  const c = (x) => Math.min(1, Math.max(0, x));
  if (p.curve === 'log' && p.min > 0) return c(Math.log(v / p.min) / Math.log(p.max / p.min));
  return c((v - p.min) / (p.max - p.min));
}

export function fromPos(p, pos) {
  pos = Math.min(1, Math.max(0, pos));
  if (p.curve === 'log' && p.min > 0) return p.min * Math.pow(p.max / p.min, pos);
  const v = p.min + pos * (p.max - p.min);
  return p.curve === 'step' ? Math.round(v) : v;
}

// Up to 3 decimals, like the firmware's FormatValue, but fewer for big numbers
export function fmt(v) {
  const a = Math.abs(v);
  const digits = a >= 1000 ? 0 : a >= 100 ? 1 : a >= 10 ? 2 : 3;
  return String(Number(v.toFixed(digits)));
}

export function display(p, v) {
  if (p.labels) return p.labels[Math.round(v - p.min)] ?? fmt(v);
  return p.unit ? `${fmt(v)} ${p.unit}` : fmt(v);
}

// Routes with ends: a range (an LFO or envelope sweeping between lo and hi), and a pedal control setting the
// parameter between them (abs) or flipping it between them (trigger). lo and hi are in the parameter's units.
export const hasEnds = (r) => r.lo !== undefined && r.dest !== 'tempo.tap' && r.mode !== 'offset';

// A range's two ends can be driven by routes of their own, to a part of the sweep on a parameter: "lpf.freq.lo" and
// ".hi" (its ends), or ".centre" and ".width" (the same ends, as a middle and how far apart they are: 0..1 of the
// parameter's travel). {id: 'lpf.freq', part: 'lo'}; part is '' for a parameter itself
export const PARTS = ['lo', 'hi', 'centre', 'width'];
export function splitDest(dest) {
  const at = dest.lastIndexOf('.');
  const part = dest.slice(at + 1).replace(/^center$/, 'centre');
  return dest.indexOf('.') !== at && PARTS.includes(part) ? { id: dest.slice(0, at), part } : { id: dest, part: '' };
}

// The command that adds a route. A control across the whole range keeps the short form ("route knob1 x 1 abs").
export function routeCommand(r, p = null) {
  const full = p && r.mode !== 'range' && fmt(r.lo) === fmt(p.min) && fmt(r.hi) === fmt(p.max);
  if (hasEnds(r) && !full) return `route ${r.src} ${r.dest} ${r.mode} ${fmt(r.lo)} ${fmt(r.hi)}`;
  return `route ${r.src} ${r.dest} ${fmt(r.amount)} ${r.mode}`;
}

// Where an abs route from a control at v (0..1) puts its parameter, as a position, and the other way round
export function controlPos(p, r, v) {
  const a = toPos(p, r.lo), b = toPos(p, r.hi);
  return a + (b - a) * Math.min(1, Math.max(0, v));
}
export function controlFor(p, r, pos) {
  const a = toPos(p, r.lo), b = toPos(p, r.hi);
  return b === a ? 0 : Math.min(1, Math.max(0, (pos - a) / (b - a)));
}

// Splits a line into words, keeping "quoted strings" together
function words(line) {
  return [...line.matchAll(/"([^"]*)"|(\S+)/g)].map((m) => m[1] ?? m[2]);
}

export class PedalState extends EventTarget {
  constructor() {
    super();
    this.reset();
  }

  reset() {
    this.chain = '';
    this.envelope = '';      // The envelope file the chain starts with (list's "envelope" line)
    this.params = [];         // {id, module, key, name, min, max, def, unit, curve, labels, value}
    this.byId = new Map();
    this.routes = [];         // {src, dest, amount, mode, lo, hi}; lo/hi (parameter units) for range
    this.modes = { fs1: 'momentary', fs2: 'momentary' };  // Older presets' "mode fs1 latch" only
    this.longpress = 1.5;  // Seconds
    this.doubletap = 0.4;
    this.exprange = [0, 1];
    this.bpm = 120;
    this.sources = Object.fromEntries(SOURCES.map((s) => [s, s.startsWith('tog') ? 0.5 : 0]));
    this.leds = [0, 0];
    this.live = false;        // true: values come from a connected pedal
  }

  changed(what) { this.dispatchEvent(new CustomEvent('change', { detail: what })); }

  // The chain's own LFOs and input envelopes
  lfos() { return LFO_NAMES.slice(0, this.lfoCount ?? 4); }
  envs() { return ENV_NAMES.slice(0, this.envCount ?? 2); }
  hasSource(s) { return SOURCES.includes(s) && (!LFO_NAMES.includes(s) || this.lfos().includes(s)) && (!ENV_NAMES.includes(s) || this.envs().includes(s)); }

  // What a route's ends are measured in: its parameter, or for a part of a sweep something like one
  target(dest) {
    const { id, part } = splitDest(dest);
    const p = this.byId.get(id);
    if (!p || !part) return p;
    return part === 'width' ? { id: dest, name: p.name, min: 0, max: 1, def: 0.3, unit: '', curve: 'linear', labels: null } : p;
  }

  // ---- Loading ----

  // `list` output: "chain <name>" and "param <id> "<name>" <min> <max> <def> "<unit>" <curve> [labels]"
  loadList(lines) {
    this.params = [];
    this.byId = new Map();
    this.lfoCount = 4;  // Firmware from before "lfos" in list: always 4 and 2
    this.envCount = 2;
    this.pitch = '';
    for (const line of lines) {
      const w = words(line);
      if (w[0] === 'chain') this.chain = w[1];
      if (w[0] === 'envelope') this.envelope = w[1];  // The envelope file the chain starts with
      if (w[0] === 'lfos') this.lfoCount = +w[1];
      if (w[0] === 'envelopes') this.envCount = +w[1];
      if (w[0] === 'pitch') this.pitch = line.trim().slice(6);  // The pitch settings the chain declares
      if (w[0] !== 'param') continue;
      const [id, name, min, max, def, unit, curve, ...labels] = w.slice(1);
      const [module, key] = id.split('.');
      const p = { id, module, key, name, min: +min, max: +max, def: +def, unit, curve,
        labels: labels.length ? labels : null, value: +def };
      this.params.push(p);
      this.byId.set(id, p);
    }
  }

  // `dump` output: the state as commands
  loadDump(lines) {
    this.routes = [];
    for (const line of lines) this.apply(line, { notify: false });
    this.changed('all');
  }

  // ---- Commands on the model (offline, and to mirror what was sent to the pedal) ----

  // Returns null when fine, or an error message. Understands the commands presets use.
  apply(line, { notify = true } = {}) {
    const w = words(line.trim());
    if (!w.length || w[0].startsWith('#')) return null;
    let cmd = w[0].toLowerCase();
    if (cmd.includes('.') && w.length === 2) { w.unshift('set'); cmd = 'set'; }
    let what = cmd;
    switch (cmd) {
      case 'chain':
        if (this.chain && w[1] !== this.chain) return `preset is for chain '${w[1]}'`;
        return null;
      case 'bpm':
        this.bpm = +w[1];
        break;
      case 'set': {
        const p = this.byId.get(w[1]);
        if (!p) return `unknown parameter '${w[1]}'`;
        const v = this.parseValue(p, w[2]);
        if (v === null) return `bad value '${w[2]}'`;
        p.value = v;
        what = 'param:' + p.id;
        break;
      }
      case 'unroute':
        if (w[1] === 'all') this.routes = [];
        else this.routes.splice(+w[1], 1);
        what = 'routes';
        break;
      case 'route': {
        let a = w.slice(1);
        if (/^\d+$/.test(a[0]) && a.length >= 3) a = a.slice(1);  // "route <n> ..." from routes/dump
        const src = a[0];
        const { id: destId, part } = splitDest(a[1] ?? '');
        const dest = part ? `${destId}.${part}` : destId;
        if (!SOURCES.includes(src)) return `unknown source '${src}'`;
        if (!this.hasSource(src)) return `this chain has ${this.lfoCount} LFOs and ${this.envCount} envelopes: no ${src}`;
        if (a[2] === 'range') {
          const p = this.target(dest);
          if (!p) return `unknown destination '${dest}'`;
          const lo = this.parseValue(p, a[3]), hi = this.parseValue(p, a[4]);
          if (lo === null || hi === null) return 'use: route <src> <dest> range <lo> <hi>';
          const clash = this.sweepClash(dest);
          if (clash) return clash;
          this.routes.push({ src, dest, amount: 1, mode: 'range', lo, hi });
          what = 'routes';
          break;
        }
        if (part && this.byId.has(destId)) return `${part}: an end of a sweep takes: range <lo> <hi>`;
        let amount = 1;
        let mode = dest === 'tempo.tap' ? 'trigger' : src.startsWith('lfo') ? 'offset' : 'abs';
        let i = 2;
        if (a[i] !== undefined && !isNaN(+a[i])) amount = +a[i++];
        if (a[i] !== undefined) mode = a[i++];
        if (!SOURCES.includes(src)) return `unknown source '${src}'`;
        if (dest !== 'tempo.tap' && !this.byId.has(dest)) return `unknown destination '${dest}'`;
        if (mode === 'offset') {
          const clash = this.sweepClash(dest);
          if (clash) return clash;
        }
        const p = this.byId.get(dest);
        if (p && (mode === 'abs' || FLIPS.includes(mode))) {
          // Ends: as given ("route knob1 lpf.freq abs 300 3000"), else where the amount puts them
          let lo, hi;
          if (a[i] !== undefined) {
            lo = this.parseValue(p, a[i]);
            hi = this.parseValue(p, a[i + 1]);
            if (lo === null || hi === null) return `use: route <src> <dest> ${mode} <lo> <hi>`;
          } else if (FLIPS.includes(mode)) {
            [lo, hi] = [p.min, p.max];
          } else {
            lo = fromPos(p, amount >= 0 ? 0 : 1);
            hi = fromPos(p, amount >= 0 ? amount : 1 + amount);
          }
          this.routes.push({ src, dest, amount: 1, mode, lo, hi });
          what = 'routes';
          break;
        }
        this.routes.push({ src, dest, amount, mode });
        what = 'routes';
        break;
      }
      case 'range': {
        const r = this.routes[+w[1]];
        if (!r || !hasEnds(r) || w.length !== 4) return `route ${w[1]} has no ends`;
        const p = this.target(r.dest);
        const lo = this.parseValue(p, w[2]), hi = this.parseValue(p, w[3]);
        if (lo === null || hi === null) return 'use: range <n> <lo> <hi>';
        r.lo = lo;
        r.hi = hi;
        what = 'range:' + w[1];
        break;
      }
      case 'mode':
        this.modes[w[1]] = w[2];
        what = 'routes';
        break;
      case 'longpress':
      case 'doubletap':
        if (isNaN(+w[1])) return `${cmd} <seconds>`;
        this[cmd] = +w[1];
        what = 'routes';
        break;
      case 'exprange':
        this.exprange = [+w[1], +w[2]];
        what = 'routes';
        break;
      default:
        return null;  // Other commands don't change the model
    }
    if (notify) this.changed(what);
    return null;
  }

  parseValue(p, text) {
    if (p.labels) {
      const i = p.labels.indexOf(text);
      if (i >= 0) return p.min + i;
    }
    const v = parseFloat(text);
    if (isNaN(v)) return null;
    return Math.min(p.max, Math.max(p.min, p.curve === 'step' ? Math.round(v) : v));
  }

  // The whole state as commands, like the pedal's `dump`
  dump() {
    const out = [`chain ${this.chain}`, `bpm ${fmt(this.bpm)}`];
    for (const p of this.params) out.push(`set ${p.id} ${fmt(p.value)}`);
    out.push('unroute all');
    for (const r of this.routes) out.push(routeCommand(r, this.byId.get(r.dest)));
    for (const fs of ['fs1', 'fs2']) if (this.modes[fs] === 'latch') out.push(`mode ${fs} latch`);
    out.push(`longpress ${fmt(this.longpress)}`, `doubletap ${fmt(this.doubletap)}`);
    out.push(`exprange ${fmt(this.exprange[0])} ${fmt(this.exprange[1])}`);
    return out;
  }

  // ---- Questions the views ask ----

  // The abs route a source drives a parameter with, or null
  absRoute(src) {
    return this.routes.find((r) => r.src === src && r.mode === 'abs' && r.dest !== 'tempo.tap') ?? null;
  }

  // Every abs route from a source: one knob can set several parameters, each between its own ends
  absRoutes(src) {
    return this.routes.filter((r) => r.src === src && r.mode === 'abs' && this.byId.has(r.dest));
  }

  // ---- Sweeps (lib/mod/ModMatrix.cpp: ComputeOffsets, DriveEnds) ----

  // A source now, as 0..1 (LFOs swing -1..1)
  unit(src) {
    const v = this.sources[src] ?? 0;
    return Math.min(1, Math.max(0, LFO_NAMES.includes(src) ? (v + 1) / 2 : v));
  }

  // The routes on parts of the sweep on a parameter: {lo: route, width: route}
  partsOf(id) {
    const out = {};
    for (const r of this.routes) {
      const d = splitDest(r.dest);
      if (d.part && d.id === id) out[d.part] = r;
    }
    return out;
  }

  // Where a range's ends are now, as positions, with what drives them
  endsNow(r) {
    const p = this.byId.get(r.dest);
    let lo = toPos(p, r.lo), hi = toPos(p, r.hi);
    const parts = this.partsOf(r.dest);
    const at = (x) => { const t = this.target(x.dest); return toPos(t, x.lo) + (toPos(t, x.hi) - toPos(t, x.lo)) * this.unit(x.src); };
    if (parts.lo) lo = at(parts.lo);
    if (parts.hi) hi = at(parts.hi);
    if (parts.centre || parts.width) {
      const centre = parts.centre ? at(parts.centre) : (lo + hi) / 2;
      const half = parts.width ? (hi < lo ? -0.5 : 0.5) * at(parts.width) : (hi - lo) / 2;
      [lo, hi] = [centre - half, centre + half];
    }
    const c = (x) => Math.min(1, Math.max(0, x));
    return [c(lo), c(hi)];
  }

  // A parameter's value now: where its sweep has it, or its own
  valueNow(id) {
    const p = this.byId.get(id);
    const r = this.routes[this.sweepOf(id)];
    if (!p || r?.mode !== 'range') return p?.value;
    const [lo, hi] = this.endsNow(r);
    return fromPos(p, lo + (hi - lo) * this.unit(r.src));
  }

  // The pedal's controls that sweep something, as commands: what a render needs to know to sound the same
  controlLines() {
    const used = new Set(this.routes.filter((r) => r.mode === 'range').map((r) => r.src));
    return [...used].filter((s) => /^(knob|exp|tog)/.test(s)).map((s) => `source ${s} ${fmt(this.sources[s] ?? 0)}`);
  }

  // Whether LED n (1, 2) is lit, with no pedal to say so: its own value, or what it shows. now: ms, for the beat
  ledOn(n, now = performance.now()) {
    const p = this.byId.get('led.' + n);
    if (!p) return false;
    const r = this.routes[this.sweepOf(p.id)];
    if (r?.mode !== 'range' || !['beat', 'engaged'].includes(r.src)) return p.value > 0.5;
    const on = r.src === 'engaged' ? (this.byId.get('chain.on')?.value ?? 1) >= 0.5
      : (((now - (this.taps?.at(-1) ?? 0)) * this.bpm) / 60000) % 1 < 0.2;  // As the engine's `beat`: each tap is on it
    return (on ? r.hi : r.lo) > 0.5;
  }

  // The index of the offset/range route on a parameter (one per parameter, as on the pedal), or -1
  sweepOf(id) {
    return this.routes.findIndex((r) => r.dest === id && (r.mode === 'offset' || r.mode === 'range'));
  }

  sweepClash(id) {
    const i = this.sweepOf(id);
    return i < 0 ? null : `${id} is already swept by route ${i}: one LFO/range per parameter`;
  }

  routesTo(id) { return this.routes.filter((r) => r.dest === id); }
  routesFrom(src) { return this.routes.filter((r) => r.src === src); }

  modules() {
    const groups = new Map();
    for (const p of this.params) {
      if (!groups.has(p.module)) groups.set(p.module, []);
      groups.get(p.module).push(p);
    }
    return groups;
  }

  // ---- Offline: what the mod matrix would do with a switch (lib/mod/ModMatrix.cpp) ----

  // Switch source changed (footswitch 0/1, toggle 0/0.5/1). Returns the commands it caused, for the log.
  switchSource(src, value) {
    const old = this.sources[src];
    this.sources[src] = value;
    if (src.startsWith('fs') && this.modes[src] === 'latch') {
      if (value >= 0.5 && old < 0.5) this.latched = { ...this.latched, [src]: !(this.latched?.[src]) };
      value = this.latched?.[src] ? 1 : 0;
    }
    const rising = src.startsWith('fs') && value >= 0.5 && !(old >= 0.5);
    const done = [];
    // Long presses and double taps, timed like the pedal does
    const press = (this.press ??= {})[src] ??= {};
    if (rising) {
      const now = performance.now();
      if (press.armed && now - press.tapAt <= this.doubletap * 1000) {
        press.armed = false;
        this.flipAll(src, 'double', done);
      } else {
        press.armed = true;
        press.tapAt = now;
      }
      clearTimeout(press.timer);
      press.timer = setTimeout(() => {
        if (this.sources[src] < 0.5) return;
        this.flipAll(src, 'long', []);
        this.changed('all');
      }, this.longpress * 1000);
    }
    for (const r of this.routes.filter((x) => x.src === src)) {
      if (r.mode === 'trigger' && rising) {
        if (r.dest === 'tempo.tap') { this.tap(); done.push('tap'); continue; }
        this.flip(r, done);
      } else if (r.mode === 'abs' && r.dest !== 'tempo.tap') {
        const p = this.byId.get(r.dest);
        p.value = fromPos(p, controlPos(p, r, value));
        done.push(`set ${p.id} ${fmt(p.value)}`);
      }
    }
    this.changed('all');
    return done;
  }

  // A trigger, long or double route fired: to whichever end it's further from
  flip(r, done) {
    const p = this.byId.get(r.dest);
    if (!p) return;
    const pos = toPos(p, p.value);
    p.value = Math.abs(pos - toPos(p, r.hi)) <= Math.abs(pos - toPos(p, r.lo)) ? r.lo : r.hi;
    done.push(`set ${p.id} ${fmt(p.value)}`);
  }

  flipAll(src, mode, done) {
    for (const r of this.routes) if (r.src === src && r.mode === mode) this.flip(r, done);
  }

  tap() {
    const now = performance.now();
    this.taps = (this.taps ?? []).filter((t) => now - t < 2000);
    this.taps.push(now);
    if (this.taps.length >= 2) {
      const gaps = this.taps.slice(1).map((t, i) => t - this.taps[i]).slice(-4);
      this.bpm = 60000 / (gaps.reduce((a, b) => a + b) / gaps.length);
    }
  }
}
