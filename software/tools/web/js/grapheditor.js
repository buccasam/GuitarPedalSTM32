// The chain editor's canvas: boxes for modules, wires between them.
//
// Drag a box to move it, drag from an output (right) to an input (left) to wire them, click a box or wire to
// select it, Delete/Backspace (or a selected box's ✕) removes the selection. An output can feed several inputs;
// an input takes one wire (a new one replaces it). To rename a module, click it again, double-click it, or just
// start typing while it's selected: its name becomes a text box, Enter or a click elsewhere keeps it, Esc cancels.

import { INPUTS, HAS_OUTPUT, label, portName } from './chaingen.js';

const SVG = 'http://www.w3.org/2000/svg';
const W = 150, H = 54;

function el(tag, attrs = {}, parent = null) {
  const e = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  if (parent) parent.appendChild(e);
  return e;
}

export class GraphEditor extends EventTarget {
  constructor(svg) {
    super();
    this.svg = svg;
    this.graph = { nodes: [], wires: [], setup: [] };
    this.selected = null;  // {kind: 'node'|'wire', id | index}
    this.wireLayer = el('g', {}, svg);
    this.nodeLayer = el('g', {}, svg);
    this.ghost = el('path', { class: 'wire ghost', d: '' }, svg);

    svg.addEventListener('pointerdown', (e) => { if (e.target === svg) this.select(null); });
    // Boxes are redrawn on every click, so listen here rather than on the box
    svg.addEventListener('dblclick', () => {
      const n = this.selectedNode();
      if (n?.cls) this.editName(n.id);
    });
    document.addEventListener('keydown', (e) => {
      if (!this.svg.isConnected || this.svg.closest('.tab-page:not(.active)')) return;
      if (['INPUT', 'TEXTAREA', 'SELECT'].includes(document.activeElement?.tagName)) return;
      if ((e.key === 'Delete' || e.key === 'Backspace') && this.selected) { e.preventDefault(); this.deleteSelected(); return; }
      // Typing with a module selected renames it: the first key starts the new name
      const n = this.selectedNode();
      if (!n?.cls || e.ctrlKey || e.metaKey || e.altKey) return;
      if (e.key === 'Enter' || e.key === 'F2') { e.preventDefault(); this.editName(n.id); }
      else if (/^[a-zA-Z0-9_]$/.test(e.key)) { e.preventDefault(); this.editName(n.id, e.key); }
    });
  }

  changed() { this.dispatchEvent(new Event('change')); }

  load(graph) {
    this.graph = structuredClone(graph);
    this.graph.setup ??= [];
    this.selected = null;
    this.draw();
    this.dispatchEvent(new Event('select'));
  }

  // ---- Editing ----

  addNode(type, module = null) {
    const ids = new Set(this.graph.nodes.map((n) => n.id));
    const base = type === 'multiply' ? 'mul' : module.cls.toLowerCase().slice(0, 8);
    let id = base, k = 2;
    while (ids.has(id)) id = base + k++;
    const wrap = this.svg.parentElement;
    const node = { id, type, x: wrap.scrollLeft + 260 + Math.random() * 60, y: wrap.scrollTop + 60 + Math.random() * 60 };
    if (module) { node.cls = module.cls; node.name = id; }
    this.graph.nodes.push(node);
    this.select({ kind: 'node', id });
    this.changed();
  }

  connect(from, to, port) {
    if (from === to) return;
    this.graph.wires = this.graph.wires.filter((w) => !(w.to === to && w.port === port));
    this.graph.wires.push({ from, to, port });
    this.draw();
    this.changed();
  }

  deleteSelected() {
    const s = this.selected;
    if (s.kind === 'wire') {
      this.graph.wires.splice(s.index, 1);
    } else {
      const n = this.graph.nodes.find((x) => x.id === s.id);
      if (n.type === 'input' || n.type === 'output') return;  // Every chain has these
      this.graph.nodes = this.graph.nodes.filter((x) => x.id !== s.id);
      this.graph.wires = this.graph.wires.filter((w) => w.from !== s.id && w.to !== s.id);
    }
    this.select(null);
    this.changed();
  }

  // Names become C++ identifiers and parameter prefixes: "Bass Filter" -> "bass_filter"
  rename(id, name) {
    const n = this.graph.nodes.find((x) => x.id === id);
    const clean = name.toLowerCase().replace(/[^a-z0-9_]+/g, '_').replace(/^[^a-z]+|_+$/g, '').slice(0, 12);
    if (!clean) return;
    n.name = clean;
    this.draw();
    this.changed();
  }

  // The module's name as a text box over its box. initial: the text to start with (a typed key), else its name
  editName(id, initial = null) {
    const n = this.graph.nodes.find((x) => x.id === id);
    if (!n?.cls) return;
    this.nameBox?.remove();
    const top = (GraphEditor.height(n) - H) / 2;
    const input = document.createElement('input');
    input.className = 'name-edit';
    input.spellcheck = false;
    input.maxLength = 12;
    input.title = 'Lowercase letters, digits and _, up to 12. Enter keeps it, Esc cancels';
    input.value = initial ?? n.name;
    Object.assign(input.style, { left: `${n.x + 9}px`, top: `${n.y + top + 8}px` });
    this.svg.parentElement.append(input);
    this.nameBox = input;
    let done = false;
    const finish = (keep) => {
      if (done) return;
      done = true;
      input.remove();
      if (this.nameBox === input) this.nameBox = null;
      if (keep && input.value.trim() && input.value.trim() !== n.name) this.rename(n.id, input.value.trim());
    };
    input.addEventListener('keydown', (e) => {
      e.stopPropagation();
      if (e.key === 'Enter') finish(true);
      if (e.key === 'Escape') finish(false);
    });
    input.addEventListener('blur', () => finish(true));
    input.focus();
    if (initial === null) input.select();
    else input.setSelectionRange(input.value.length, input.value.length);
  }

  select(sel) {
    this.selected = sel;
    this.draw();
    this.dispatchEvent(new Event('select'));
  }

  selectedNode() {
    return this.selected?.kind === 'node' ? this.graph.nodes.find((n) => n.id === this.selected.id) : null;
  }

  // ---- Drawing ----

  // A box is taller when it has many inputs (a mixer's eight)
  static height(n) { return Math.max(H, INPUTS[n.type] * 17 + 4); }

  portPos(n, dir, port = 0) {
    const h = GraphEditor.height(n);
    if (dir === 'out') return { x: n.x + W, y: n.y + h / 2 };
    const count = INPUTS[n.type];
    if (count <= 1) return { x: n.x, y: n.y + h / 2 };
    if (count === 2) return { x: n.x, y: n.y + (port === 0 ? h * 0.3 : h * 0.7) };
    return { x: n.x, y: n.y + h * (port + 1) / (count + 1) };
  }

  path(a, b) {
    const dx = Math.max(40, Math.abs(b.x - a.x) / 2);
    return `M${a.x} ${a.y} C${a.x + dx} ${a.y} ${b.x - dx} ${b.y} ${b.x} ${b.y}`;
  }

  draw() {
    this.wireLayer.innerHTML = '';
    this.nodeLayer.innerHTML = '';
    const byId = new Map(this.graph.nodes.map((n) => [n.id, n]));

    this.graph.wires.forEach((w, index) => {
      const a = byId.get(w.from), b = byId.get(w.to);
      if (!a || !b) return;
      const sel = this.selected?.kind === 'wire' && this.selected.index === index;
      const p = el('path', { class: 'wire' + (sel ? ' selected' : ''), d: this.path(this.portPos(a, 'out'), this.portPos(b, 'in', w.port)) }, this.wireLayer);
      // A wider invisible path makes wires easier to click
      const hit = el('path', { d: p.getAttribute('d'), stroke: 'transparent', 'stroke-width': 12, fill: 'none', style: 'cursor:pointer' }, this.wireLayer);
      hit.addEventListener('pointerdown', (e) => { e.stopPropagation(); this.select({ kind: 'wire', index }); });
    });

    for (const n of this.graph.nodes) this.drawNode(n);
  }

  drawNode(n) {
    const io = n.type === 'input' || n.type === 'output';
    const sel = this.selected?.kind === 'node' && this.selected.id === n.id;
    const g = el('g', { class: 'node' + (io ? ' io' : '') + (sel ? ' selected' : ''), transform: `translate(${n.x} ${n.y})` }, this.nodeLayer);
    el('rect', { class: 'body', width: W, height: GraphEditor.height(n) }, g);
    const title = n.type === 'input' ? 'Input' : n.type === 'output' ? 'Output' : n.type === 'multiply' ? '× Multiply' : n.name;
    const sub = n.type === 'input' ? 'guitar in' : n.type === 'output' ? 'to the amp' : n.type === 'multiply' ? 'A × B'
      : n.type === 'mixer' ? `${n.cls}: ${Math.max(1, ...this.graph.wires.filter((w) => w.to === n.id).map((w) => w.port + 1))} ch` : n.cls;
    const cost = n.cls && this.costText ? this.costText(n) : '';  // The page's CPU estimate, " · 3.1%"
    const indent = INPUTS[n.type] > 1 ? 26 : 14;  // Room for the port labels
    const top = (GraphEditor.height(n) - H) / 2;  // Text in the middle of a tall box
    el('text', { x: indent, y: top + 23 }, g).textContent = title;
    el('text', { x: indent, y: top + 41, class: 'sub' }, g).textContent = sub + cost;

    // Moving
    g.addEventListener('pointerdown', (e) => {
      if (e.target.classList.contains('port') || e.target.classList.contains('del')) return;
      e.stopPropagation();
      const wasSelected = this.selected?.kind === 'node' && this.selected.id === n.id;
      if (!wasSelected) this.select({ kind: 'node', id: n.id });
      const start = { x: e.clientX, y: e.clientY, nx: n.x, ny: n.y };
      const move = (ev) => {
        n.x = Math.max(0, Math.round((start.nx + ev.clientX - start.x) / 10) * 10);
        n.y = Math.max(0, Math.round((start.ny + ev.clientY - start.y) / 10) * 10);
        this.draw();
      };
      const up = () => {
        window.removeEventListener('pointermove', move);
        window.removeEventListener('pointerup', up);
        if (n.x !== start.nx || n.y !== start.ny) this.changed();
        else if (wasSelected && n.cls) this.editName(n.id);  // A second click on a module: rename it
      };
      window.addEventListener('pointermove', move);
      window.addEventListener('pointerup', up);
    });

    // Input ports
    for (let port = 0; port < INPUTS[n.type]; port++) {
      const p = this.portPos(n, 'in', port);
      const c = el('circle', { class: 'port', cx: p.x - n.x, cy: p.y - n.y, r: 6.5, 'data-node': n.id, 'data-port': port }, g);
      c.dataset.kind = 'in';
      const name = portName(n, port);
      if (name) el('text', { class: 'port-label', x: 10, y: p.y - n.y + 3.5 }, g).textContent = name;
    }

    // Output port: drag from here to an input
    if (HAS_OUTPUT(n.type)) {
      const p = this.portPos(n, 'out');
      const c = el('circle', { class: 'port', cx: W, cy: p.y - n.y, r: 6.5 }, g);
      c.addEventListener('pointerdown', (e) => {
        e.stopPropagation();
        const move = (ev) => this.ghost.setAttribute('d', this.path(p, this.toSvg(ev)));
        const up = (ev) => {
          window.removeEventListener('pointermove', move);
          window.removeEventListener('pointerup', up);
          this.ghost.setAttribute('d', '');
          const target = document.elementFromPoint(ev.clientX, ev.clientY);
          if (target?.dataset?.kind === 'in') this.connect(n.id, target.dataset.node, +target.dataset.port);
        };
        window.addEventListener('pointermove', move);
        window.addEventListener('pointerup', up);
      });
    }
    // Delete, on the selected box
    if (sel && !io) {
      const del = el('g', { class: 'del', transform: `translate(${W - 13} 13)` }, g);
      el('circle', { class: 'del', r: 8 }, del);
      el('text', { x: 0, y: 4, 'text-anchor': 'middle' }, del).textContent = '✕';
      el('title', {}, del).textContent = 'Delete (or the Delete key)';
      del.addEventListener('pointerdown', (e) => { e.stopPropagation(); this.deleteSelected(); });
    }
    g.querySelector('title')?.remove();
    el('title', {}, g).textContent = label(n);
  }

  toSvg(e) {
    const pt = this.svg.createSVGPoint();
    pt.x = e.clientX;
    pt.y = e.clientY;
    return pt.matrixTransform(this.svg.getScreenCTM().inverse());
  }
}
