// Pitch detection (the Chain screen's test panel): note names, chord naming, and the drawings (keyboard, fretboard, note timeline) for what the
// pitch detector (pedal/lib/pitch) found. The detector runs in the render tool; this only shows its frames:
// [seconds, level dB, held main index, [[midi, strength], ...] found, [[midi, strength], ...] held].

export const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
export const noteName = (midi) => { const m = Math.round(midi); return NAMES[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1); };
export const noteHz = (midi) => 440 * 2 ** ((midi - 69) / 12);

// Open strings, lowest first (MIDI)
export const INSTRUMENTS = {
  guitar: { name: 'Guitar', strings: [40, 45, 50, 55, 59, 64] },  // E2 A2 D3 G3 B3 E4
  bass5: { name: '5-string bass', strings: [23, 28, 33, 38, 43] },  // B0 E1 A1 D2 G2
};
export const FRETS = 24;

const COLORS = { held: '#2fc4b2', main: '#f0b04a', raw: 'rgba(79,140,255,.45)', text: '#dde3ea', dim: '#8c96a1', line: '#343a42' };

// ---- Chords ----

// Chord naming is tonal's Chord.detect (github.com/tonaljs/tonal, MIT; vendor/tonal/tonal.min.js, loaded
// by index.html as the global Tonal). This file only decides which notes to give it.
const INTERVALS = ['unison', 'minor 2nd', 'major 2nd', 'minor 3rd', 'major 3rd', '4th', 'tritone', '5th', 'minor 6th',
  'major 6th', 'minor 7th', 'major 7th'];

// tonal writes a major triad as "CM"; show it as "C"
const pretty = (symbol) => symbol.replace(/^([A-G][#b]*)M(?=$|\/)/, '$1');

// The chord the notes make: {name, detail}. notes: [[midi, strength], ...]. Notes go to tonal lowest first,
// so the lowest is the bass (a chord whose root isn't the bass comes back as a slash chord, C/E), and a
// chord may leave out its 5th. If tonal names nothing, it tries again without the weakest note, then two
// (a stray harmonic or a string still ringing), and says what it left out. Only tonal's first
// (best) reading is shown: its others are mostly the same notes respelled as augmented chords
export function chordName(notes) {
  if (!notes.length) return { name: '', detail: '' };
  const all = notes.map(([m, s]) => [Math.round(m), s ?? 1]).sort((a, b) => a[0] - b[0]);
  const detail = all.map(([m]) => noteName(m)).join(' ');
  const pcs = [...new Set(all.map(([m]) => ((m % 12) + 12) % 12))];
  const Chord = globalThis.Tonal?.Chord;
  if (Chord && pcs.length >= 3) {
    const byStrength = [...all].sort((a, b) => a[1] - b[1]);
    for (let drop = 0; drop <= Math.min(2, all.length - 2); drop++) {
      const left = byStrength.slice(drop).sort((a, b) => a[0] - b[0]);
      if (new Set(left.map(([m]) => ((m % 12) + 12) % 12)).size < 3) break;
      const found = Chord.detect(left.map(([m]) => noteName(m)), { assumePerfectFifth: true }).map(pretty);
      if (found.length) {
        const out = byStrength.slice(0, drop).map(([m]) => noteName(m));
        return {
          name: found[0],
          detail: detail + (out.length ? ` (leaving out ${out.join(', ')})` : ''),
        };
      }
    }
  }
  if (pcs.length === 1) return { name: NAMES[pcs[0]], detail };
  if (pcs.length === 2) {
    const bass = ((all[0][0] % 12) + 12) % 12, other = pcs.find((p) => p !== bass);
    const iv = (other - bass + 12) % 12;
    if (iv === 7) return { name: NAMES[bass] + '5', detail: `power chord · ${detail}` };
    return { name: `${NAMES[bass]} + ${NAMES[other]}`, detail: `${INTERVALS[Math.min(iv, 12 - iv)]} apart · ${detail}` };
  }
  return { name: pcs.map((p) => NAMES[p]).join(' '), detail };
}

// ---- Tuner ----

// A strip from -50 to +50 cents with a needle at `cents` (null: no note). Green within 5 cents
export function drawTuner(canvas, cents) {
  const { ctx, w, h } = fit(canvas);
  ctx.clearRect(0, 0, w, h);
  const pad = 24, mid = w / 2, xOf = (c) => mid + (c / 50) * (mid - pad), base = h - 18;
  ctx.fillStyle = 'rgba(47,196,178,.18)';
  ctx.fillRect(xOf(-5), 4, xOf(5) - xOf(-5), base - 4);
  ctx.font = '10px system-ui';
  ctx.textAlign = 'center';
  for (let c = -50; c <= 50; c += 5) {
    const major = c % 10 === 0;
    ctx.strokeStyle = c === 0 ? COLORS.text : major ? '#6b7480' : COLORS.line;
    ctx.lineWidth = c === 0 ? 2 : 1;
    ctx.beginPath();
    ctx.moveTo(xOf(c), base - (c === 0 ? base - 4 : major ? 14 : 8));
    ctx.lineTo(xOf(c), base);
    ctx.stroke();
    if (major) {
      ctx.fillStyle = COLORS.dim;
      ctx.fillText(c > 0 ? '+' + c : c, xOf(c), h - 4);
    }
  }
  ctx.fillStyle = COLORS.dim;
  ctx.font = '600 14px system-ui';
  ctx.fillText('♭', pad / 2, base / 2 + 5);
  ctx.fillText('♯', w - pad / 2, base / 2 + 5);
  if (cents == null) return;
  const c = Math.max(-50, Math.min(50, cents)), a = Math.abs(cents);
  const color = a <= 5 ? COLORS.held : a <= 15 ? COLORS.main : '#e0605a';
  ctx.strokeStyle = color;
  ctx.lineWidth = 4;
  ctx.lineCap = 'round';
  ctx.beginPath();
  ctx.moveTo(xOf(c), 6);
  ctx.lineTo(xOf(c), base);
  ctx.stroke();
  ctx.lineCap = 'butt';
}

// ---- Frames ----

// The frame showing at time t (seconds): the last one at or before it
export function frameAt(frames, t) {
  let lo = 0, hi = frames.length - 1;
  if (hi < 0 || t < frames[0][0]) return null;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (frames[mid][0] <= t) lo = mid;
    else hi = mid - 1;
  }
  return frames[lo];
}

// ---- Drawing ----

function fit(canvas) {
  const dpr = window.devicePixelRatio || 1;
  const w = canvas.clientWidth, h = canvas.clientHeight;
  if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
    canvas.width = Math.round(w * dpr);
    canvas.height = Math.round(h * dpr);
  }
  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  return { ctx, w, h };
}

const isBlack = (m) => [1, 3, 6, 8, 10].includes(((m % 12) + 12) % 12);

// Piano keys from low to high (widened to whole white keys); held notes lit, the main one in amber
export function drawKeyboard(canvas, low, high, held, main) {
  const { ctx, w, h } = fit(canvas);
  if (isBlack(low)) low--;
  if (isBlack(high)) high++;
  const whites = [];
  for (let m = low; m <= high; m++) if (!isBlack(m)) whites.push(m);
  const kw = w / whites.length;
  const lit = new Map(held.map((n, i) => [Math.round(n[0]), i === main ? COLORS.main : COLORS.held]));
  const xOf = new Map();
  whites.forEach((m, i) => {
    const x = i * kw;
    xOf.set(m, x);
    ctx.fillStyle = lit.get(m) ?? '#e9edf1';
    ctx.fillRect(x + 0.5, 0, kw - 1, h);
    if (m % 12 === 0 || lit.has(m)) {
      ctx.fillStyle = lit.has(m) ? '#101316' : '#7a838d';
      ctx.font = `${Math.min(11, kw * 0.55)}px system-ui`;
      ctx.textAlign = 'center';
      ctx.fillText(lit.has(m) ? noteName(m) : 'C' + (m / 12 - 1), x + kw / 2, h - 5);
    }
  });
  for (let m = low; m <= high; m++) {
    if (!isBlack(m) || !xOf.has(m - 1)) continue;
    const x = xOf.get(m - 1) + kw * 0.68;
    ctx.fillStyle = lit.get(m) ?? '#1b1f24';
    ctx.fillRect(x, 0, kw * 0.64, h * 0.6);
    if (lit.has(m)) {
      ctx.fillStyle = '#101316';
      ctx.font = `${Math.min(9, kw * 0.45)}px system-ui`;
      ctx.textAlign = 'center';
      ctx.fillText(NAMES[m % 12], x + kw * 0.32, h * 0.6 - 4);
    }
  }
}

// Strings and frets (highest string at the top, as in tab); every place each held note can be played is
// marked, the main note in amber
export function drawFretboard(canvas, instrument, held, main) {
  const { ctx, w, h } = fit(canvas);
  const strings = instrument.strings;
  const left = 34, right = 8, top = 14, bottom = 18;
  const fw = (w - left - right) / (FRETS + 1);  // Column 0 is the open string
  const sh = (h - top - bottom) / (strings.length - 1);
  const yOf = (s) => top + (strings.length - 1 - s) * sh;
  const xOf = (fret) => left + (fret + 0.5) * fw;
  // Inlays
  ctx.fillStyle = '#2a3037';
  for (const f of [3, 5, 7, 9, 12, 15, 17, 19, 21, 24]) {
    const double = f === 12 || f === 24;
    for (const dy of double ? [-0.25, 0.25] : [0]) {
      ctx.beginPath();
      ctx.arc(xOf(f), top + (h - top - bottom) * (0.5 + dy), Math.min(fw, sh) * 0.18, 0, 2 * Math.PI);
      ctx.fill();
    }
  }
  // Frets, the nut, fret numbers
  ctx.strokeStyle = '#4a525c';
  ctx.fillStyle = COLORS.dim;
  ctx.font = '10px system-ui';
  ctx.textAlign = 'center';
  for (let f = 0; f <= FRETS; f++) {
    const x = left + (f + 1) * fw;
    ctx.lineWidth = f === 0 ? 4 : 1;
    ctx.beginPath();
    ctx.moveTo(x, top);
    ctx.lineTo(x, h - bottom);
    ctx.stroke();
    if ([3, 5, 7, 9, 12, 15, 17, 19, 21, 24].includes(f)) ctx.fillText(f, xOf(f), h - 4);
  }
  // Strings, with their names
  strings.forEach((open, s) => {
    ctx.strokeStyle = '#8c96a1';
    ctx.lineWidth = 0.8 + (strings.length - 1 - s) * 0.3;  // Low strings thicker
    ctx.beginPath();
    ctx.moveTo(left, yOf(s));
    ctx.lineTo(w - right, yOf(s));
    ctx.stroke();
    ctx.fillStyle = COLORS.dim;
    ctx.textAlign = 'right';
    ctx.fillText(noteName(open), left - 6, yOf(s) + 3);
  });
  // Where each held note can be played
  ctx.textAlign = 'center';
  held.forEach((n, i) => {
    const m = Math.round(n[0]);
    strings.forEach((open, s) => {
      const fret = m - open;
      if (fret < 0 || fret > FRETS) return;
      const r = Math.min(fw * 0.42, sh * 0.42, 11);
      ctx.fillStyle = i === main ? COLORS.main : COLORS.held;
      ctx.beginPath();
      ctx.arc(xOf(fret), yOf(s), r, 0, 2 * Math.PI);
      ctx.fill();
      ctx.fillStyle = '#101316';
      ctx.font = `600 ${Math.round(r * 0.9)}px system-ui`;
      ctx.fillText(NAMES[((m % 12) + 12) % 12], xOf(fret), yOf(s) + r * 0.33);
    });
  });
}

// The whole clip: time across, notes up the side. Faint blue: what each frame found; teal bars: the held
// notes (amber where it's the main one). Drawn once into an offscreen canvas; drawRoll adds the playhead
export function renderRoll(canvas, data, low, high) {
  const { ctx, w, h } = fit(canvas);
  const off = document.createElement('canvas');
  off.width = canvas.width;
  off.height = canvas.height;
  const o = off.getContext('2d');
  o.setTransform(canvas.width / w, 0, 0, canvas.height / h, 0, 0);
  const left = 34;
  const frames = data.frames;
  const dur = data.duration || (frames.length ? frames[frames.length - 1][0] + data.hop : 1);
  const xOf = (t) => left + (t / dur) * (w - left);
  const rows = high - low + 1;
  const rh = h / rows;
  const yOf = (m) => h - (m - low + 1) * rh;
  // Note rows: black keys darker, a line and a label at each C
  for (let m = low; m <= high; m++) {
    if (isBlack(m)) {
      o.fillStyle = '#14181c';
      o.fillRect(left, yOf(m), w - left, rh);
    }
    if (m % 12 === 0) {
      o.strokeStyle = COLORS.line;
      o.beginPath();
      o.moveTo(left, yOf(m) + rh);
      o.lineTo(w, yOf(m) + rh);
      o.stroke();
      o.fillStyle = COLORS.dim;
      o.font = '10px system-ui';
      o.textAlign = 'right';
      o.fillText(noteName(m), left - 4, yOf(m) + rh);
    }
  }
  const step = data.hop;
  for (const [t, , main, raw, held] of frames) {
    const x = xOf(t), x2 = xOf(t + step) + 0.5;
    o.fillStyle = COLORS.raw;
    for (const [m] of raw) o.fillRect(x, yOf(m) + rh * 0.3, x2 - x, rh * 0.4);
    held.forEach(([m], i) => {
      o.fillStyle = i === main ? COLORS.main : COLORS.held;
      o.fillRect(x, yOf(Math.round(m)) + 1, x2 - x, Math.max(1, rh - 2));
    });
  }
  ctx.drawImage(off, 0, 0, w, h);
  return { image: off, dur, left };
}

export function drawRoll(canvas, roll, t) {
  const { ctx, w, h } = fit(canvas);
  if (!roll) return;
  ctx.drawImage(roll.image, 0, 0, w, h);
  if (t == null) return;
  const x = roll.left + (t / roll.dur) * (w - roll.left);
  ctx.strokeStyle = '#fff';
  ctx.lineWidth = 1.5;
  ctx.beginPath();
  ctx.moveTo(x, 0);
  ctx.lineTo(x, h);
  ctx.stroke();
}
