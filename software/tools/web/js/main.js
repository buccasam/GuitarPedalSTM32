// The web app: ties the pedal link, the state model and the views together.
//
// With a pedal connected, every change is sent as a command and the pedal's `watch` stream keeps the page
// up to date. Without one, the page works on a model of a chain (filled by the helper running the same
// firmware code on the PC), so presets can be made and rendered with no hardware.

import { PedalLink } from './serial.js';
import { PedalState, SOURCES, MODES, toPos, fromPos, fmt, display } from './state.js';
import { PedalView } from './pedalview.js';
import { GraphEditor } from './grapheditor.js';
import { check, generate, parseSetup, TEMPLATES } from './chaingen.js';
import { ABPlayer, levels, spectrum, drawWave, drawSpectrum } from './audio.js';

const $ = (id) => document.getElementById(id);
const h = (tag, props = {}, ...children) => {
  const e = Object.assign(document.createElement(tag), props);
  for (const c of children) e.append(c);
  return e;
};

const link = new PedalLink();
const state = new PedalState();
let view = null;
let chains = [];   // [{name, generated}]
let modules = [];  // Module catalogue from the helper

// ---- Helper API ----

async function api(path, body) {
  const r = await fetch('/api/' + path, body === undefined ? {} : {
    method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body),
  });
  const data = await r.json();
  if (!r.ok && data.error) throw new Error(data.error);
  return data;
}

// ---- Tabs ----

for (const b of document.querySelectorAll('.tab')) {
  b.addEventListener('click', () => {
    document.querySelectorAll('.tab').forEach((t) => t.classList.toggle('active', t === b));
    document.querySelectorAll('.tab-page').forEach((p) => p.classList.toggle('active', p.id === 'tab-' + b.dataset.tab));
    if (b.dataset.tab === 'render') redrawPlots();
  });
}

// ---- Console ----

const consoleEl = $('console');
function log(text, cls = '') {
  if (cls === 'ev' && !$('console-watch').checked) return;
  const atBottom = consoleEl.scrollTop + consoleEl.clientHeight >= consoleEl.scrollHeight - 4;
  consoleEl.append(h('span', { className: cls, textContent: text + '\n' }));
  while (consoleEl.childNodes.length > 600) consoleEl.firstChild.remove();
  if (atBottom) consoleEl.scrollTop = consoleEl.scrollHeight;
}

link.addEventListener('log', (e) => {
  const { dir, text } = e.detail;
  if (dir === 'tx') log('> ' + text, 'tx');
  else log(text, text.startsWith('err') ? 'err' : '');
});

const history = [];
let historyAt = 0;
$('console-input').addEventListener('keydown', async (e) => {
  const input = e.target;
  if (e.key === 'ArrowUp' || e.key === 'ArrowDown') {
    historyAt = Math.max(0, Math.min(history.length, historyAt + (e.key === 'ArrowUp' ? -1 : 1)));
    input.value = history[historyAt] ?? '';
    e.preventDefault();
    return;
  }
  if (e.key !== 'Enter' || !input.value.trim()) return;
  const text = input.value.trim();
  history.push(text);
  historyAt = history.length;
  input.value = '';
  await send(text, { log: true });
});

// ---- Sending changes ----

// Runs a command on the pedal (and mirrors it in the model), or on the model alone when offline
async function send(cmd, { log: show = false } = {}) {
  if (link.connected) {
    const r = await link.command(cmd, { quiet: !show });
    if (r.ok) state.apply(cmd);
    else if (!show) log(`${cmd}: ${r.error}`, 'err');
    return r;
  }
  if (show) log('> ' + cmd, 'tx');
  const error = state.apply(cmd);
  if (show) log(error ? 'err ' + error : 'ok (offline model)', error ? 'err' : '');
  return { ok: !error, error };
}

// Parameter changes from sliders and knobs: the model changes at once, the pedal gets the latest value of
// each parameter as fast as it can take it
const pendingSets = new Map();
const touched = new Map();  // id -> time of the last change made here; '@set' echoes are ignored for a moment
let flushing = false;

function setParam(id, value) {
  const p = state.byId.get(id);
  p.value = Math.min(p.max, Math.max(p.min, value));
  touched.set(id, performance.now());
  state.changed('param:' + id);
  if (!link.connected) return;
  pendingSets.set(id, p.value);
  if (!flushing) flush();
}

async function flush() {
  flushing = true;
  while (pendingSets.size) {
    const [id, value] = pendingSets.entries().next().value;
    pendingSets.delete(id);
    const r = await link.command(`set ${id} ${fmt(value)}`, { quiet: true });
    if (!r.ok) log(`set ${id}: ${r.error}`, 'err');
  }
  flushing = false;
}

// ---- Pedal connection ----

async function sync() {
  await link.command('watch off', { quiet: true });
  const list = await link.command('list', { quiet: true });
  const dump = await link.command('dump', { quiet: true });
  if (!list.ok || !dump.ok) { log('could not read the pedal state', 'err'); return; }
  state.reset();
  state.live = true;
  state.loadList(list.lines);
  state.loadDump(dump.lines);
  await link.command('watch on', { quiet: true });
  log(`pedal: chain '${state.chain}', ${state.params.length} parameters, ${state.routes.length} routes`, 'info');
}

function setOnline(online) {
  document.body.classList.toggle('offline', !online);
  $('connect').textContent = online ? 'Disconnect' : 'Connect pedal';
  $('connect').classList.toggle('online', online);
}

$('connect').addEventListener('click', async () => {
  if (link.connected) { await link.disconnect(); return; }
  if (!PedalLink.supported()) { log('This browser has no Web Serial: use Chrome or Edge.', 'err'); return; }
  try {
    await link.connect();
  } catch (e) {
    log('not connected: ' + e.message, 'err');
    return;
  }
  setOnline(true);
  await sync();
});

link.addEventListener('close', async () => {
  setOnline(false);
  log('pedal disconnected: working offline', 'info');
  await loadOffline(state.chain || 'flinch');
});

// Unsolicited lines from the pedal: "@src ...", "@led a b", "@set id v", "@tempo 120 BPM", "@fs1 1"
link.addEventListener('event', (e) => {
  const line = e.detail;
  log('@' + line, 'ev');
  const w = line.split(' ');
  switch (w[0]) {
    case 'src':
      SOURCES.slice(0, 11).forEach((s, i) => { if (w[i + 1] !== undefined) state.sources[s] = +w[i + 1]; });
      refreshPedal();
      break;
    case 'led':
      state.leds = [+w[1], +w[2]];
      refreshPedal();
      break;
    case 'set': {
      const p = state.byId.get(w[1]);
      if (!p || performance.now() - (touched.get(w[1]) ?? 0) < 500) break;
      p.value = +w[2];
      state.changed('param:' + p.id);
      break;
    }
    case 'tempo':
      state.bpm = +w[1];
      state.changed('bpm');
      break;
    default:
      break;
  }
});

// ---- Offline model ----

async function loadOffline(chain) {
  try {
    const info = await api('info?chain=' + encodeURIComponent(chain));
    if (!info.ok) { log(info.err || 'could not load the chain', 'err'); return; }
    const lines = info.out.split('\n');
    state.reset();
    state.loadList(lines);
    state.loadDump(lines);
    $('offline-chain').value = chain;
  } catch (e) {
    log('helper: ' + e.message, 'err');
  }
}

$('offline-chain').addEventListener('change', (e) => loadOffline(e.target.value));

// ---- The pedal picture ----

function shortName(dest) {
  if (dest === 'tempo.tap') return 'Tap tempo';
  if (dest.startsWith('led.')) return 'LED ' + dest.slice(4);
  return state.byId.get(dest)?.name ?? dest;
}

function refreshPedal() {
  if (!view) return;
  for (let i = 0; i < 6; i++) {
    const src = 'knob' + (i + 1);
    const r = state.absRoute(src);
    if (r) {
      const p = state.byId.get(r.dest);
      const pos = toPos(p, p.value);
      const knob = r.amount >= 0 ? pos / (r.amount || 1) : (pos - 1) / r.amount;
      view.setKnob(i, Math.min(1, Math.max(0, knob)), `${p.name} ${display(p, p.value)}`, true);
    } else {
      view.setKnob(i, state.sources[src], state.live ? '' : '', false);
    }
  }
  for (let i = 0; i < 2; i++) {
    const src = 'tog' + (i + 1);
    view.setToggle(i, Math.round(state.sources[src] * 2), state.routesFrom(src).map((r) => shortName(r.dest)).join(', '));
    const fs = 'fs' + (i + 1);
    const down = view.switches[i].down || (state.live && state.sources[fs] >= 0.5 && state.modes[fs] !== 'latch');
    view.setFootswitch(i, down, state.routesFrom(fs).map((r) => shortName(r.dest)).join(' · '));
    const led = state.live ? state.leds[i] : (state.byId.get('led.' + (i + 1))?.value ?? 0) > 0.5;
    view.setLed(i, led);
  }
}

async function makePedal() {
  const geometry = await (await fetch('img/geometry.json')).json();
  view = new PedalView($('pedal'), geometry, {
    knob(i, pos, final) {
      const r = state.absRoute('knob' + (i + 1));
      if (!r) return;
      const p = state.byId.get(r.dest);
      const ppos = r.amount >= 0 ? r.amount * pos : 1 + r.amount * pos;
      setParam(p.id, fromPos(p, ppos));
      void final;
    },
    knobReset(i) {
      const r = state.absRoute('knob' + (i + 1));
      if (r) setParam(r.dest, state.byId.get(r.dest).def);
    },
    async toggle(i, position) {
      const src = 'tog' + (i + 1);
      if (link.connected) {
        state.sources[src] = position / 2;
        refreshPedal();
        await send(`source ${src} ${position / 2}`);
      } else {
        state.switchSource(src, position / 2);
      }
    },
    async footswitch(i, down) {
      const src = 'fs' + (i + 1);
      refreshPedal();
      if (link.connected) await send(`source ${src} ${down ? 1 : 0}`);
      else state.switchSource(src, down ? 1 : 0);
    },
  });
  refreshPedal();
}

// ---- Parameters panel ----

const rows = new Map();  // id -> {update()}

function buildParams() {
  const root = $('params');
  root.innerHTML = '';
  rows.clear();
  for (const [module, params] of state.modules()) {
    const box = h('div', { className: 'module' });
    const on = params.find((p) => p.key === 'on');
    const head = h('div', { className: 'module-head' });
    if (on) {
      const cb = h('input', { type: 'checkbox', className: 'onoff', title: `${module}.on` });
      cb.addEventListener('change', () => setParam(on.id, cb.checked ? 1 : 0));
      head.append(cb);
      rows.set(on.id, { update: () => { cb.checked = on.value >= 0.5; } });
    }
    head.append(h('h3', { textContent: module }));
    box.append(head);
    for (const p of params) {
      if (p === on) continue;
      box.append(paramRow(p));
    }
    root.append(box);
  }
  for (const id of rows.keys()) rows.get(id).update();
}

function paramRow(p) {
  const routes = state.routesTo(p.id);
  const name = h('span', { className: 'pname', textContent: p.name, title: p.id });
  for (const r of routes) name.append(h('span', { className: 'badge', textContent: r.src + (r.mode === 'offset' ? '~' : '') }));
  let control, update;
  const value = h('input', { className: 'pval', spellcheck: false });
  value.addEventListener('change', () => {
    const v = state.parseValue(p, value.value.trim().split(' ')[0]);
    if (v !== null) setParam(p.id, v);
    else update();
  });
  value.addEventListener('focus', () => value.select());

  if (p.labels) {
    control = h('select');
    p.labels.forEach((l, i) => control.append(h('option', { value: p.min + i, textContent: l })));
    control.addEventListener('change', () => setParam(p.id, +control.value));
    update = () => { control.value = Math.round(p.value); value.value = fmt(p.value); };
  } else {
    control = h('input', { type: 'range', min: 0, max: 1000, step: 1 });
    control.addEventListener('input', () => setParam(p.id, fromPos(p, control.value / 1000)));
    control.addEventListener('dblclick', () => setParam(p.id, p.def));
    control.title = `${p.id}: ${fmt(p.min)}..${fmt(p.max)} ${p.unit}, default ${fmt(p.def)} (double-click)`;
    update = () => {
      control.value = Math.round(toPos(p, p.value) * 1000);
      if (document.activeElement !== value) value.value = display(p, p.value);
    };
  }
  const row = h('div', { className: 'param' }, name, control, value);
  rows.set(p.id, { update });
  return row;
}

// ---- Routes panel ----

function buildRoutes() {
  const table = $('routes');
  table.innerHTML = '';
  const dests = ['tempo.tap', ...state.params.map((p) => p.id)];
  state.routes.forEach((r, i) => {
    const src = h('select');
    SOURCES.forEach((s) => src.append(h('option', { value: s, textContent: s })));
    src.value = r.src;
    const dest = h('select');
    dests.forEach((d) => dest.append(h('option', { value: d, textContent: d })));
    dest.value = r.dest;
    const amount = h('input', { type: 'number', step: 0.05, min: -1, max: 1, value: r.amount });
    const mode = h('select');
    MODES.forEach((m) => mode.append(h('option', { value: m, textContent: m })));
    mode.value = r.mode;
    const del = h('button', { textContent: '✕', title: 'Remove this route' });

    const edit = () => {
      const routes = state.routes.map((x) => ({ ...x }));
      routes[i] = { src: src.value, dest: dest.value, amount: +amount.value || 0, mode: mode.value };
      if (routes[i].dest === 'tempo.tap') routes[i].mode = 'trigger';
      setRoutes(routes);
    };
    for (const c of [src, dest, amount, mode]) c.addEventListener('change', edit);
    del.addEventListener('click', () => setRoutes(state.routes.filter((_, j) => j !== i)));
    table.append(h('tr', {},
      h('td', { className: 'idx', textContent: i }), h('td', {}, src), h('td', {}, dest),
      h('td', { className: 'amt' }, amount), h('td', {}, mode), h('td', { className: 'del' }, del)));
  });
  $('mode-fs1').value = state.modes.fs1;
  $('mode-fs2').value = state.modes.fs2;
  $('exp-heel').value = state.exprange[0];
  $('exp-toe').value = state.exprange[1];
}

// Replaces the whole route table: simplest way to keep the pedal's indices and the page's the same
async function setRoutes(routes) {
  await send('unroute all');
  for (const r of routes) await send(`route ${r.src} ${r.dest} ${fmt(r.amount)} ${r.mode}`);
  state.changed('routes');
}

$('route-add').addEventListener('click', () => {
  if (state.routes.length >= 16) { log('the route table is full (16)', 'err'); return; }
  const used = new Set(state.routes.map((r) => r.src));
  const src = SOURCES.find((s) => s.startsWith('knob') && !used.has(s)) ?? 'knob1';
  const dest = state.params.find((p) => !p.id.startsWith('led.') && p.key !== 'on')?.id ?? 'tempo.tap';
  setRoutes([...state.routes, { src, dest, amount: 1, mode: dest === 'tempo.tap' ? 'trigger' : 'abs' }]);
});
$('route-unknobs').addEventListener('click', () => setRoutes(state.routes.filter((r) => !r.src.startsWith('knob'))));
$('mode-fs1').addEventListener('change', (e) => send(`mode fs1 ${e.target.value}`));
$('mode-fs2').addEventListener('change', (e) => send(`mode fs2 ${e.target.value}`));
const expChanged = () => send(`exprange ${$('exp-heel').value} ${$('exp-toe').value}`);
$('exp-heel').addEventListener('change', expChanged);
$('exp-toe').addEventListener('change', expChanged);
$('bpm').addEventListener('change', (e) => send(`bpm ${e.target.value}`));

// ---- Presets (kept in the browser; on the pedal itself in roadmap step 8) ----

const PRESETS_KEY = 'pedal.presets';
const loadPresets = () => JSON.parse(localStorage.getItem(PRESETS_KEY) || '[]');
const savePresets = (list) => { localStorage.setItem(PRESETS_KEY, JSON.stringify(list)); buildPresets(); };

function presetChain(text) {
  return text.split('\n').find((l) => l.startsWith('chain '))?.slice(6).trim() ?? '';
}

function buildPresets() {
  const ul = $('presets');
  ul.innerHTML = '';
  const list = loadPresets();
  if (!list.length) ul.append(h('li', { className: 'hint', textContent: 'No presets yet: set things up, then "Save current".' }));
  list.forEach((pr, i) => {
    const chain = presetChain(pr.text);
    const other = chain && chain !== state.chain;
    const load = h('button', { textContent: 'Load', title: other ? `For chain '${chain}'` : 'Send to the pedal' });
    load.disabled = other;
    load.addEventListener('click', () => loadPreset(pr));
    const save = h('button', { textContent: '↓', title: 'Download as .txt' });
    save.addEventListener('click', () => download(pr.name + '.txt', pr.text));
    const edit = h('button', { textContent: '✎', title: 'Show / edit the commands' });
    edit.addEventListener('click', () => editPreset(i));
    const del = h('button', { textContent: '✕', title: 'Delete' });
    del.addEventListener('click', () => { if (confirm(`Delete preset '${pr.name}'?`)) savePresets(loadPresets().filter((_, j) => j !== i)); });
    ul.append(h('li', { className: other ? 'other' : '' },
      h('span', { className: 'name', textContent: pr.name, title: pr.text }), h('span', { className: 'chain', textContent: chain }),
      load, edit, save, del));
  });
  const sel = $('render-preset');
  const was = sel.value;
  sel.innerHTML = '';
  list.forEach((pr, i) => sel.append(h('option', { value: i, textContent: `${pr.name} (${presetChain(pr.text)})` })));
  sel.value = was;
  if (!sel.value && list.length) sel.value = 0;
}

async function loadPreset(pr) {
  const lines = pr.text.split('\n').map((l) => l.trim()).filter((l) => l && !l.startsWith('#'));
  let errors = 0;
  for (const line of lines) {
    const r = await send(line);
    if (!r.ok) { errors++; log(`preset '${pr.name}': ${line}: ${r.error}`, 'err'); }
  }
  if (link.connected) await sync();
  else state.changed('all');
  log(`loaded preset '${pr.name}'` + (errors ? ` with ${errors} errors` : ''), errors ? 'err' : 'info');
}

function editPreset(i) {
  const list = loadPresets();
  const text = prompt(`Commands of '${list[i].name}' (one per line in the file; edit here as ' | '-separated):`,
    list[i].text.split('\n').join(' | '));
  if (text === null) return;
  list[i].text = text.split('|').map((l) => l.trim()).filter(Boolean).join('\n');
  savePresets(list);
}

$('preset-save').addEventListener('click', async () => {
  const name = prompt('Preset name:', `${state.chain} ${new Date().toLocaleDateString()}`);
  if (!name) return;
  let lines = state.dump();
  if (link.connected) {
    const r = await link.command('dump', { quiet: true });
    if (r.ok) lines = r.lines;
  }
  const list = loadPresets().filter((p) => p.name !== name);
  list.push({ name, text: lines.join('\n'), saved: new Date().toISOString() });
  savePresets(list);
});

$('preset-import').addEventListener('click', () => $('preset-file').click());
$('preset-file').addEventListener('change', async (e) => {
  const list = loadPresets();
  for (const f of e.target.files) list.push({ name: f.name.replace(/\.txt$/, ''), text: await f.text(), saved: new Date().toISOString() });
  savePresets(list);
  e.target.value = '';
});

function download(name, text) {
  const a = h('a', { href: URL.createObjectURL(new Blob([text + '\n'], { type: 'text/plain' })), download: name });
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

// ---- Keeping the views up to date ----

let rebuildQueued = false;
state.addEventListener('change', (e) => {
  const what = e.detail;
  if (what === 'all' || what === 'routes') {
    // Several route commands in a row: rebuild once, after the last
    if (!rebuildQueued) {
      rebuildQueued = true;
      queueMicrotask(() => { rebuildQueued = false; buildRoutes(); buildParams(); });
    }
  } else if (what.startsWith('param:')) {
    rows.get(what.slice(6))?.update();
  }
  $('status-chain').textContent = state.chain ? `chain: ${state.chain}${state.live ? '' : ' (offline)'}` : '';
  $('status-bpm').textContent = `${fmt(state.bpm)} BPM`;
  if (document.activeElement !== $('bpm')) $('bpm').value = fmt(state.bpm);
  refreshPedal();
  if (what === 'all') buildPresets();
});

// ---- Chain editor ----

const editor = new GraphEditor($('graph'));
let editing = { name: '', generated: false, dirty: false };

function chainMsg(text, err = false) {
  $('chain-msg').textContent = text;
  $('chain-msg').classList.toggle('err', err);
}

function buildPalette() {
  const pal = $('palette');
  pal.innerHTML = '';
  const add = (title, kind, onClick, desc = '') => {
    const b = h('button', { title: desc }, title, h('span', { className: 'kind', textContent: kind }));
    b.addEventListener('click', onClick);
    pal.append(b);
  };
  for (const m of modules) add(m.cls, m.kind, () => editor.addNode(m.kind, m), m.desc);
  add('× Multiply', 'block: A × B (ring mod)', () => editor.addNode('multiply'));
  pal.append(h('p', { className: 'hint', textContent: 'Drag from an output (right) to an input (left). An output can feed several inputs. Delete removes the selection.' }));
}

function buildChainList() {
  const sel = $('chain-open');
  sel.innerHTML = '';
  sel.append(h('option', { value: '', textContent: '—' }));
  for (const c of chains) {
    sel.append(h('option', { value: c.name, textContent: c.generated ? c.name : `${c.name} (hand-written: opens a copy)` }));
  }
  sel.value = editing.generated ? editing.name : '';
  for (const id of ['offline-chain', 'render-chain']) {
    const s = $(id);
    const was = s.value;
    s.innerHTML = '';
    for (const c of chains) s.append(h('option', { value: c.name, textContent: c.name }));
    s.value = was || state.chain || 'flinch';
  }
}

function showInspector() {
  const box = $('inspector');
  box.innerHTML = '';
  const problems = check(editor.graph, modules);
  if (problems.length) box.append(h('div', { className: 'problems' }, ...problems.map((p) => h('div', { textContent: '⚠ ' + p }))));
  else box.append(h('div', { className: 'hint', textContent: '✓ Ready to build' }));
  const n = editor.selectedNode();
  if (!n) {
    box.append(h('p', { className: 'hint', textContent: 'Click a module to name it. Its parameters will be "<name>.<param>".' }));
    return;
  }
  if (n.cls) {
    const m = modules.find((x) => x.cls === n.cls);
    const name = h('input', { value: n.name, spellcheck: false });
    name.addEventListener('change', () => editor.rename(n.id, name.value.trim()));
    box.append(h('h3', { textContent: n.cls }), h('p', { className: 'hint', textContent: m?.desc ?? '' }),
      h('label', {}, 'Name ', name));
  } else {
    box.append(h('h3', { textContent: n.type === 'multiply' ? 'Multiply' : n.type }));
  }
  if (n.type !== 'input' && n.type !== 'output') {
    const del = h('button', { textContent: 'Delete' });
    del.addEventListener('click', () => editor.deleteSelected());
    box.append(del);
  }
}

editor.addEventListener('select', showInspector);
editor.addEventListener('change', () => { editing.dirty = true; showInspector(); chainMsg('unsaved changes'); });
$('chain-setup').addEventListener('input', () => {
  editor.graph.setup = $('chain-setup').value.split('\n');
  editing.dirty = true;
  chainMsg('unsaved changes');
});

function openGraph(graph, name, generated) {
  editor.load(graph);
  $('chain-setup').value = (graph.setup || []).join('\n');
  $('chain-name').value = name;
  editing = { name, generated, dirty: false };
  $('chain-log').textContent = '';
  chainMsg(generated ? `opened ${name}` : 'copy of a hand-written chain: save it under a new name');
  buildChainList();
}

$('chain-open').addEventListener('change', async (e) => {
  const name = e.target.value;
  if (!name) return;
  if (editing.dirty && !confirm('Discard unsaved changes?')) { e.target.value = editing.generated ? editing.name : ''; return; }
  const c = await api('chain?name=' + encodeURIComponent(name));
  if (c.graph) { openGraph(c.graph, name, true); return; }
  const t = TEMPLATES[name];
  if (!t) { chainMsg(`'${name}' is hand-written and has no graph`, true); return; }
  openGraph({ ...t, setup: parseSetup(c.source) }, name + '2', false);
});

$('chain-new').addEventListener('click', () => {
  if (editing.dirty && !confirm('Discard unsaved changes?')) return;
  openGraph({
    nodes: [{ id: 'in', type: 'input', x: 60, y: 200 }, { id: 'out', type: 'output', x: 600, y: 200 }],
    wires: [{ from: 'in', to: 'out', port: 0 }], setup: [],
  }, 'mychain', false);
});

function currentSource() {
  const problems = check(editor.graph, modules);
  if (problems.length) { chainMsg(problems[0], true); return null; }
  const name = $('chain-name').value.trim();
  if (!/^[a-z][a-z0-9_]{0,23}$/.test(name)) { chainMsg('chain name: lowercase letters, digits and _', true); return null; }
  return { name, source: generate(name, editor.graph, modules) };
}

$('chain-code').addEventListener('click', () => {
  const s = currentSource();
  if (s) showModal(s.source);
});

async function saveChain() {
  const s = currentSource();
  if (!s) return null;
  const existing = chains.find((c) => c.name === s.name);
  if (existing && !existing.generated) { chainMsg(`'${s.name}' is a hand-written chain: pick another name`, true); return null; }
  if (existing && !(editing.generated && editing.name === s.name) && !confirm(`Replace chain '${s.name}'?`)) return null;
  try {
    await api('chain', { name: s.name, source: s.source, overwrite: true });
  } catch (e) {
    chainMsg(e.message, true);
    return null;
  }
  editing = { name: s.name, generated: true, dirty: false };
  chains = await api('chains');
  buildChainList();
  chainMsg(`saved app/chains/${s.name}.cpp`);
  return s.name;
}

$('chain-save').addEventListener('click', saveChain);

async function buildChain(flash) {
  const name = await saveChain();
  if (!name) return;
  const buttons = [$('chain-build'), $('chain-flash')];
  buttons.forEach((b) => { b.disabled = true; });
  chainMsg(flash ? `building and flashing ${name}…` : `building ${name}…`);
  $('chain-log').textContent = '';
  try {
    const r = await api(flash ? 'flash' : 'build', { chain: name });
    $('chain-log').textContent = r.log || r.err || '';
    const size = r.flash ? `, ${(r.flash / 1024).toFixed(1)} of 128 KB flash` : '';
    if (!r.ok) chainMsg(`${flash ? 'flash' : 'build'} failed (${r.seconds} s)`, true);
    else chainMsg(`${flash ? 'flashed' : 'built'} ${name} in ${r.seconds} s${size}`);
    if (r.ok && flash && link.connected) {
      log(`flashed '${name}': reading the pedal again`, 'info');
      await new Promise((res) => setTimeout(res, 2500));
      await sync();
    }
  } catch (e) {
    chainMsg(e.message, true);
  }
  buttons.forEach((b) => { b.disabled = false; });
}

$('chain-build').addEventListener('click', () => buildChain(false));
$('chain-flash').addEventListener('click', () => buildChain(true));

function showModal(text) {
  $('modal-text').textContent = text;
  $('modal').hidden = false;
}
$('modal-close').addEventListener('click', () => { $('modal').hidden = true; });
$('modal').addEventListener('click', (e) => { if (e.target.id === 'modal') $('modal').hidden = true; });

// ---- Render ----

const player = new ABPlayer();
let renderResult = null;  // {buffers, specs}
let chosenSample = '';

let searchTimer = 0;
async function searchSamples() {
  const q = $('sample-search').value;
  const r = await api('samples?q=' + encodeURIComponent(q));
  const ul = $('sample-list');
  ul.innerHTML = '';
  if (!r.dirs.length) {
    $('sample-count').textContent = 'No sample folder: start serve.py with --samples DIR';
    return;
  }
  $('sample-count').textContent = `${r.total} WAVs` + (r.total > r.samples.length ? ` (first ${r.samples.length})` : '');
  for (const s of r.samples) {
    const li = h('li', { textContent: s, title: s, className: s === chosenSample ? 'chosen' : '' });
    li.addEventListener('click', () => {
      chosenSample = s;
      document.querySelector('input[name=render-src][value=sample]').checked = true;
      ul.querySelectorAll('li').forEach((x) => x.classList.toggle('chosen', x === li));
      $('sample-chosen').textContent = s;
    });
    li.addEventListener('dblclick', () => doRender());
    ul.append(li);
  }
}
$('sample-search').addEventListener('input', () => { clearTimeout(searchTimer); searchTimer = setTimeout(searchSamples, 200); });

function renderCommands(chain) {
  const how = document.querySelector('input[name=render-settings]:checked').value;
  if (how === 'default') return [];
  if (how === 'custom') return $('render-commands').value.split('\n');
  if (how === 'preset') {
    const pr = loadPresets()[+$('render-preset').value];
    if (!pr) throw new Error('no preset chosen');
    if (presetChain(pr.text) && presetChain(pr.text) !== chain) throw new Error(`preset '${pr.name}' is for chain '${presetChain(pr.text)}'`);
    return pr.text.split('\n');
  }
  if (state.chain !== chain) throw new Error(`the Play tab has chain '${state.chain}': pick it, or "Chain defaults"`);
  return state.dump();
}

async function doRender() {
  const chain = $('render-chain').value;
  const msg = $('render-msg');
  msg.classList.remove('err');
  try {
    const src = document.querySelector('input[name=render-src]:checked').value;
    let input;
    if (src === 'sample') {
      if (!chosenSample) throw new Error('pick a sample');
      input = 'sample:' + chosenSample;
    } else {
      const kind = $('gen-kind').value;
      input = `gen:${kind}` + (kind === 'pluck' || kind === 'sine' ? `:${$('gen-freq').value}` : '');
    }
    const at = $('render-events').value.split('\n').map((l) => l.trim()).filter(Boolean).map((l) => {
      const m = l.match(/^([\d.]+)\s+(.+)$/);
      if (!m) throw new Error(`event '${l}': seconds, then a command`);
      return [+m[1], m[2]];
    });
    msg.textContent = 'rendering…';
    const r = await api('render', {
      chain, input, commands: renderCommands(chain), at, len: +$('gen-len').value, tail: +$('render-tail').value,
    });
    if (!r.ok) throw new Error((r.err || r.error || 'render failed').trim());
    const buffers = await player.load(r.dry, r.wet);
    renderResult = { buffers, specs: { dry: spectrum(buffers.dry), wet: spectrum(buffers.wet) } };
    const a = levels(buffers.dry), b = levels(buffers.wet);
    $('levels').textContent = `before: peak ${a.peak} dB, rms ${a.rms} dB · after: peak ${b.peak} dB, rms ${b.rms} dB`;
    msg.textContent = `${chain}: ${buffers.wet.duration.toFixed(2)} s, rendered in ${r.seconds} s`;
    $('play').disabled = false;
    redrawPlots();
    player.play(0);
  } catch (e) {
    msg.textContent = e.message;
    msg.classList.add('err');
  }
}

function redrawPlots() {
  drawWave($('wave'), renderResult?.buffers, renderResult ? player.position : null);
  drawSpectrum($('spectrum'), renderResult?.specs);
}

function animate() {
  if (player.playing && renderResult && $('tab-render').classList.contains('active')) {
    drawWave($('wave'), renderResult.buffers, player.position);
  }
  requestAnimationFrame(animate);
}
requestAnimationFrame(animate);

$('render-go').addEventListener('click', doRender);
$('play').addEventListener('click', () => (player.playing ? player.stop() : player.play()));
player.addEventListener('state', () => { $('play').textContent = player.playing ? '■ Stop' : '▶ Play'; redrawPlots(); });
const ab = (which) => {
  player.select(which);
  $('ab-dry').classList.toggle('on', which === 'dry');
  $('ab-wet').classList.toggle('on', which === 'wet');
};
$('ab-dry').addEventListener('click', () => ab('dry'));
$('ab-wet').addEventListener('click', () => ab('wet'));
$('loop').addEventListener('change', (e) => { player.loop = e.target.checked; if (player.playing) player.play(player.position); });
$('volume').addEventListener('input', (e) => player.setVolume(+e.target.value));
$('wave').addEventListener('click', (e) => {
  if (!renderResult) return;
  const rect = e.target.getBoundingClientRect();
  player.seek((e.clientX - rect.left) / rect.width * player.duration);
  if (!player.playing) player.play();
});
document.addEventListener('keydown', (e) => {
  if (!$('tab-render').classList.contains('active') || ['INPUT', 'TEXTAREA', 'SELECT'].includes(document.activeElement?.tagName)) return;
  if (e.code === 'Space' && renderResult) { e.preventDefault(); $('play').click(); }
  if (e.key === 'a' || e.key === 'b') ab(player.which === 'dry' ? 'wet' : 'dry');
});
window.addEventListener('resize', redrawPlots);

// ---- Start ----

async function start() {
  setOnline(false);
  try {
    [chains, modules] = await Promise.all([api('chains'), api('modules')]);
  } catch (e) {
    log('The helper is not running: start software/tools/web/serve.py', 'err');
  }
  buildPalette();
  buildChainList();
  await makePedal();
  await loadOffline('flinch');
  $('render-chain').value = 'flinch';
  searchSamples();
  $('chain-new').click();
  if (!PedalLink.supported()) log('No Web Serial in this browser: offline only. Chrome or Edge can connect to the pedal.', 'info');
  else log('Offline: showing the flinch chain. "Connect pedal" to control the pedal over USB.', 'info');
}

start();
