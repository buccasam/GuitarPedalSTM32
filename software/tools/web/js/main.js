// The web app: ties the pedal link, the state model and the views together.
//
// With a pedal connected, every change is sent as a command and the pedal's `watch` stream keeps the page
// up to date. Without one, the page works on a model of a chain (filled by the helper running the same
// firmware code on the PC), so presets can be made and rendered with no hardware.

import { PedalLink } from './serial.js';
import { PedalState, SOURCES, MODES, toPos, fromPos, fmt, display, routeCommand } from './state.js';
import { PedalView } from './pedalview.js';
import { GraphEditor } from './grapheditor.js';
import { check, generate, parseSetup, TEMPLATES } from './chaingen.js';
import { ABPlayer, LivePlayer, levels, spectrum, drawWave, drawSpectrum } from './audio.js';
import { EnvScope, drawCurve, ENV_COLORS } from './envelope.js';

const $ = (id) => document.getElementById(id);
const h = (tag, props = {}, ...children) => {
  const e = Object.assign(document.createElement(tag), props);
  for (const c of children) e.append(c);
  return e;
};

const link = new PedalLink();
const state = new PedalState();
const livePlayer = new LivePlayer();

// Every change to the settings also goes to live listening, if it's on, so you hear what the pedal would do
const mirror = (cmd) => livePlayer.queue(cmd);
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
    if (b.dataset.tab === 'env') drawEnvCurves();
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
    if (r.ok) { state.apply(cmd); mirror(cmd); }
    else if (!show) log(`${cmd}: ${r.error}`, 'err');
    return r;
  }
  if (show) log('> ' + cmd, 'tx');
  const error = state.apply(cmd);
  if (!error) mirror(cmd);
  if (show) log(error ? 'err ' + error : 'ok (offline model)', error ? 'err' : '');
  return { ok: !error, error };
}

// Parameter changes from sliders and knobs: the model changes at once, the pedal gets the latest value of
// each parameter (or range route) as fast as it can take it
const pending = new Map();  // key -> the latest command for it
const touched = new Map();  // id -> time of the last change made here; '@set' echoes are ignored for a moment
let flushing = false;

function setParam(id, value) {
  const p = state.byId.get(id);
  p.value = Math.min(p.max, Math.max(p.min, value));
  touched.set(id, performance.now());
  state.changed('param:' + id);
  mirror(`set ${id} ${fmt(p.value)}`);
  queueCommand('set ' + id, `set ${id} ${fmt(p.value)}`);
}

// New ends for range route i, already in the model
function setRange(i) {
  const r = state.routes[i];
  const cmd = `range ${i} ${fmt(r.lo)} ${fmt(r.hi)}`;
  mirror(cmd);
  queueCommand('range ' + i, cmd);
}

function queueCommand(key, cmd) {
  if (!link.connected) return;
  pending.set(key, cmd);
  if (!flushing) flush();
}

async function flush() {
  flushing = true;
  while (pending.size) {
    const [key, cmd] = pending.entries().next().value;
    pending.delete(key);
    const r = await link.command(cmd, { quiet: true });
    if (!r.ok) log(`${cmd}: ${r.error}`, 'err');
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
      SOURCES.forEach((s, i) => { if (w[i + 1] !== undefined) state.sources[s] = +w[i + 1]; });
      refreshPedal();
      showLfos();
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
      mirror(`set ${p.id} ${w[2]}`);
      break;
    }
    case 'eff':
      showModulated(w[1], +w[2]);
      break;
    case 'env':  // "@env <loudest dB since the last line> <env1> <stage1> <env2> <stage2>"
      scope.push(performance.now(), +w[1], [+w[2], +w[4]]);
      envStages[0] = +w[3];
      envStages[1] = +w[5];
      envFeed('the pedal, a point per 50 ms');
      break;
    case 'tempo':
      state.bpm = +w[1];
      state.changed('bpm');
      mirror(`bpm ${w[1]}`);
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

// No pedal: the model plays the switch's routes, and live listening gets the same press
function offlineSwitch(src, value) {
  const done = state.switchSource(src, value);
  mirror(`source ${src} ${value}`);
  if (done.includes('tap')) mirror(`bpm ${fmt(state.bpm)}`);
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
        offlineSwitch(src, position / 2);
      }
    },
    async footswitch(i, down) {
      const src = 'fs' + (i + 1);
      refreshPedal();
      if (link.connected) await send(`source ${src} ${down ? 1 : 0}`);
      else offlineSwitch(src, down ? 1 : 0);
    },
  });
  refreshPedal();
}

// ---- Parameters panel ----

const rows = new Map();  // id -> {update()}

const isLfo = (module) => /^lfo[A-D]$/.test(module);

// Each module's class, from the chain's source ('static Lpf bass("bass");'), so a renamed module shows what it is
let moduleClasses = { chain: '', map: new Map() };
async function loadModuleClasses(chain) {
  if (!chain || moduleClasses.chain === chain) return;
  moduleClasses = { chain, map: new Map() };
  try {
    const c = await api('chain?name=' + encodeURIComponent(chain));
    for (const m of (c.source ?? '').matchAll(/static\s+(\w+)\s+\w+\s*\(\s*"(\w+)"/g)) moduleClasses.map.set(m[2], m[1]);
    buildParams();
  } catch { /* Not one of the helper's chains */ }
}

function buildParams() {
  const root = $('params');
  root.innerHTML = '';
  rows.clear();
  const groups = [...state.modules()];
  const lfos = groups.filter(([m]) => isLfo(m));
  const leds = groups.filter(([m]) => m === 'led');
  modDots.clear();
  for (const [module, params] of groups.filter(([m]) => !isLfo(m) && m !== 'led' && !['env1', 'env2', 'detect'].includes(m))) root.append(moduleBox(module, params));
  if (lfos.length) {
    root.append(h('h2', { className: 'section-title', textContent: 'LFOs' }),
      h('p', { className: 'hint', textContent: 'Press ~ on a parameter to sweep it with a free LFO, or add a route (mode range: from-to).' }));
    for (const [module, params] of lfos) root.append(moduleBox(module, params));
  }
  if (hasEnvelopes()) {
    const go = h('button', { textContent: 'Envelope tab' });
    go.addEventListener('click', () => document.querySelector('.tab[data-tab=env]').click());
    root.append(h('h2', { className: 'section-title', textContent: 'Input envelope' }),
      h('p', { className: 'hint' }, 'Two envelopes sweep parameters when you play (env1, env2, via ~). Trigger levels and shapes: ', go));
  }
  if (leds.length) root.append(h('h2', { className: 'section-title', textContent: 'LEDs' }));
  for (const [module, params] of leds) root.append(moduleBox(module, params));
  buildEnvelope();
  for (const id of rows.keys()) rows.get(id).update();
  showLfos();
}

// Which module boxes are open, kept across rebuilds and visits. Default: effects open, LFOs open when used,
// LEDs shut.
const OPEN_KEY = 'pedal.openModules';
const openModules = new Map(Object.entries(JSON.parse(localStorage.getItem(OPEN_KEY) || '{}')));

function moduleBox(module, params) {
  const lfo = isLfo(module);
  const box = h('details', { className: 'module' });
  const key = `${state.chain}/${module}`;
  box.open = openModules.get(key) ?? (lfo ? state.routesFrom(module).length > 0 : module !== 'led');
  box.addEventListener('toggle', () => {
    openModules.set(key, box.open);
    localStorage.setItem(OPEN_KEY, JSON.stringify(Object.fromEntries(openModules)));
  });
  const on = params.find((p) => p.key === 'on');
  const head = h('summary', { className: 'module-head' });
  if (on) {
    const cb = h('input', { type: 'checkbox', className: 'onoff', title: `${module}.on` });
    cb.addEventListener('change', () => setParam(on.id, cb.checked ? 1 : 0));
    head.append(cb);
    rows.set(on.id, { update: () => { cb.checked = on.value >= 0.5; } });
  }
  head.append(h('h3', { textContent: module }));
  const cls = moduleClasses.map.get(module);
  if (cls && cls.toLowerCase() !== module.toLowerCase()) head.append(h('span', { className: 'hint module-cls', textContent: cls }));
  if (lfo) {
    const meter = h('span', { className: 'lfo-meter', title: 'Where the LFO is now' }, h('span'));
    meter.dataset.lfo = module;
    const targets = state.routesFrom(module).map((r) => r.dest).join(', ');
    head.append(meter, h('span', { className: 'hint', textContent: targets ? '→ ' + targets : 'not routed' }));
  }
  box.append(head);
  for (const p of params) if (p !== on) box.append(paramRow(p));
  return box;
}

// LFO meters: from the pedal's @src, or from live listening
function showLfos() {
  for (const m of document.querySelectorAll('.lfo-meter')) {
    const v = state.sources[m.dataset.lfo] ?? 0;
    m.firstChild.style.left = `${(v + 1) * 50}%`;
  }
}

// A swept parameter's current value: a dot on its slider, hidden when updates stop
const modDots = new Map();  // id -> [{dot, timer}]: a parameter can have a slider in Play and in Envelope
function addModDot(id, dot) {
  if (!modDots.has(id)) modDots.set(id, []);
  modDots.get(id).push({ dot, timer: 0 });
}
function showModulated(id, value) {
  const p = state.byId.get(id);
  if (!p) return;
  for (const md of modDots.get(id) ?? []) {
    md.dot.style.display = 'block';
    md.dot.style.left = `${toPos(p, value) * 100}%`;
    clearTimeout(md.timer);
    md.timer = setTimeout(() => { md.dot.style.display = 'none'; }, 600);
  }
}

const freeLfo = () => ['lfoA', 'lfoB', 'lfoC', 'lfoD'].find((l) => !state.routesFrom(l).length);

// Sweeps a parameter with src (an LFO: 15 % of its travel either side of where it is; the envelope: from where it
// is, 30 % of its travel towards the far end)
function addSweep(p, src) {
  if (!src) { log('all four LFOs are in use', 'err'); return; }
  const pos = toPos(p, p.value);
  let lo, hi;
  if (src.startsWith('env')) {
    lo = p.value;
    hi = fromPos(p, pos <= 0.7 ? pos + 0.3 : pos - 0.3);
  } else {
    lo = fromPos(p, Math.max(0, pos - 0.15));
    hi = fromPos(p, Math.min(1, pos + 0.15));
  }
  setRoutes([...state.routes, { src, dest: p.id, amount: 1, mode: 'range', lo, hi }]);
}

// The ~ button's menu: a free LFO or the input envelope
let openMenu = null;
function closeMenu() { openMenu?.remove(); openMenu = null; }
document.addEventListener('pointerdown', (e) => { if (openMenu && !openMenu.contains(e.target)) closeMenu(); });
function sweepMenu(btn, p) {
  closeMenu();
  const free = freeLfo();
  const item = (text, fn, disabled = false) => {
    const b = h('button', { textContent: text, disabled });
    b.addEventListener('click', () => { closeMenu(); fn(); });
    return b;
  };
  const hasEnv = hasEnvelopes();
  openMenu = h('div', { className: 'menu' },
    item(free ? `LFO (${free})` : 'LFO: all four in use', () => addSweep(p, free), !free),
    item(hasEnv ? 'Envelope 1 (env1)' : 'Envelopes: not in this firmware', () => addSweep(p, 'env1'), !hasEnv),
    item('Envelope 2 (env2)', () => addSweep(p, 'env2'), !hasEnv));
  const b = btn.getBoundingClientRect();
  openMenu.style.left = `${b.right + window.scrollX - 190}px`;
  openMenu.style.top = `${b.bottom + window.scrollY + 2}px`;
  openMenu.style.width = '190px';
  document.body.append(openMenu);
}

// The speed a synced LFO runs at (Hz), or null when it isn't synced. "1/4" is a beat, "4/1" four bars,
// "T" a triplet.
function syncedHz(module) {
  const s = state.byId.get(module + '.sync');
  if (!s || Math.round(s.value) === s.min) return null;
  const m = s.labels?.[Math.round(s.value - s.min)]?.match(/^(\d+)\/(\d+)(T?)$/);
  if (!m) return null;
  const beats = (4 * m[1]) / m[2] * (m[3] ? 2 / 3 : 1);
  return state.bpm / 60 / beats;
}

// A change made in the parameters panel. LFOs: picking a sync moves the rate to the speed it gives (and turning
// sync off keeps that speed); moving the rate turns sync off.
function setFromPanel(p, v) {
  if (isLfo(p.module) && p.key === 'sync') {
    const before = syncedHz(p.module);
    setParam(p.id, v);
    const hz = syncedHz(p.module) ?? before;
    if (hz !== null) setParam(`${p.module}.rate`, hz);
    return;
  }
  if (isLfo(p.module) && p.key === 'rate' && syncedHz(p.module) !== null) setParam(`${p.module}.sync`, 0);
  setParam(p.id, v);
}

function paramRow(p) {
  const routes = state.routesTo(p.id);
  const name = h('span', { className: 'pname', textContent: p.name, title: p.id });
  for (const r of routes) name.append(h('span', { className: 'badge', textContent: r.src + (r.mode === 'offset' || r.mode === 'range' ? '~' : '') }));
  let control, update;
  const value = h('input', { className: 'pval', spellcheck: false });
  const set = (v) => setFromPanel(p, v);
  value.addEventListener('change', () => {
    const v = state.parseValue(p, value.value.trim().split(' ')[0]);
    if (v !== null) set(v);
    else update();
  });
  value.addEventListener('focus', () => value.select());

  const sweep = state.sweepOf(p.id);
  if (sweep >= 0 && state.routes[sweep].mode === 'range' && !p.labels) {
    ({ control, update } = rangeRow(p, sweep, value));
  } else if (p.labels) {
    control = h('select');
    p.labels.forEach((l, i) => control.append(h('option', { value: p.min + i, textContent: l })));
    control.addEventListener('change', () => set(+control.value));
    update = () => { control.value = Math.round(p.value); value.value = fmt(p.value); };
  } else {
    control = h('input', { type: 'range', min: 0, max: 1000, step: 1 });
    const slider = control;
    control.addEventListener('input', (e) => set(fromPos(p, e.target.value / 1000)));
    control.addEventListener('dblclick', () => set(p.def));
    control.title = `${p.id}: ${fmt(p.min)}..${fmt(p.max)} ${p.unit}, default ${fmt(p.def)} (double-click)`;
    update = () => {
      // A synced LFO's rate shows the speed the tempo gives it
      const synced = p.key === 'rate' && isLfo(p.module) ? syncedHz(p.module) : null;
      const v = synced === null ? p.value : Math.min(p.max, Math.max(p.min, synced));
      slider.value = Math.round(toPos(p, v) * 1000);
      if (document.activeElement !== value) value.value = display(p, v);
    };
    const dot = h('span', { className: 'mod-dot' });
    addModDot(p.id, dot);
    control = h('div', { className: 'slider-wrap' }, control, dot);
  }
  const lfoBtn = h('button', {
    className: 'lfo-btn' + (sweep >= 0 ? ' on' : ''), textContent: '~',
    title: sweep >= 0 ? `Swept by ${state.routes[sweep].src}: click to stop` : 'Sweep with an LFO or the input envelope',
  });
  lfoBtn.addEventListener('click', () => {
    if (sweep >= 0) setRoutes(state.routes.filter((_, j) => j !== sweep));
    else sweepMenu(lfoBtn, p);
  });
  const noSweep = (p.module.startsWith('lfo') && p.key !== 'rate') || ['env1', 'env2', 'detect'].includes(p.module);
  const row = h('div', { className: 'param' }, name, control, value, noSweep ? h('span') : lfoBtn);
  rows.set(p.id, { update });
  return row;
}

// A parameter swept by range route i: two handles, where the sweep starts (the LFO at -1) and ends (at +1).
// The parameter's own value doesn't count while it's swept, so this replaces its slider.
function rangeRow(p, i, value) {
  const r = state.routes[i];
  const bipolar = isLfo(r.src);
  const lo = h('span', { className: 'h lo', title: `${r.src} at ${bipolar ? '-1' : '0'}` });
  const hi = h('span', { className: 'h hi', title: `${r.src} at ${bipolar ? '+1' : '1'}` });
  const fill = h('div', { className: 'fill' });
  const dot = h('span', { className: 'mod-dot' });
  addModDot(p.id, dot);
  const el = h('div', { className: 'range2', title: `${p.id} swept by ${r.src} (route ${i}): drag the ends` },
    h('div', { className: 'track' }), fill, lo, hi, dot);
  const update = () => {
    const a = toPos(p, r.lo), b = toPos(p, r.hi);
    lo.style.left = `${a * 100}%`;
    hi.style.left = `${b * 100}%`;
    fill.style.left = `${Math.min(a, b) * 100}%`;
    fill.style.width = `${Math.abs(b - a) * 100}%`;
    if (document.activeElement !== value) value.value = `${fmt(r.lo)} – ${fmt(r.hi)}`;
  };
  value.title = `From – to (${p.unit || 'value'})`;
  value.addEventListener('change', (e) => {
    const [a, b] = value.value.trim().split(/\s*[–:]\s*|\s+/).map((t) => state.parseValue(p, t));
    if (a != null && b != null) { r.lo = a; r.hi = b; setRange(i); state.changed('routes'); } else update();
    e.stopImmediatePropagation();  // paramRow's handler would read this as one value
  }, { capture: true });

  const posAt = (e) => {
    const b = el.getBoundingClientRect();
    return Math.min(1, Math.max(0, (e.clientX - b.left) / b.width));
  };
  let which = null;
  const move = (e) => {
    if (!which) return;
    r[which] = fromPos(p, posAt(e));
    update();
    setRange(i);
  };
  el.addEventListener('pointerdown', (e) => {
    const x = posAt(e);
    which = e.target === lo ? 'lo' : e.target === hi ? 'hi'
      : Math.abs(x - toPos(p, r.lo)) <= Math.abs(x - toPos(p, r.hi)) ? 'lo' : 'hi';
    (which === 'lo' ? lo : hi).classList.add('drag');
    try { el.setPointerCapture(e.pointerId); } catch { /* synthetic pointer */ }
    move(e);
    e.preventDefault();
  });
  el.addEventListener('pointermove', move);
  const end = () => {
    if (!which) return;
    lo.classList.remove('drag');
    hi.classList.remove('drag');
    which = null;
    state.changed('routes');  // The routes table shows the new ends
  };
  el.addEventListener('pointerup', end);
  el.addEventListener('pointercancel', end);
  return { control: el, update };
}

// ---- Envelope tab ----

const ENVS = ['env1', 'env2'];
const STAGES = ['idle', 'attack', 'hold', 'release'];
const envParam = (env, key) => state.byId.get(`${env}.${key}`);
const hasEnvelopes = () => state.byId.has('env1.level');
const scope = new EnvScope($('env-scope'), {
  layers: () => (hasEnvelopes()
    ? ENVS.map((e) => ({ level: envParam(e, 'level').value, rearm: envParam(e, 'rearm').value, active: true }))
    : []),
  onLevel: (i, db) => setParam(`${ENVS[i]}.level`, db),
});
const envStages = [0, 0];
const envCurves = [];

function envFeed(text) {
  if ($('env-source').textContent !== text) $('env-source').textContent = text;
}

function drawEnvCurves() {
  if (!hasEnvelopes() || !$('tab-env').classList.contains('active')) return;
  envCurves.forEach((canvas, i) => {
    const v = (k) => envParam(ENVS[i], k).value;
    drawCurve(canvas, { attack: v('attack'), hold: v('hold'), release: v('release'), peak: v('peak'), holdEnd: v('holdend'),
      aCurve: Math.round(v('acurve')), rCurve: Math.round(v('rcurve')) }, ENV_COLORS[i].line, true);
  });
}

function buildEnvelope() {
  for (const id of ['env-global', 'env-layers', 'env-routes']) $(id).innerHTML = '';
  envCurves.length = 0;
  if (!hasEnvelopes()) {
    $('env-global').append(h('p', { className: 'hint', textContent: 'This chain\'s firmware has no input envelopes: rebuild it.' }));
    return;
  }
  $('env-global').append(paramRow(state.byId.get('detect.window')),
    h('p', { className: 'hint', textContent: 'Shared by both envelopes: shorter reacts faster.' }));
  ENVS.forEach((env, i) => {
    const canvas = h('canvas');
    envCurves.push(canvas);
    const card = h('div', { className: 'panel env-layer' },
      h('div', { className: 'panel-head' }, h('h3', { textContent: `Envelope ${i + 1}` }),
        h('span', { className: 'hint', textContent: `${env}: attack to peak, hold sliding to hold end, release` })),
      canvas);
    card.style.setProperty('--layer', ENV_COLORS[i].line);
    // Trigger, then the shape in the order it runs
    for (const k of ['level', 'rearm', 'mode', 'retrig', 'attack', 'acurve', 'peak', 'hold', 'holdend', 'release', 'rcurve']) {
      card.append(paramRow(envParam(env, k)));
    }
    $('env-layers').append(card);
  });

  // Routes from the envelopes: a two-handle slider each, ⇄ to invert, ✕ to remove
  state.routes.forEach((r, i) => {
    const e = ENVS.indexOf(r.src);
    if (e < 0) return;
    const p = state.byId.get(r.dest);
    if (!p) return;
    let control;
    const value = h('input', { className: 'pval', spellcheck: false });
    if (r.mode === 'range') {
      const made = rangeRow(p, i, value);
      control = made.control;
      made.update();
    } else {
      control = h('span', { className: 'hint', textContent: `${r.mode} ${fmt(r.amount)}` });
    }
    const swap = h('button', { textContent: '⇄', title: 'Invert: swap the ends', disabled: r.mode !== 'range' });
    swap.addEventListener('click', () => { [r.lo, r.hi] = [r.hi, r.lo]; setRange(i); state.changed('routes'); });
    const del = h('button', { textContent: '✕', title: 'Remove this route' });
    del.addEventListener('click', () => setRoutes(state.routes.filter((_, j) => j !== i)));
    const name = h('span', { className: 'pname', textContent: r.dest, title: `${r.src} → ${p.name}` });
    name.style.borderLeft = `3px solid ${ENV_COLORS[e].line}`;
    name.style.paddingLeft = '5px';
    $('env-routes').append(h('div', { className: 'env-route' }, name, control, value, swap, del));
  });
  if (!ENVS.some((e) => state.routesFrom(e).length)) $('env-routes').append(h('p', { className: 'hint', textContent: 'Nothing routed yet.' }));
  const dest = $('env-dest');
  dest.innerHTML = '';
  for (const p of state.params) {
    if (['env1', 'env2', 'detect'].includes(p.module) || p.labels || p.id.startsWith('led.') || state.sweepOf(p.id) >= 0) continue;
    dest.append(h('option', { value: p.id, textContent: p.id }));
  }
  drawEnvCurves();
}

$('env-route-add').addEventListener('click', () => {
  const p = state.byId.get($('env-dest').value);
  if (p) addSweep(p, $('env-src').value);
});
$('env-freeze').addEventListener('change', (e) => { scope.frozen = e.target.checked; });
// Show or hide each envelope on the graph (remembered)
const ENV_SHOWN_KEY = 'pedal.envShown';
scope.shown = JSON.parse(localStorage.getItem(ENV_SHOWN_KEY) || '[true,true]');
[1, 2].forEach((n) => {
  const box = $(`env-show-${n}`);
  box.checked = scope.shown[n - 1];
  box.addEventListener('change', () => {
    scope.shown[n - 1] = box.checked;
    localStorage.setItem(ENV_SHOWN_KEY, JSON.stringify(scope.shown));
  });
});
$('env-span').addEventListener('change', (e) => { scope.span = +e.target.value; });

(function envLoop() {
  if ($('tab-env').classList.contains('active')) {
    scope.draw();
    const { peak, last } = scope.stats();
    const db = (v) => (v > -120 ? `${v.toFixed(1)} dB` : '–');
    $('env-readout').textContent = last
      ? `now ${db(last.lvl)} · loudest (3 s) ${db(peak)} · ` +
        ENVS.map((e, i) => `${e} ${last.env[i].toFixed(2)} ${STAGES[envStages[i]] ?? ''}`).join(' · ')
      : '';
  }
  requestAnimationFrame(envLoop);
})();

// ---- Routes panel ----

function buildRoutes() {
  const table = $('routes');
  table.innerHTML = '';
  const dests = state.params.map((p) => p.id);
  state.routes.forEach((r, i) => {
    if (r.dest === 'tempo.tap') return;  // In the Tap tempo panel
    const src = h('select');
    SOURCES.forEach((s) => src.append(h('option', { value: s, textContent: s })));
    src.value = r.src;
    const dest = h('select');
    dests.forEach((d) => dest.append(h('option', { value: d, textContent: d })));
    dest.value = r.dest;
    const amount = h('input', { type: 'number', step: 0.05, min: -1, max: 1, value: r.amount });
    const pd = state.byId.get(r.dest);
    const lo = h('input', { value: r.mode === 'range' ? fmt(r.lo) : '', title: 'From (the LFO at -1, a knob at 0)', spellcheck: false });
    const hi = h('input', { value: r.mode === 'range' ? fmt(r.hi) : '', title: 'To (the LFO at +1, a knob at 1)', spellcheck: false });
    const mode = h('select');
    MODES.forEach((m) => mode.append(h('option', { value: m, textContent: m })));
    mode.value = r.mode;
    const del = h('button', { textContent: '✕', title: 'Remove this route' });

    const edit = () => {
      const routes = state.routes.map((x) => ({ ...x }));
      routes[i] = { src: src.value, dest: dest.value, amount: +amount.value || 0, mode: mode.value };
      if (routes[i].dest === 'tempo.tap') routes[i].mode = 'trigger';
      if (routes[i].mode === 'range') {
        const p = state.byId.get(routes[i].dest);
        if (!p) { routes[i].mode = 'trigger'; } else if (r.mode === 'range' && r.dest === routes[i].dest) {
          routes[i].lo = state.parseValue(p, lo.value) ?? r.lo;
          routes[i].hi = state.parseValue(p, hi.value) ?? r.hi;
        } else {
          // Newly a range: 15 % of the travel either side of the current value
          const pos = toPos(p, p.value);
          routes[i].lo = fromPos(p, Math.max(0, pos - 0.15));
          routes[i].hi = fromPos(p, Math.min(1, pos + 0.15));
        }
      }
      setRoutes(routes);
    };
    for (const c of [src, dest, amount, mode, lo, hi]) c.addEventListener('change', edit);
    const amountCell = r.mode === 'range' ? h('td', { className: 'amt range', title: pd ? pd.unit : '' }, lo, hi) : h('td', { className: 'amt' }, amount);
    del.addEventListener('click', () => setRoutes(state.routes.filter((_, j) => j !== i)));
    table.append(h('tr', {},
      h('td', { className: 'idx', textContent: i }), h('td', {}, src), h('td', {}, dest),
      amountCell, h('td', {}, mode), h('td', { className: 'del' }, del)));
  });
  const tapSrc = $('tap-src');
  tapSrc.innerHTML = '';
  for (const s of ['none', 'fs1', 'fs2', 'tog1', 'tog2']) tapSrc.append(h('option', { value: s, textContent: s }));
  tapSrc.value = state.routes.find((r) => r.dest === 'tempo.tap')?.src ?? 'none';
  $('mode-fs1').value = state.modes.fs1;
  $('mode-fs2').value = state.modes.fs2;
  $('exp-heel').value = state.exprange[0];
  $('exp-toe').value = state.exprange[1];
}

// Replaces the whole route table: simplest way to keep the pedal's indices and the page's the same
async function setRoutes(routes) {
  const swept = new Map();  // dest -> route: one offset/range route per parameter, as on the pedal
  for (const r of routes) {
    if (r.mode !== 'offset' && r.mode !== 'range') continue;
    const other = swept.get(r.dest);
    if (other) {
      log(`${r.dest} can't have two sweeps (${other.src} and ${r.src}): one LFO/range per parameter`, 'err');
      state.changed('routes');  // Put the table back
      return;
    }
    swept.set(r.dest, r);
  }
  await send('unroute all');
  for (const r of routes) await send(routeCommand(r));
  state.changed('routes');
}

$('route-add').addEventListener('click', () => {
  if (state.routes.length >= 16) { log('the route table is full (16)', 'err'); return; }
  const used = new Set(state.routes.map((r) => r.src));
  const src = SOURCES.find((s) => s.startsWith('knob') && !used.has(s)) ?? 'knob1';
  const dest = state.params.find((p) => !p.id.startsWith('led.') && p.key !== 'on')?.id;
  if (!dest) return;
  setRoutes([...state.routes, { src, dest, amount: 1, mode: 'abs' }]);
});
$('route-unknobs').addEventListener('click', () => setRoutes(state.routes.filter((r) => !r.src.startsWith('knob'))));
$('mode-fs1').addEventListener('change', (e) => send(`mode fs1 ${e.target.value}`));
$('mode-fs2').addEventListener('change', (e) => send(`mode fs2 ${e.target.value}`));
const expChanged = () => send(`exprange ${$('exp-heel').value} ${$('exp-toe').value}`);
$('exp-heel').addEventListener('change', expChanged);
$('exp-toe').addEventListener('change', expChanged);
$('bpm').addEventListener('change', (e) => send(`bpm ${e.target.value}`));

// ---- Tap tempo ----

$('tap-src').addEventListener('change', (e) => {
  const others = state.routes.filter((r) => r.dest !== 'tempo.tap');
  setRoutes(e.target.value === 'none' ? others : [...others, { src: e.target.value, dest: 'tempo.tap', amount: 1, mode: 'trigger' }]);
});

// Taps in the page: the average of the last few intervals; a pause of 2 s starts again
let taps = [];
let beatOrigin = performance.now();
function tap() {
  const now = performance.now();
  if (taps.length && now - taps[taps.length - 1] > 2000) taps = [];
  taps = [...taps, now].slice(-5);
  beatOrigin = now;
  if (taps.length < 2) return;
  const ms = (taps[taps.length - 1] - taps[0]) / (taps.length - 1);
  send(`bpm ${Math.round(Math.min(300, Math.max(20, 60000 / ms)) * 10) / 10}`);
}
$('tap').addEventListener('pointerdown', tap);
document.addEventListener('keydown', (e) => {
  if ((e.key === 't' || e.key === 'T') && !e.repeat && !['INPUT', 'TEXTAREA', 'SELECT'].includes(document.activeElement?.tagName)
      && $('tab-play').classList.contains('active')) tap();
});
// The beat light: the page's own clock at the current BPM, restarted by a tap
(function beat() {
  const phase = (((performance.now() - beatOrigin) * state.bpm) / 60000) % 1;
  $('beat').classList.toggle('on', phase < 0.15);
  requestAnimationFrame(beat);
})();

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
  if (what === 'all' || what === 'routes' || what.startsWith('range:')) {
    // Several route commands in a row: rebuild once, after the last
    if (!rebuildQueued) {
      rebuildQueued = true;
      queueMicrotask(() => { rebuildQueued = false; buildRoutes(); buildParams(); loadModuleClasses(state.chain); });
    }
  } else if (what.startsWith('param:')) {
    const id = what.slice(6);
    rows.get(id)?.update();
    if (/^env[12]\./.test(id)) drawEnvCurves();
    if (id.endsWith('.sync')) rows.get(id.replace(/sync$/, 'rate'))?.update();
  } else if (what === 'bpm') {
    for (const l of ['lfoA', 'lfoB', 'lfoC', 'lfoD']) rows.get(l + '.rate')?.update();
  }
  $('status-chain').textContent = state.chain ? `chain: ${state.chain}${state.live ? '' : ' (offline)'}` : '';
  showRenderWhat();
  if (what === 'all' && livePlayer.running && livePlayer.chain !== state.chain) startListening();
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
  for (const id of ['offline-chain']) {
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
    box.append(h('p', { className: 'hint', textContent: 'Double-click a module to name it, e.g. two filters "bass" and "treble". Its parameters will be "<name>.<param>", grouped under that name in Play.' }));
    return;
  }
  if (n.cls) {
    const m = modules.find((x) => x.cls === n.cls);
    const name = h('input', { value: n.name, spellcheck: false, id: 'node-name', title: 'Lowercase letters, digits and _, up to 12' });
    name.addEventListener('change', () => editor.rename(n.id, name.value.trim()));
    name.addEventListener('keydown', (e) => { if (e.key === 'Enter') name.blur(); });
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
editor.addEventListener('rename', () => { const f = $('node-name'); f?.focus(); f?.select(); });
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
      if (livePlayer.running) startListening();
    });
    li.addEventListener('dblclick', () => doRender());
    ul.append(li);
  }
}
$('sample-search').addEventListener('input', () => { clearTimeout(searchTimer); searchTimer = setTimeout(searchSamples, 200); });

// What to play: a generator or the chosen sample (Render tab), for rendering and live listening
function currentInput() {
  const src = document.querySelector('input[name=render-src]:checked').value;
  if (src === 'sample') {
    if (!chosenSample) throw new Error('pick a sample in the Render tab');
    return 'sample:' + chosenSample;
  }
  const kind = $('gen-kind').value;
  return `gen:${kind}` + (kind === 'pluck' || kind === 'sine' ? `:${$('gen-freq').value}` : '');
}

function showRenderWhat() {
  $('render-what').textContent = state.chain
    ? `Chain '${state.chain}' with the Play tab's settings${state.live ? ' (from the pedal)' : ''}.` : '';
}

async function doRender() {
  const chain = state.chain;
  const msg = $('render-msg');
  msg.classList.remove('err');
  try {
    const input = currentInput();
    const at = $('render-events').value.split('\n').map((l) => l.trim()).filter(Boolean).map((l) => {
      const m = l.match(/^([\d.]+)\s+(.+)$/);
      if (!m) throw new Error(`event '${l}': seconds, then a command`);
      return [+m[1], m[2]];
    });
    msg.textContent = 'rendering…';
    const r = await api('render', {
      chain, input, commands: state.dump(), at, len: +$('gen-len').value, tail: +$('render-tail').value,
    });
    if (!r.ok) throw new Error((r.err || r.error || 'render failed').trim());
    await livePlayer.stop();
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
$('play').addEventListener('click', () => {
  if (player.playing) { player.stop(); return; }
  livePlayer.stop();
  player.play();
});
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

// ---- Live listening ----

async function startListening() {
  player.stop();
  $('listen').textContent = '… starting';
  try {
    await livePlayer.start(state.chain, currentInput(), state.dump());
  } catch (e) {
    log('listen: ' + e.message, 'err');
    $('listen').textContent = '🎧 Listen';
  }
}

$('listen').addEventListener('click', () => (livePlayer.running ? livePlayer.stop() : startListening()));
livePlayer.addEventListener('state', () => {
  $('listen').textContent = livePlayer.running ? '■ Listening' : '🎧 Listen';
  $('listen').classList.toggle('on', livePlayer.running);
});
livePlayer.addEventListener('error', (e) => log('listen: ' + e.detail, 'err'));
// "lfo a b c d id=value ...": move the LFO meters and the dots on swept parameters (when no pedal reports them)
livePlayer.addEventListener('status', (e) => {
  if (link.connected) return;
  const w = e.detail.split(' ');
  if (w[0] !== 'lfo') return;
  ['lfoA', 'lfoB', 'lfoC', 'lfoD'].forEach((l, i) => { state.sources[l] = +w[i + 1]; });
  showLfos();
  for (const kv of w.slice(5)) {
    const [id, v] = kv.split('=');
    if (id === 'env1' || id === 'env2') state.sources[id] = +v;
    else if (id === 'stage1' || id === 'stage2') envStages[+id.slice(5) - 1] = +v;
    else if (id === 'trace') {
      const [step, l, ...envText] = v.split(':');
      const lvls = l.split(',').map(Number), envs = envText.map((t) => t.split(',').map(Number));
      scope.pushTrace(performance.now(), (lvls.length * step * 1000) / livePlayer.rate, lvls, envs);
      envFeed('live listening, a point per ms');
    } else showModulated(id, +v);
  }
});
const listenAB = (which) => {
  livePlayer.select(which);
  $('listen-dry').classList.toggle('on', which === 'dry');
  $('listen-wet').classList.toggle('on', which === 'wet');
};
$('listen-dry').addEventListener('click', () => listenAB('dry'));
$('listen-wet').addEventListener('click', () => listenAB('wet'));
$('listen-volume').addEventListener('input', (e) => livePlayer.setVolume(+e.target.value));
// A new input: start again with it
for (const id of ['gen-kind', 'gen-freq']) $(id).addEventListener('change', () => { if (livePlayer.running) startListening(); });
document.querySelectorAll('input[name=render-src]').forEach((r) => r.addEventListener('change', () => { if (livePlayer.running) startListening(); }));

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
  searchSamples();
  $('chain-new').click();
  if (!PedalLink.supported()) log('No Web Serial in this browser: offline only. Chrome or Edge can connect to the pedal.', 'info');
  else log('Offline: showing the flinch chain. "Connect pedal" to control the pedal over USB.', 'info');
}

start();
