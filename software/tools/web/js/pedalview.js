// The pedal picture: img/pedal.png (made by make_assets.py) with the moving parts drawn on top.
//
//   knobs        pointer at the position of the parameter the knob is routed to; drag to change it
//   toggles      lever left / middle / right; click the side to move it to
//   footswitches press while the mouse button is held
//   LEDs         glow when lit
//
// The view only reports what the user does (callbacks); the app decides what to send.

const SVG = 'http://www.w3.org/2000/svg';
const SWEEP = 300;  // Degrees a knob turns from minimum to maximum

function el(tag, attrs = {}, parent = null) {
  const e = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  if (parent) parent.appendChild(e);
  return e;
}

// Keeps pointer events coming to el while the button is held (a press never fails because of it)
function capture(el, e) {
  try { el.setPointerCapture(e.pointerId); } catch { /* not a live pointer */ }
}

export class PedalView {
  // callbacks: {knob(i, pos, final), knobReset(i), toggle(i, position), footswitch(i, down)}
  constructor(container, geometry, callbacks) {
    this.g = geometry;
    this.cb = callbacks;
    const svg = el('svg', { viewBox: `0 0 ${geometry.width} ${geometry.height}` });
    container.appendChild(svg);
    this.svg = svg;

    const defs = el('defs', {}, svg);
    defs.innerHTML = `
      <radialGradient id="ledGlow"><stop offset="0" stop-color="#e8f4ff"/><stop offset=".25" stop-color="#5aa9ff"/>
        <stop offset=".6" stop-color="#1f5cff" stop-opacity=".55"/><stop offset="1" stop-color="#1f3cff" stop-opacity="0"/></radialGradient>
      <linearGradient id="lever" x1="0" x2="1"><stop offset="0" stop-color="#8d939a"/><stop offset=".35" stop-color="#f4f6f8"/>
        <stop offset=".7" stop-color="#b8bec5"/><stop offset="1" stop-color="#6d737a"/></linearGradient>
      <linearGradient id="leverH" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#8d939a"/><stop offset=".35" stop-color="#f4f6f8"/>
        <stop offset=".7" stop-color="#b8bec5"/><stop offset="1" stop-color="#6d737a"/></linearGradient>
      <radialGradient id="ball" cx=".35" cy=".35"><stop offset="0" stop-color="#ffffff"/><stop offset=".5" stop-color="#c9ced4"/>
        <stop offset="1" stop-color="#6b7178"/></radialGradient>
      <radialGradient id="press"><stop offset=".55" stop-color="#000" stop-opacity=".5"/><stop offset="1" stop-color="#000" stop-opacity="0"/></radialGradient>`;

    el('image', { href: 'img/pedal.png', width: geometry.width, height: geometry.height }, svg);

    this.knobs = geometry.knobs.map((k, i) => this.makeKnob(k, i));
    this.toggles = geometry.toggles.map((t, i) => this.makeToggle(t, i));
    this.leds = geometry.leds.map((l) => this.makeLed(l));
    this.switches = geometry.footswitches.map((f, i) => this.makeFootswitch(f, i));
  }

  caption(x, y, parent) {
    const g = el('g', { class: 'caption' }, parent);
    const rect = el('rect', { rx: 5, fill: 'rgba(10,14,18,.72)', height: 18 }, g);
    const text = el('text', { x, y: y + 13, 'text-anchor': 'middle', fill: '#e9eef3', 'font-size': 12.5,
      'font-family': 'system-ui, sans-serif' }, g);
    return {
      set(str, dim = false) {
        text.textContent = str;
        text.setAttribute('fill', dim ? '#9aa4ae' : '#e9eef3');
        g.style.display = str ? '' : 'none';
        const w = Math.max(30, (text.getComputedTextLength() || str.length * 6.6) + 12);
        rect.setAttribute('x', x - w / 2);
        rect.setAttribute('y', y);
        rect.setAttribute('width', w);
      },
    };
  }

  // ---- Knobs ----
  makeKnob(k, i) {
    const g = el('g', {}, this.svg);
    const [r0, r1] = k.pointer;
    const pointer = el('line', { x1: k.x, y1: k.y - r0 - 1, x2: k.x, y2: k.y - r1 + 3, stroke: '#14171c',
      'stroke-width': 8.5, 'stroke-linecap': 'round' }, g);
    const hit = el('circle', { cx: k.x, cy: k.y + 10, r: k.r + 20, fill: 'transparent', style: 'cursor: ns-resize' }, g);
    const cap = this.caption(k.x, k.y + 76, this.svg);
    const knob = { pointer, cap, pos: 0.5, enabled: false, k };

    let startY = 0, startPos = 0;
    hit.addEventListener('pointerdown', (e) => {
      if (!knob.enabled) return;
      capture(hit, e);
      startY = e.clientY;
      startPos = knob.pos;
      knob.dragging = true;
    });
    hit.addEventListener('pointermove', (e) => {
      if (!knob.dragging) return;
      const scale = e.shiftKey ? 1200 : 220;
      const pos = Math.min(1, Math.max(0, startPos + (startY - e.clientY) / scale));
      this.cb.knob(i, pos, false);
    });
    const end = () => { if (knob.dragging) { knob.dragging = false; this.cb.knob(i, knob.pos, true); } };
    hit.addEventListener('pointerup', end);
    hit.addEventListener('pointercancel', end);
    hit.addEventListener('dblclick', () => knob.enabled && this.cb.knobReset(i));
    hit.addEventListener('wheel', (e) => {
      if (!knob.enabled) return;
      e.preventDefault();
      this.cb.knob(i, Math.min(1, Math.max(0, knob.pos - Math.sign(e.deltaY) * (e.shiftKey ? 0.002 : 0.02))), true);
    }, { passive: false });
    return knob;
  }

  // pos 0..1; label shown under the knob; enabled = draggable (routed)
  setKnob(i, pos, label, enabled) {
    const knob = this.knobs[i];
    knob.pos = pos;
    knob.enabled = enabled;
    const angle = (pos - 0.5) * SWEEP;
    knob.pointer.setAttribute('transform', `rotate(${angle} ${knob.k.x} ${knob.k.y})`);
    knob.pointer.setAttribute('opacity', enabled ? 1 : 0.35);
    knob.cap.set(label, !enabled);
  }

  // ---- Toggles ----
  makeToggle(t, i) {
    const g = el('g', { style: 'cursor: pointer' }, this.svg);
    el('circle', { cx: t.x, cy: t.y, r: 10.5, fill: '#1a1512' }, g);      // Hole in the bushing
    const lever = el('g', {}, g);
    el('rect', { x: t.x - 42, y: t.y - 22, width: 84, height: 44, fill: 'transparent' }, g);  // Click area
    g.addEventListener('click', (e) => {
      const pt = this.toSvg(e);
      const third = (pt.x - (t.x - 42)) / 84;
      const pos = this.toggles[i].position;
      let next = third < 0.36 ? 0 : third > 0.64 ? 2 : 1;
      if (next === pos) next = 1;  // Clicking where it already is: back to the middle
      this.cb.toggle(i, next);
    });
    const cap = this.caption(t.x, t.y + 24, this.svg);
    return { lever, t, cap, position: -1 };
  }

  // position 0 left, 1 middle, 2 right
  setToggle(i, position, label) {
    const tg = this.toggles[i];
    tg.cap.set(label, !label);
    if (tg.position === position) return;
    tg.position = position;
    const { t, lever } = tg;
    lever.innerHTML = '';
    if (position === 1) {
      // Pointing at the viewer: just the end of the lever
      el('circle', { cx: t.x, cy: t.y, r: 8.5, fill: 'url(#ball)', stroke: '#555b62', 'stroke-width': 0.8 }, lever);
      return;
    }
    // Left (0) or right (2): the lever leans that way, seen from above
    const dir = position === 0 ? -1 : 1;
    const tipX = t.x + dir * t.lever;
    el('path', { d: `M${t.x} ${t.y - 4.2} L${tipX} ${t.y - 5.5} L${tipX} ${t.y + 5.5} L${t.x} ${t.y + 4.2} Z`,
      fill: 'url(#leverH)', stroke: '#5d636a', 'stroke-width': 0.6 }, lever);
    el('ellipse', { cx: tipX, cy: t.y, rx: 5.2, ry: 6.4, fill: 'url(#ball)', stroke: '#5d636a', 'stroke-width': 0.6 }, lever);
  }

  // ---- LEDs ----
  makeLed(l) {
    const glow = el('g', { style: 'pointer-events: none', opacity: 0 }, this.svg);
    el('circle', { cx: l.x, cy: l.y, r: l.r * 2.6, fill: 'url(#ledGlow)', opacity: 0.55 }, glow);
    el('circle', { cx: l.x, cy: l.y, r: l.r * 0.95, fill: 'url(#ledGlow)' }, glow);
    return glow;
  }

  setLed(i, on) { this.leds[i].setAttribute('opacity', on ? 1 : 0); }

  // ---- Footswitches ----
  makeFootswitch(f, i) {
    const g = el('g', { style: 'cursor: pointer' }, this.svg);
    const shade = el('circle', { cx: f.x, cy: f.y, r: f.r * 0.75, fill: 'url(#press)', opacity: 0, stroke: '#2fc4b2', 'stroke-width': 3, 'stroke-opacity': 0.8 }, g);
    const hit = el('circle', { cx: f.x, cy: f.y, r: f.r, fill: 'transparent' }, g);
    const cap = this.caption(f.x, f.y + f.r + 6, this.svg);
    const fs = { shade, cap, down: false };
    const press = (down) => {
      if (fs.down === down) return;
      fs.down = down;
      this.cb.footswitch(i, down);
    };
    hit.addEventListener('pointerdown', (e) => { capture(hit, e); press(true); });
    hit.addEventListener('pointerup', () => press(false));
    hit.addEventListener('pointercancel', () => press(false));
    return fs;
  }

  setFootswitch(i, down, label) {
    const fs = this.switches[i];
    fs.shade.setAttribute('opacity', down ? 1 : 0);
    fs.cap.set(label, false);
  }

  toSvg(e) {
    const pt = this.svg.createSVGPoint();
    pt.x = e.clientX;
    pt.y = e.clientY;
    return pt.matrixTransform(this.svg.getScreenCTM().inverse());
  }
}
