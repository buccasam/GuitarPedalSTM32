// The Triggers screen's drawings: the input level over time with both envelopes and their trigger levels (drag one
// to move it), and each envelope's attack/hold/release shape.
//
// Level data comes from the sound playing in Samples Mode (a point per 2 ms, from the render tool's trace) or from the pedal's
// `@env` watch line (the loudest level per 50 ms). Both use the firmware's own detector (lib/mod/Envelope).
// Each point also says whether each envelope's trigger is on: drawn as a square wave over its envelope, so you
// can see what fires it and, with the hold lasting while the trigger is on, how long it holds.

// Env 1 in yellows, env 2 in reds, env 3 greens, env 4 magentas: trigger line, envelope outline, envelope fill
export const ENV_COLORS = [
  { line: '#f0d24a', fill: 'rgba(240, 210, 74, 0.16)', name: 'env1' },
  { line: '#ff5a5a', fill: 'rgba(255, 90, 90, 0.16)', name: 'env2' },
  { line: '#5ad17a', fill: 'rgba(90, 209, 122, 0.16)', name: 'env3' },
  { line: '#d77cff', fill: 'rgba(215, 124, 255, 0.16)', name: 'env4' },
];
const DB_MIN = -80, DB_MAX = 0;

// The firmware's curves (lib/mod/Envelope.cpp Shape): 0 linear, 1 fast, 2 slow, 3 s-curve
// (and for the hold only, FOLLOW_TRIGGER: 1 for as long as the trigger is on)
export const FOLLOW_TRIGGER = 4;
export function shape(curve, t) {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  const k = 5, norm = 1 / (1 - Math.exp(-k));
  if (curve === 1) return (1 - Math.exp(-k * t)) * norm;
  if (curve === 2) return 1 - (1 - Math.exp(-k * (1 - t))) * norm;
  if (curve === 3) return t * t * (3 - 2 * t);
  return t;
}

function fitCanvas(canvas) {
  const dpr = window.devicePixelRatio || 1;
  const w = canvas.clientWidth, hgt = canvas.clientHeight;
  if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(hgt * dpr)) {
    canvas.width = Math.round(w * dpr);
    canvas.height = Math.round(hgt * dpr);
  }
  const g = canvas.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  return { g, w, h: hgt };
}

export class EnvScope {
  // layers(): [{level, rearm, active, off}] in dB, one per envelope (off: why it's switched off, drawn faded, or
  // ''); onLevel(n, dB) when a line is dragged
  constructor(canvas, { layers, onLevel }) {
    this.canvas = canvas;
    this.layers = layers;
    this.onLevel = onLevel;
    this.points = [];  // {t (ms, performance.now), lvl (dB), env: [env1, env2] (0..1), on: [trigger on?] or null}
    this.span = 4000;  // ms shown
    this.frozen = false;
    this.shown = [true, true];  // Which envelopes are drawn
    this.dragging = -1;
    canvas.addEventListener('pointerdown', (e) => this.down(e));
    canvas.addEventListener('pointermove', (e) => this.move(e));
    canvas.addEventListener('pointerup', () => { this.dragging = -1; });
    canvas.addEventListener('pointercancel', () => { this.dragging = -1; });
  }

  // Points spread evenly over [end - duration, end]
  pushTrace(end, duration, lvls, envs, ons = []) {  // envs: [env1 values, ...]; ons: [env1 on (0/1) per point, ...]
    if (this.frozen) return;
    const n = lvls.length;
    for (let i = 0; i < n; i++) {
      this.points.push({ t: end - duration + (duration * (i + 1)) / n, lvl: lvls[i], env: envs.map((e) => e[i] ?? 0),
        on: ons.length ? ons.map((o) => Boolean(o[i])) : null });
    }
    this.trim();
  }

  push(t, lvl, env, on = null) {  // env: [env1, env2]; on: [trigger on?]
    if (this.frozen) return;
    this.points.push({ t, lvl, env, on });
    this.trim();
  }

  trim() {
    const cut = performance.now() - this.span - 1000;
    let i = 0;
    while (i < this.points.length && this.points[i].t < cut) i++;
    if (i) this.points.splice(0, i);
  }

  // The loudest level in the last ms milliseconds, and the latest point
  stats(ms = 3000) {
    const now = this.frozen ? (this.points.at(-1)?.t ?? 0) : performance.now();
    let peak = -Infinity;
    for (const p of this.points) if (p.t >= now - ms && p.t <= now) peak = Math.max(peak, p.lvl);
    const last = [...this.points].reverse().find((p) => p.t <= now) ?? null;
    return { peak, last };
  }

  y(db, h) { return 8 + (1 - (db - DB_MIN) / (DB_MAX - DB_MIN)) * (h - 16); }
  db(y, h) { return DB_MIN + (1 - (y - 8) / (h - 16)) * (DB_MAX - DB_MIN); }

  lineAt(e) {
    const b = this.canvas.getBoundingClientRect();
    const y = e.clientY - b.top;
    let best = -1, dist = 7;
    this.layers().forEach((l, i) => {
      if (!l.active || this.shown[i] === false) return;
      const d = Math.abs(this.y(l.level, b.height) - y);
      if (d < dist) { dist = d; best = i; }
    });
    return best;
  }

  down(e) {
    this.dragging = this.lineAt(e);
    if (this.dragging < 0) return;
    try { this.canvas.setPointerCapture(e.pointerId); } catch { /* synthetic */ }
    this.move(e);
  }

  move(e) {
    const b = this.canvas.getBoundingClientRect();
    if (this.dragging < 0) {
      this.canvas.style.cursor = this.lineAt(e) >= 0 ? 'ns-resize' : '';
      return;
    }
    const db = Math.round(Math.min(DB_MAX, Math.max(DB_MIN, this.db(e.clientY - b.top, b.height))) * 2) / 2;
    this.onLevel(this.dragging, db);
  }

  draw() {
    const { g, w, h } = fitCanvas(this.canvas);
    const left = 40, right = w - 34;
    g.clearRect(0, 0, w, h);
    g.font = '11px system-ui, sans-serif';

    // Grid: dB on the left, envelope 0..1 on the right
    g.strokeStyle = '#2a3037';
    g.fillStyle = '#8c96a1';
    g.lineWidth = 1;
    for (let db = DB_MIN; db <= DB_MAX; db += 10) {
      const y = Math.round(this.y(db, h)) + 0.5;
      g.beginPath(); g.moveTo(left, y); g.lineTo(right, y); g.stroke();
      g.textAlign = 'right';
      g.fillText(`${db}`, left - 6, y + 4);
    }
    g.textAlign = 'left';
    for (const v of [0, 0.5, 1]) g.fillText(v.toString(), right + 6, this.y(DB_MIN + v * (DB_MAX - DB_MIN), h) + 4);
    g.save();
    g.translate(10, h / 2); g.rotate(-Math.PI / 2); g.textAlign = 'center'; g.fillText('dBFS (RMS)', 0, 0);
    g.restore();

    const now = this.frozen ? (this.points.at(-1)?.t ?? performance.now()) : performance.now();
    const x = (t) => right - ((now - t) / this.span) * (right - left);
    const visible = this.points.filter((p) => p.t <= now && p.t >= now - this.span);

    // Envelope outputs: filled areas, 0..1 over the full height
    if (visible.length) {
      const ey = (v) => this.y(DB_MIN + v * (DB_MAX - DB_MIN), h);
      ENV_COLORS.forEach((c, e) => {
        if (this.shown[e] === false || visible[0].env[e] === undefined) return;  // Hidden, or the chain has fewer
        g.beginPath();
        g.moveTo(x(visible[0].t), ey(0));
        for (const p of visible) g.lineTo(x(p.t), ey(p.env[e]));
        g.lineTo(x(visible.at(-1).t), ey(0));
        g.closePath();
        g.fillStyle = c.fill;
        g.fill();
        g.strokeStyle = c.line;
        g.lineWidth = 1.2;
        g.beginPath();
        visible.forEach((p, i) => g[i ? 'lineTo' : 'moveTo'](x(p.t), ey(p.env[e])));
        g.stroke();
        // Its trigger: a dashed square wave, high while on, over the envelope it fires
        if (!visible.some((p) => p.on?.[e] !== undefined)) return;
        g.strokeStyle = c.line;
        g.lineWidth = 2;
        g.setLineDash([5, 3]);
        g.beginPath();
        let prev = null;
        for (const p of visible) {
          const y = ey(p.on?.[e] ? 1 : 0) + (p.on?.[e] ? 1 : -1) * (2 + 3 * e);  // Inset, apart from the others
          if (prev === null) g.moveTo(x(p.t), y);
          else if (y !== prev) { g.lineTo(x(p.t), prev); g.lineTo(x(p.t), y); }
          prev = y;
        }
        if (prev !== null) g.lineTo(x(visible.at(-1).t), prev);
        g.stroke();
        g.setLineDash([]);
      });

      // Input level
      g.strokeStyle = '#4f8cff';
      g.lineWidth = 1.5;
      g.beginPath();
      visible.forEach((p, i) => g[i ? 'lineTo' : 'moveTo'](x(p.t), this.y(Math.max(DB_MIN, p.lvl), h)));
      g.stroke();
    }

    // Layers: trigger level (solid, drag it) and re-arm level (dashed)
    this.layers().forEach((l, i) => {
      if (!l.active || this.shown[i] === false) return;
      g.strokeStyle = ENV_COLORS[i].line;
      g.fillStyle = ENV_COLORS[i].line;
      g.lineWidth = this.dragging === i ? 2.5 : 1.5;
      const y = this.y(l.level, h);
      const fade = l.off ? 0.45 : 1;
      g.globalAlpha = fade;
      g.setLineDash([]);
      g.beginPath(); g.moveTo(left, y); g.lineTo(right, y); g.stroke();
      g.lineWidth = 1;
      g.setLineDash([4, 4]);
      g.globalAlpha = 0.5 * fade;
      const yr = this.y(Math.max(DB_MIN, l.level - l.rearm), h);
      g.beginPath(); g.moveTo(left, yr); g.lineTo(right, yr); g.stroke();
      g.globalAlpha = l.off ? 0.8 : 1;
      g.setLineDash([]);
      g.textAlign = 'left';
      g.fillText(`env${i + 1} trigger ${l.level.toFixed(1)} dB${l.off ? ` · ${l.off}` : ''}`, left + 6 + i * 260, y - 4);
      g.globalAlpha = 1;
    });

    if (!visible.length) {
      g.fillStyle = '#8c96a1';
      g.textAlign = 'center';
      g.fillText('No input yet: press ▶ (top right, Samples Mode), or connect the pedal and play', (left + right) / 2, h / 4);  // Above the trigger lines' usual place
    }
  }
}

// One layer's shape: attack from 0 to peak, hold moving to holdEnd, release from there to 0, over its own time
export function drawCurve(canvas, l, color, active) {
  const { g, w, h } = fitCanvas(canvas);
  g.clearRect(0, 0, w, h);
  // Follow trigger: at 1 for as long as the trigger is on, drawn dashed at a set width as it has no time of its own
  const follow = l.hCurve === FOLLOW_TRIGGER;
  if (follow) l = { ...l, peak: 1, holdEnd: 1, hold: l.attack + l.release };
  const total = l.attack + l.hold + l.release;
  const pad = 4, top = 6, bottom = h - 14;
  const x = (ms) => pad + (ms / total) * (w - 2 * pad);
  const y = (v) => bottom - v * (bottom - top);
  g.strokeStyle = '#2a3037';
  g.beginPath(); g.moveTo(pad, y(0)); g.lineTo(w - pad, y(0)); g.moveTo(pad, y(1)); g.lineTo(w - pad, y(1)); g.stroke();
  g.strokeStyle = color;
  g.globalAlpha = active ? 1 : 0.4;
  g.lineWidth = 2;
  g.beginPath();
  const steps = 60;
  for (let i = 0; i <= steps; i++) g[i ? 'lineTo' : 'moveTo'](x((l.attack * i) / steps), y(l.peak * shape(l.aCurve, i / steps)));
  if (follow) {
    g.stroke();
    g.setLineDash([5, 4]);
    g.beginPath(); g.moveTo(x(l.attack), y(1)); g.lineTo(x(l.attack + l.hold), y(1)); g.stroke();
    g.setLineDash([]);
    g.beginPath(); g.moveTo(x(l.attack + l.hold), y(1));
  } else for (let i = 1; i <= steps; i++) g.lineTo(x(l.attack + (l.hold * i) / steps), y(l.peak + (l.holdEnd - l.peak) * shape(l.hCurve ?? 0, i / steps)));
  for (let i = 1; i <= steps; i++) g.lineTo(x(l.attack + l.hold + (l.release * i) / steps), y(l.holdEnd * (1 - shape(l.rCurve, i / steps))));
  g.stroke();
  g.globalAlpha = 1;
  g.fillStyle = '#8c96a1';
  g.font = '10px system-ui, sans-serif';
  const ms = (v) => (v >= 1000 ? `${(v / 1000).toFixed(2)} s` : `${Math.round(v)} ms`);
  g.textAlign = 'left';
  g.fillText(`A ${ms(l.attack)}`, pad, h - 2);
  g.textAlign = 'center';
  g.fillText(follow ? 'H while triggered' : `H ${ms(l.hold)}`, w / 2, h - 2);
  g.textAlign = 'right';
  g.fillText(`R ${ms(l.release)}`, w - pad, h - 2);
}
