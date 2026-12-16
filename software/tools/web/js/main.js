// The web app: ties the pedal link, the state model and the views together.
//
// With a pedal connected, every change is sent as a command and the pedal's `watch` stream keeps the page
// up to date. Without one, the page works on a model of a chain (filled by the helper running the same
// firmware code on the PC), so presets can be made and rendered with no hardware.

import { PedalLink } from './serial.js';
import { flashStm32 } from './stm32boot.js';
import { PedalState, SOURCES, splitDest, PRESS_MODES, toPos, fromPos, fmt, display, routeCommand, hasEnds, controlPos, controlFor } from './state.js';
import { PedalView } from './pedalview.js';
import { GraphEditor } from './grapheditor.js';
import { check, generate, parseSetup, parseEnvelope, chainExtras, missingSources, pitchVoices, FOLLOWS_PITCH, TEMPLATES } from './chaingen.js';
import { ABPlayer, fitLength, levels, spectrum, drawWave, drawSpectrum } from './audio.js';
import { EnvScope, drawCurve, ENV_COLORS } from './envelope.js';
import { noteName, noteHz, chordName, frameAt, drawKeyboard, drawFretboard, drawTuner, renderRoll, drawRoll, INSTRUMENTS } from './pitch.js';
import { Session, MODES, HARDWARE, hardwareName } from './session.js';
import { chainKey, parseCommands, writeCommands, isTriggerLine, isTriggerKey, isShapeKey, presetLines, shapeOf, applyShape, splitEnvelopeFile,
  fileName, parseChain, writeChain, startupLines, TRIGGER_KEYS, validFolder } from './files.js';
import { Library, BrowserStore, FolderStore, rememberFolder, rememberedFolder, canPickFolder } from './folder.js';

const $ = (id) => document.getElementById(id);
const h = (tag, props = {}, ...children) => {
  const e = Object.assign(document.createElement(tag), props);
  for (const c of children) e.append(c);
  return e;
};

const link = new PedalLink();
const state = new PedalState();
// Samples Mode's sound, the top bar's ▶: the chosen input through the chain, rendered by the server ("Playing" below)
const player = new ABPlayer();
const rendering = { on: false, id: 0, abort: null, timer: 0 };  // id: the latest request; an older one gives up
let renderResult = null;  // What the waveform shows: {buffers, specs, input, sample, single, key, urls, trace}

// Something that may change the sound: while it plays, it's rendered again (if it did change) and carries on
function soundChanged() {
  if (session.mode !== 'samples' || !(player.playing || rendering.on)) return;
  clearTimeout(rendering.timer);
  rendering.timer = setTimeout(playInput, 250);
}
let view = null;
let chains = [];   // [{name, generated, envelope}]
let envelopes = [];  // Envelope file names (app/envelopes/<name>.cpp)
let modules = [];  // Module catalogue from the helper
// The helper runs as a website for many people (serve.py --hosted): no virtual pedal or PC benchmark, and the
// firmware is downloaded to flash rather than flashed by the helper (it can't reach this computer's pedal)
let hosted = false;

const FLASH_HINT = 'flash it with STM32CubeProgrammer (USB DFU or ST-LINK)';

// Hosted, with the pedal connected: the chain's firmware flashed over the same serial port, through ST's
// bootloader (js/stm32boot.js). say(text) reports the progress. Reconnects to the pedal afterwards.
async function serialFlash(chain, say) {
  const r = await fetch(`/api/firmware?chain=${encodeURIComponent(chain)}&format=bin`);
  if (!r.ok) throw new Error((await r.json().catch(() => ({}))).error || 'no firmware');
  const image = new Uint8Array(await r.arrayBuffer());
  const port = link.port;
  const reply = await link.command('bootloader', { timeout: 2000 });
  if (!reply.ok) {
    throw new Error(`the pedal didn't start its bootloader (${reply.error}): its firmware is older than this page. `
      + `Flash it once with STM32CubeProgrammer (Build + download with the pedal disconnected), then this works`);
  }
  await link.disconnect();
  await new Promise((res) => setTimeout(res, 300));  // The reset
  let last = '';
  await flashStm32(port, image, (what, f) => {
    const text = `${what} ${Math.round(f * 100)}%`;
    if (text !== last) { last = text; say(text); }
  });
  await new Promise((res) => setTimeout(res, 1500));  // The new firmware starting
  try {
    await link.connect(port);
    setOnline(true);
    await sync();
  } catch (e) {
    log(`flashed, but not connected again (${e.message}): Connect pedal`, 'info');
  }
}

// A build's firmware into the user's folder (builds/<chain>.hex and .bin). False without a folder
async function saveBuild(chain) {
  if (!lib.binary) return false;
  try {
    for (const fmt of ['hex', 'bin']) {
      const r = await fetch(`/api/firmware?chain=${encodeURIComponent(chain)}&format=${fmt}`);
      if (!r.ok) throw new Error((await r.json().catch(() => ({}))).error || 'no firmware');
      await lib.writeFile('builds', `${chain}.${fmt}`, await r.blob());
    }
    return true;
  } catch (e) {
    log(`build not saved in ${lib.where}: ${e.message}`, 'err');
    return false;
  }
}

// Hosted: the chain's firmware, built if needed, downloaded as pedal-<chain>.hex
function downloadFirmware(chain) {
  const a = h('a', { href: `/api/firmware?chain=${encodeURIComponent(chain)}&format=hex`, download: `pedal-${chain}.hex` });
  document.body.append(a);
  a.click();
  a.remove();
}

// ---- Helper API ----

async function api(path, body) {
  // A request naming one of the user's chains: the server gets the chain first (it keeps none of their files)
  const chain = body?.chain ?? new URLSearchParams(path.split('?')[1] ?? '').get('chain');
  if (chain && path !== 'chain-cache') await toServer(chain);
  const r = await fetch('/api/' + path, body === undefined ? {} : {
    method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body),
  });
  const data = await r.json();
  if (!r.ok && data.error) throw new Error(data.error);
  return data;
}

// ---- Session: the mode, the hardware, the steps (WORKFLOW.md) ----

const SESSION_KEY = 'pedal.session';
const session = new Session();
try { session.restore(JSON.parse(localStorage.getItem(SESSION_KEY) || 'null')); } catch { /* a fresh start */ }
session.onChange(() => {
  localStorage.setItem(SESSION_KEY, JSON.stringify(session));
  showSession();
  showEnvStatus();
  soundChanged();  // A chain saved
});

// The user's files: their folder, or this browser's storage until they choose one (start() sets it up)
let builtins = {};
let lib = new Library(new BrowserStore(), builtins);
let folderWaiting = null;  // A folder chosen on an earlier visit: the browser wants a click to allow it again

// Save / Don't save / Cancel: 'save', 'discard' or 'cancel'
function ask(text) {
  $('ask-text').textContent = text;
  $('ask').hidden = false;
  return new Promise((res) => {
    for (const b of $('ask').querySelectorAll('button')) {
      b.onclick = () => { $('ask').hidden = true; res(b.dataset.a); };
    }
  });
}

// Before something that would lose unsaved work (WORKFLOW.md, "Unsaved changes"): asks, saves what the user
// says to. True to go on
async function keepWork(action, lose = session.wouldLose(action)) {
  if (!lose.length) return true;
  const a = await ask(`Save ${unsavedText(lose)} first? Unsaved changes are lost otherwise.`);
  if (a === 'cancel') return false;
  if (a === 'discard') {
    // The chain on screen stops counting as changed, so the next chain replaces it (otherwise the editor
    // keeps it, and the old chain stays on screen)
    if (lose.some((u) => u.kind === 'chain')) { session.discardChainEdits(); editing.dirty = false; }
    return true;
  }
  for (const u of lose) {
    const ok = u.kind === 'preset' ? await savePreset() : u.kind === 'trigger' ? await saveTrigger() : Boolean(await saveChain());
    if (!ok) return false;
  }
  return true;
}

// "chain mine and the new preset": what unsaved() lists, in words
const unsavedText = (list) => list.map((u) => (u.name.startsWith('the new') ? u.name : `${u.kind} ${u.name}`)).join(' and ');

// ---- The folder ----

function showFolder() {
  const b = $('folder-btn');
  b.textContent = folderWaiting ? `📁 ${folderWaiting.name}: allow…` : `📁 ${lib.where}`;
  b.classList.toggle('ask', Boolean(folderWaiting));
  b.title = folderWaiting ? 'The browser needs your OK to use this folder again: click'
    : lib.store instanceof FolderStore ? `Your files are in the folder ${lib.where}: click to choose another`
      : 'Your files are kept in this browser: click to choose a folder on your computer for them';
  $('landing-folder').textContent = lib.store instanceof FolderStore ? `📁 ${lib.where}` : '📁 Choose your pedals folder…';
}

// Use a folder: what was kept in this browser is copied into it (never over its own files)
async function useFolder(handle) {
  const next = new Library(new FolderStore(handle), builtins);
  if (lib.store instanceof BrowserStore) {
    const copied = await lib.copyTo(next);
    if (copied.length) log(`copied ${copied.length} files from this browser into ${handle.name}`, 'info');
  }
  lib = next;
  folderWaiting = null;
  session.folderName = handle.name;
  session.changed();
  await rememberFolder(handle).catch(() => {});
  showFolder();
  sentChains.clear();
  await refreshUserChains();
  buildTriggerList();
  buildPresets();
  buildParams();
  searchSamples();
}

async function chooseFolder() {
  if (folderWaiting) {
    if ((await folderWaiting.requestPermission({ mode: 'readwrite' })) === 'granted') await useFolder(folderWaiting);
    return;
  }
  if (!canPickFolder()) { log('This browser can\'t open a folder: Chrome or Edge can. Your files stay in this browser.', 'err'); return; }
  if (!(await keepWork('folder'))) return;
  let handle;
  try { handle = await window.showDirectoryPicker({ id: 'pedals', mode: 'readwrite' }); } catch { return; }
  await useFolder(handle);
}
$('folder-btn').addEventListener('click', chooseFolder);
$('landing-folder').addEventListener('click', chooseFolder);

// Built in, read-only: the triggers and shapes in the repository's envelope files
async function loadBuiltins() {
  const trigger = {}, envshape = {};
  for (const n of envelopes) {
    try {
      const e = await api('envelope?name=' + encodeURIComponent(n));
      const split = splitEnvelopeFile(e.lines);
      trigger[n] = writeCommands({ name: n }, split.trigger);
      for (const [k, lines] of Object.entries(split.shapes)) envshape[`${n}_env${k}`] = writeCommands({ name: `${n}, envelope ${k}` }, lines);
    } catch { /* not this one */ }
  }
  return { trigger, envshape };
}

// Loading a preset, an envelope file or the pedal's state: changes that aren't the user's
let applying = 0;
async function applyingDo(fn) {
  applying++;
  try { return await fn(); } finally { applying--; }
}

// The screens (the tabs), and the page each shows
const SCREENS = { chain: 'tab-chain', pitch: 'tab-pitch', triggers: 'tab-env', preset: 'tab-play', input: 'tab-render' };
let screen = 'chain';
let lastStep = 'chain';  // The step to go back to when the Sample Selector is closed
function showScreen(name, { force = false } = {}) {
  const why = name === 'preset' && !force ? session.blocked('preset') : null;
  if (why) { log(why, 'err'); return; }
  if (name === 'input' && session.mode !== 'samples') name = 'preset';
  screen = name;
  const page = SCREENS[name];
  document.querySelectorAll('.tab-page').forEach((p) => p.classList.toggle('active', p.id === page));
  document.querySelectorAll('.step').forEach((b) => b.classList.toggle('active', b.dataset.screen === name));
  $('sample-selector').classList.toggle('on', name === 'input');
  if (name !== 'input') lastStep = name;
  if (name !== 'chain') $('module-panel').hidden = true;
  if (page === 'tab-render') redrawPlots();
  if (page === 'tab-env') drawEnvCurves();
  if (page === 'tab-pitch') showPitchTab();
}
for (const b of document.querySelectorAll('.step')) {
  b.addEventListener('click', () => showScreen(b.dataset.screen));
  b.addEventListener('keydown', (e) => { if (e.key === 'Enter' && e.target === b) showScreen(b.dataset.screen); });
}
// The Sample Selector (top bar, Samples mode): opens the input screen; pressed again, back to the step before
$('step-why').addEventListener('click', () => { if ($('step-why').textContent) showScreen('chain'); });
$('sample-selector').addEventListener('click', () => showScreen(screen === 'input' ? lastStep : 'input', { force: true }));

const STATE_TEXT = { 'needs-build': 'needs build', built: 'built', 'needs-flash': 'needs Build + flash', 'on-pedal': 'on the pedal' };
const STATE_ABOUT = {
  'needs-build': 'The chain as shown isn\'t built yet: it builds by itself when you press ▶ (a few seconds)',
  built: 'What you hear is this chain as shown',
  'needs-flash': 'The pedal doesn\'t run this chain as shown: Build + flash puts it there',
  'on-pedal': 'The pedal runs this chain as shown',
};
let shownMode;
// Each screen follows the mode (WORKFLOW.md, "Modes"): set once when it changes
function modeShown(m) {
  lockPitchToMode(m);
  showSampleName();
  showPedalBadge();
  if (m === 'live') detectPedal();
}

function showSession() {
  const m = session.mode;
  for (const k of Object.keys(MODES)) document.body.classList.toggle('m-' + k, m === k);
  $('mode-btn').textContent = m ? `${MODES[m].label} ▾` : 'Choose a mode';
  if (m !== shownMode) { shownMode = m; modeShown(m); }
  $('hw-select').value = session.hardware ?? '';
  // ① Chain
  const cs = session.chainState;
  const st = $('step-chain-state');
  st.textContent = [session.chainDirty ? '● unsaved' : '', STATE_TEXT[cs] ?? ''].filter(Boolean).join(' · ');
  st.className = `step-state ${session.chainDirty ? 'dirty' : cs ?? ''}`;
  st.title = [session.chainDirty ? 'Changes not saved to the chain file yet' : '', STATE_ABOUT[cs] ?? ''].filter(Boolean).join('. ');
  // ② Preset
  const p = session.preset;
  $('step-preset-name').textContent = p ? (presetList.find((x) => x.name === p.name)?.display || p.name || 'new') : 'start-up';
  $('step-preset-name').title = p ? '' : 'The settings the chain starts with: no preset loaded';
  $('step-preset-state').textContent = p?.dirty ? '● unsaved' : '';
  $('step-preset-state').className = 'step-state' + (p?.dirty ? ' dirty' : '');
  const why = session.blocked('preset');
  $('step-preset').classList.toggle('blocked', Boolean(why));
  $('step-preset').title = why || 'The sound: every setting here changes live';
  $('step-triggers-state').textContent = session.trigger?.dirty ? '●' : '';
  $('step-triggers-state').className = 'step-state' + (session.trigger?.dirty ? ' dirty' : '');
  // Warnings: a preset made for another chain; live changes the pedal won't start with
  const warn = session.presetWarning;
  $('preset-warning').hidden = !warn;
  $('preset-warning').textContent = warn ? `⚠ ${warn}. Save it to keep it for this chain.` : '';
  const lost = session.lostAtPowerOff();
  $('step-why').textContent = lost.length ? '⚠ Reflash to keep' : '';
  $('step-why').title = lost.length ? `The pedal plays these changes now, but forgets them when it's switched off: ${lost.join('; ')}. `
    + 'Save them, then Build + flash (Chain screen) to make the pedal start with them. Click to go there' : '';
  $('chain-flash').disabled = Boolean(session.blocked('flash'));
  $('chain-flash').title = session.blocked('flash') || (hosted
    ? (link.connected && !link.virtual ? 'Build the firmware and flash it over the pedal\'s serial port (ST\'s bootloader)'
      : `No pedal connected: build the firmware and download it as a .hex file, ${FLASH_HINT}`)
    : 'Build the firmware and flash it through the ST-LINK');
  $('chain-flash').textContent = hosted && !(link.connected && !link.virtual) ? 'Build + download' : 'Build + flash';
}

// The hardware, in the header: decides the CPU budget
for (const k of Object.keys(HARDWARE)) $('hw-select').append(h('option', { value: k, textContent: hardwareName(k) }));
$('hw-select').addEventListener('change', (e) => {
  session.setHardware(e.target.value);
  editor.draw(); buildPalette(); showInspector();
});

// ---- Landing page: how to hear the pedal, and which pedal it's for ----

let landingPick = {};
function openLanding() {
  landingPick = { mode: session.mode, hardware: session.hardware };
  const cards = $('mode-cards');
  cards.innerHTML = '';
  for (const [k, m] of Object.entries(MODES)) {
    const problem = session.modeProblem(k);
    const card = h('button', { className: 'card' + (landingPick.mode === k ? ' on' : ''), disabled: Boolean(problem) },
      h('b', { textContent: m.label }), h('span', { textContent: `“${m.for}”` }),
      h('span', { className: 'hint', textContent: `Sound from ${m.sound}. Needs ${m.needs}.` }));
    if (problem) card.append(h('span', { className: 'why', textContent: problem }));
    card.addEventListener('click', () => { landingPick.mode = k; openLandingCards(); });
    card.dataset.mode = k;
    cards.append(card);
  }
  const hw = $('hw-cards');
  hw.innerHTML = '';
  for (const [k, v] of Object.entries(HARDWARE)) {
    const card = h('button', { className: 'card' + (landingPick.hardware === k ? ' on' : '') },
      h('b', { textContent: `GuitarPedal ${v.label}` }), h('span', { className: 'hint', textContent: TARGETS[k].about }));
    card.dataset.hw = k;
    card.addEventListener('click', () => { landingPick.hardware = k; openLandingCards(); });
    hw.append(card);
  }
  $('landing-cancel').hidden = !session.ready;
  openLandingCards();
  $('landing').hidden = false;
}
function openLandingCards() {
  for (const c of $('mode-cards').children) c.classList.toggle('on', c.dataset.mode === landingPick.mode);
  for (const c of $('hw-cards').children) c.classList.toggle('on', c.dataset.hw === landingPick.hardware);
  $('landing-go').disabled = !landingPick.mode || !landingPick.hardware;
  $('landing-msg').textContent = !landingPick.mode ? 'Pick how you\'ll hear it.' : !landingPick.hardware ? 'Pick the pedal.' : '';
}
$('mode-btn').addEventListener('click', openLanding);
$('landing-cancel').addEventListener('click', () => { $('landing').hidden = true; });
$('landing-go').addEventListener('click', async () => {
  $('landing').hidden = true;
  const changed = landingPick.mode !== session.mode;
  session.setHardware(landingPick.hardware);
  if (changed) await setMode(landingPick.mode);
  editor.draw(); buildPalette(); showInspector();
  if (changed) enterMode(session.mode);
});

// A mode just chosen: what it plays through. Virtual Pedal: the audio interface; Samples: the Sample Selector;
// Live Pedal: look for the pedal (and connect if the browser was allowed its port before)
function enterMode(mode) {
  if (mode === 'virtual' && !link.virtual) openVirtual();
  else if (mode === 'samples') showScreen('input', { force: true });
  else if (mode === 'live') detectPedal();
}

// A new mode: stop what the old one had running (the pedal's connection, the virtual pedal, listening)
async function setMode(mode) {
  if (link.connected && (mode !== 'virtual' || !link.virtual) && (mode !== 'live' || link.virtual)) await link.disconnect();
  if (mode !== 'samples') stopPlaying();
  session.setMode(mode);
  if (screen === 'input' && mode !== 'samples') showScreen('preset');
}

// ---- Messages: errors and news pop up in the corner; everything goes to the browser's console too ----

function log(text, cls = '') {
  conAppend(text, cls);
  if (cls === 'ev') return;
  (cls === 'err' ? console.warn : console.log)(text);
  if (cls !== 'err' && cls !== 'info') return;
  const el = h('div', { className: cls, textContent: text });
  $('toasts').append(el);
  while ($('toasts').childNodes.length > 4) $('toasts').firstChild.remove();
  setTimeout(() => el.classList.add('fade'), cls === 'err' ? 7000 : 3500);
  setTimeout(() => el.remove(), cls === 'err' ? 7500 : 4000);
}

link.addEventListener('log', (e) => {
  const { dir, text, quiet } = e.detail;
  if (dir !== 'tx') console.debug(text);
  if (quiet && !$('con-app').checked) return;
  conAppend(dir === 'tx' ? '> ' + text : text, (dir === 'tx' ? 'tx' : text.startsWith('err') ? 'err' : 'rx') + (quiet ? ' app' : ''));
});

// ---- Console: the left pane's other view. Type commands to the pedal (or the offline model), read its replies ----

const CON_MAX = 3000;  // Lines kept
function conAppend(text, cls = '') {
  const out = $('con-log');
  if (!out || (cls === 'ev' && !$('con-events').checked)) return;
  const atEnd = out.scrollTop + out.clientHeight >= out.scrollHeight - 4;
  out.append(h('div', { className: cls, textContent: text }));
  while (out.childNodes.length > CON_MAX) out.firstChild.remove();
  if (atEnd) out.scrollTop = out.scrollHeight;
}

function showLeftView(which) {
  $('pedal-col').classList.toggle('console', which === 'console');
  for (const b of $('left-view').children) b.classList.toggle('on', b.dataset.view === which);
  localStorage.setItem('pedal.leftView', which);
  if (which === 'console') { $('con-log').scrollTop = $('con-log').scrollHeight; $('con-input').focus(); }
}
for (const b of $('left-view').children) b.addEventListener('click', () => showLeftView(b.dataset.view));
showLeftView(localStorage.getItem('pedal.leftView') || 'pedal');

// Offline there's no pedal to ask: the model answers what it can
async function conRun(cmd) {
  cmd = cmd.trim();
  if (!cmd) return;
  if (link.connected) { await send(cmd, { log: true }); return; }
  const w = cmd.toLowerCase().split(/\s+/);
  conAppend('> ' + cmd, 'tx');
  if (['status', 'dump'].includes(w[0])) { for (const l of state.dump()) conAppend(l, 'rx'); conAppend('ok (offline model)', 'info'); return; }
  if (w[0] === 'routes') { for (const l of state.dump().filter((l) => l.startsWith('route '))) conAppend(l, 'rx'); conAppend('ok (offline model)', 'info'); return; }
  if (['cpu', 'help', 'list', 'sources', 'watch', 'get'].includes(w[0])) { conAppend(`'${w[0]}' needs the pedal: connect it first`, 'info'); return; }
  const known = ['set', 'route', 'unroute', 'range', 'bpm', 'duty', 'mode', 'exprange', 'source', 'chain', 'longpress', 'doubletap'];
  if (!known.includes(w[0]) && !w[0].includes('.')) { conAppend(`err unknown command '${w[0]}'`, 'err'); return; }
  const error = state.apply(cmd);
  if (!error) soundChanged();
  conAppend(error ? 'err ' + error : 'ok (offline model)', error ? 'err' : 'info');
}

const conHistory = JSON.parse(localStorage.getItem('pedal.conHistory') || '[]');
let conAt = conHistory.length;
$('con-form').addEventListener('submit', async (e) => {
  e.preventDefault();
  const cmd = $('con-input').value.trim();
  $('con-input').value = '';
  if (!cmd) return;
  if (conHistory[conHistory.length - 1] !== cmd) conHistory.push(cmd);
  conHistory.splice(0, Math.max(0, conHistory.length - 100));
  localStorage.setItem('pedal.conHistory', JSON.stringify(conHistory));
  conAt = conHistory.length;
  await conRun(cmd);
});
$('con-input').addEventListener('keydown', (e) => {
  if (e.key !== 'ArrowUp' && e.key !== 'ArrowDown') return;
  e.preventDefault();
  conAt = Math.max(0, Math.min(conHistory.length, conAt + (e.key === 'ArrowUp' ? -1 : 1)));
  $('con-input').value = conHistory[conAt] ?? '';
});
$('con-status').addEventListener('click', async () => { await conRun('cpu'); await conRun('status'); });
$('con-routes').addEventListener('click', () => conRun('routes'));
$('con-sources').addEventListener('click', () => conRun('sources'));
$('con-help').addEventListener('click', () => conRun('help'));
$('con-clear').addEventListener('click', () => { $('con-log').innerHTML = ''; });

// ---- Sending changes ----

// Runs a command on the pedal (and mirrors it in the model), or on the model alone when offline
async function send(cmd, { log: show = false } = {}) {
  if (link.connected) {
    const r = await link.command(cmd, { quiet: !show });
    if (r.ok) { state.apply(cmd); soundChanged(); }
    else if (!show) log(`${cmd}: ${r.error}`, 'err');
    return r;
  }
  if (show) log('> ' + cmd, 'tx');
  const error = state.apply(cmd);
  if (!error) soundChanged();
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
  soundChanged();
  queueCommand('set ' + id, `set ${id} ${fmt(p.value)}`);
}

// New ends for range route i, already in the model
function setRange(i) {
  const r = state.routes[i];
  const cmd = `range ${i} ${fmt(r.lo)} ${fmt(r.hi)}`;
  soundChanged();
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
  if (!list.ok || !dump.ok) { log('could not read the pedal state', 'err'); return false; }
  state.reset();
  state.live = true;
  state.loadList(list.lines);
  syncSources();
  state.loadDump(dump.lines);
  await link.command('watch on', { quiet: true });
  if (state.chain === chainPick.offPedal) chainPick.offPedal = '';  // Flashed: the pedal runs it now
  if (link.virtual) savedChainBuilt();
  else session.pedalConnected(state.chain);
  log(`pedal: chain '${state.chain}', ${state.params.length} parameters, ${state.routes.length} routes`, 'info');
  return true;
}

// ---- Read from pedal: back to what the pedal has, after too much fiddling ----
// Every change already goes to the pedal as it's made, so what it has to give back is what it starts with at
// power-up (the firmware's "startup" command): its start-up triggers or preset. For the Chain and Pitch
// Detection tabs: the chain it runs (pitch detection is part of it), opened again from its file.

// The pedal's start-up preset and triggers, by name: from the chain's file, when the chain it runs is the one open
function pedalStartup() {
  const s = session.chain?.name === state.chain ? session.chain.startup : null;
  return { preset: s?.preset ?? '', trigger: s?.trigger || state.envelope || '' };
}
const READ_WHAT = { trigger: 'triggers', preset: 'preset', chain: 'chain', pitch: 'chain' };
async function readFromPedal(kind) {
  if (!link.connected) { log('Read from pedal: connect the pedal (Live Pedal Mode) or turn the virtual pedal on', 'err'); return; }
  const start = pedalStartup();
  if (kind === 'chain' || kind === 'pitch') {
    const name = state.chain;
    const other = shownChain() !== name;
    const lose = session.unsaved().filter((u) => u.kind === 'chain');
    if (lose.length) {
      if (!(await keepWork('chain', lose))) return;
    } else if (other && !confirm(`Open '${name}', the chain the pedal runs? '${shownChain()}' closes (it's saved).`)) return;
    session.discardChainEdits();
    editing.dirty = false;
    chainPick.offPedal = '';
    await openInEditor(name);
    buildChainList();
    showChainSettings();
    showPedalChainNote();
    log(`opened '${name}', the chain the pedal runs` + (session.chainState === 'needs-flash' ? ': as saved, which may not be what was flashed' : ''), 'info');
    return;
  }
  const cur = kind === 'trigger' ? session.trigger : session.preset;
  const startName = kind === 'trigger' ? start.trigger : start.preset;
  const lose = session.unsaved().filter((u) => u.kind === kind);
  if (lose.length) {
    if (!(await keepWork(kind, lose))) return;
  } else if (cur && cur.name !== startName
    && !confirm(`Go back to the pedal's start-up ${READ_WHAT[kind]} (${startName || (kind === 'trigger' ? 'its defaults' : "the chain's own settings")})? `
      + `'${cur.name}' stays saved, but isn't what the pedal plays any more.`)) return;
  const r = await link.command(kind === 'trigger' ? 'startup triggers' : 'startup preset', { quiet: true });
  if (!r.ok) {
    log(`Read from pedal: ${r.error}` + (/unknown command/.test(r.error ?? '') ? ' (its firmware is older than this: Build + flash once)' : ''), 'err');
    return;
  }
  await applyingDo(async () => { await sync(); });
  if (kind === 'trigger') {
    if (startName) session.openTrigger({ name: startName, builtin: lib.isBuiltin('trigger', startName) });
    else session.trigger = null;
    showEnvelopeInfo();
  } else {
    if (startName) session.openPreset({ name: startName, builtin: lib.isBuiltin('preset', startName, state.chain), madeFor: state.chain });
    else session.closePreset();
    await setPresetBaseline();
  }
  session.changed();
  log(`the pedal's start-up ${READ_WHAT[kind]}` + (startName ? ` (${startName})` : '') + ': read back', 'info');
}
for (const kind of ['trigger', 'preset', 'chain', 'pitch']) $(`${kind}-frompedal`).addEventListener('click', () => readFromPedal(kind));

function setOnline(online) {
  document.body.classList.toggle('offline', !online);
  const virtual = online && link.virtual;
  $('connect').textContent = online ? (virtual ? 'Stop' : 'Disconnect') : 'Connect';
  $('connect').classList.toggle('online', online && !virtual);
  $('vconnect').classList.toggle('on', virtual);
  $('vconnect').textContent = virtual ? 'Virtual Pedal: ON' : 'Virtual Pedal: OFF';
  $('vconnect').title = virtual ? 'Click to stop the virtual pedal' : 'Click to start it: pick the audio interface';
  $('vconnect').disabled = online && !virtual;
  showPedalBadge();
  for (const b of document.querySelectorAll('.pedal-read')) b.disabled = !online;
  if (!online) detectPedal();
  // The Play tab looks the same as offline: the chain picker stays, and switches the virtual pedal's chain
  document.body.classList.toggle('virtual', virtual);
  if (!virtual) $('status-audio').textContent = '';
  // A connected pedal runs the chain flashed on it; another can still be opened to work on (pickChain)
  if (!online || virtual) chainPick.offPedal = '';
  buildChainList();
  // Connected, the Play tab works on the pedal itself: every change goes to it as it's made
  const real = online && !virtual;
  $('preset-load').textContent = real ? 'Send to pedal' : 'Load';
  $('preset-load').title = real ? "Send the preset's settings and routes to the pedal now (it keeps them until it's switched off)" : '';
  $('live-hint').textContent = real ? '● Live on the pedal: every change is sent as you make it.' : '';
}

$('connect').addEventListener('click', async () => {
  if (link.connected) { await link.disconnect(); return; }
  if (session.mode !== 'live') await setMode('live');
  await connectPedal();
});

// Live Pedal Mode: connects to the pedal's serial port (port: one the browser allowed before, so no prompt; none:
// the browser asks which, ST's devices only)
async function connectPedal(port = null) {
  if (!PedalLink.supported()) { log('This browser has no Web Serial: use Chrome or Edge.', 'err'); return false; }
  try {
    await link.connect(port);
  } catch (e) {
    if (e.name !== 'NotFoundError') log('not connected: ' + e.message, 'err');  // NotFoundError: nothing picked
    return false;
  }
  setOnline(true);
  conAppend('connected to the pedal', 'info');
  await sync();
  return true;
}

// Is the pedal plugged in? The helper lists the computer's USB devices for an ST-LINK (nothing is opened); the
// browser knows the serial ports it was allowed before. Checked every few seconds in Live Pedal Mode until
// connected. One allowed before connects by itself
const pedalSeen = { stlink: null, port: null };
const autoTried = new WeakSet();
let detecting = false;
async function detectPedal() {
  if (session.mode !== 'live' || link.connected || detecting) { showPedalBadge(); return; }
  detecting = true;
  try {
    let stlink = null;
    if (!hosted) { try { stlink = (await api('pedal/detect')).stlink ?? null; } catch { /* the helper is busy: next time */ } }
    let port = null;
    if (PedalLink.supported()) port = (await navigator.serial.getPorts()).find((p) => p.getInfo().usbVendorId === 0x0483) ?? null;
    pedalSeen.stlink = stlink ?? (port ? true : null);
    pedalSeen.port = port;
    if (port && stlink !== false && !link.connected && !autoTried.has(port) && session.mode === 'live') {
      autoTried.add(port);
      await connectPedal(port);
    }
  } finally {
    detecting = false;
    showPedalBadge();
  }
}
setInterval(() => { if (session.mode === 'live' && !link.connected && document.visibilityState === 'visible') detectPedal(); }, 4000);
if (PedalLink.supported()) {
  navigator.serial.addEventListener('connect', () => detectPedal());
  navigator.serial.addEventListener('disconnect', () => detectPedal());
}

function showPedalBadge() {
  const b = $('pedal-badge');
  const real = link.connected && !link.virtual;
  const seen = pedalSeen.stlink;
  b.classList.toggle('connected', real);
  b.classList.toggle('detected', !real && seen === true);
  b.textContent = real ? 'Pedal Connected' : seen ? 'Pedal Detected' : 'Pedal Not Detected';
  b.title = real ? 'Connected: every change goes to the pedal as you make it'
    : seen ? 'The pedal\'s ST-LINK is plugged in: Connect to work on it'
      : seen === false ? 'No ST-LINK on this computer\'s USB: plug the pedal in (checked every few seconds)'
        : 'This browser can\'t see USB devices it wasn\'t allowed: Connect to pick the pedal';
  $('connect').classList.toggle('primary', !real && seen === true);
}

link.addEventListener('close', async () => {
  if (restartingVirtual) return;  // Switching chains: it comes straight back
  const next = chainPick.offPedal || state.chain || 'flinch';  // Offline, every screen works on the chain on screen
  pitchLiveStop(false);
  pitchRecEnded();
  setOnline(false);
  session.pedalDisconnected();
  log('pedal disconnected: working offline', 'info');
  hwTouched.clear();
  await loadOffline(next);
});

// Unsolicited lines from the pedal: "@src ...", "@led a b", "@set id v", "@tempo 120 BPM", "@fs1 1"
link.addEventListener('event', (e) => {
  const line = e.detail;
  if (!line.startsWith('pitch')) log('@' + line, 'ev');  // Pitch lines come 100 a second
  const w = line.split(' ');
  switch (w[0]) {
    case 'src':
      SOURCES.forEach((s, i) => {
        if (w[i + 1] === undefined || performance.now() - (hwTouched.get(s) ?? -1e9) < 400) return;
        state.sources[s] = +w[i + 1];
      });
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
      break;
    }
    case 'eff':
      showModulated(w[1], +w[2]);
      break;
    case 'audio': {  // Virtual pedal: "@audio exclusive latency 6.7 ms underruns 0 drops 3 overflows 0 load 2%"
      const v = (k) => w[w.indexOf(k) + 1];
      const bad = +v('underruns') > 0;
      $('status-audio').textContent = `${v('latency')} ms${bad ? ` · ${v('underruns')} dropouts` : ''}`;
      $('status-audio').title = `Virtual pedal, ${w[1]} mode: ${v('latency')} ms from the interface's input to its output `
        + `through the PC (plus the interface's own converters). Dropouts (underruns): ${v('underruns')}; `
        + `skips to keep the latency down: ${v('drops')}; peak load ${v('load')}.`;
      $('status-audio').classList.toggle('warn', bad || w[1] === 'shared');
      break;
    }
    case 'env': {  // "@env <loudest dB since the last line> <env1> <stage1> <env2> <stage2> ...", one pair per envelope;
      // a stage plus 4 while the envelope's trigger is on
      const vals = [], ons = [];
      for (let i = 0; 2 * i + 3 < w.length; i++) {
        vals.push(+w[2 * i + 2]);
        envStages[i] = +w[2 * i + 3] & 3;
        ons.push(+w[2 * i + 3] >= 4);
        state.sources[`env${i + 1}`] = +w[2 * i + 2];
      }
      scope.push(performance.now(), +w[1], vals, ons);
      inputDb = +w[1];
      showLfos();
      envFeed('the pedal, a point per 50 ms');
      break;
    }
    case 'pitchinfo':  // Virtual pedal, live pitch: "@pitchinfo <rate> <window s> <hop s> <delay s> <ops/s>"
      pitchLiveInfo(w);
      break;
    case 'pitchrec':
      pitchRecEvent(w);
      break;
    case 'pitch':  // "@pitch <s> <dB> <held main> <n> <midi> <strength>... <n> <midi> <strength>..."
      pitchLiveFrame(w);
      break;
    case 'tempo':
      state.bpm = +w[1];
      state.changed('bpm');
      break;
    default:
      break;
  }
});

// ---- Offline model ----

// True if it loaded; if not, what was loaded stays
async function loadOffline(chain) {
  try {
    const info = await api('info?chain=' + encodeURIComponent(chain));
    if (!info.ok) { log(info.err || 'could not load the chain', 'err'); return false; }
    // The pedal connected while this loaded (it connects by itself as the page opens): what's on the pedal counts
    if (link.connected && !link.virtual) return false;
    const lines = info.out.split('\n');
    state.reset();
    state.loadList(lines);
    syncSources();
    state.loadDump(lines);
    return true;
  } catch (e) {
    log('helper: ' + e.message, 'err');
    return false;
  }
}

// The chain picker (the Chain screen's): every tab works on this chain. While another loads, the Chain screen
// says so instead of showing the old one; if it doesn't load, the old one comes back
const LAST_CHAIN_KEY = 'pedal.chain';
function chainLoading(name) {
  $('tab-chain').classList.toggle('loading', !!name);
  $('chain-loading').hidden = !name;
  $('chain-loading').textContent = name ? `Loading '${name}'… (building it first if it changed: the first time takes a minute)` : '';
  chainPick.loading = name || '';
  buildChainList();
}
// One switch at a time: Save before switching starts one (the chain saved), then the one picked follows. Two at
// once raced, and whichever finished last stayed on screen
let chainSwitching = Promise.resolve();
function selectChain(name, opts) {
  const run = chainSwitching.then(() => switchChain(name, opts));
  chainSwitching = run.catch(() => {});
  return run;
}
async function switchChain(name, { force = false } = {}) {
  if (!name || (name === state.chain && !force)) return false;
  if (link.connected && !link.virtual) return false;  // A connected pedal runs the chain flashed on it
  const prev = state.chain;
  // The triggers are the instrument's, not the chain's (WORKFLOW.md): the values in use, saved or not, stay
  const keep = session.trigger ? triggerLines() : [];
  chainLoading(name);
  let ok = false;
  try {
    ok = link.virtual ? await restartVirtual(name, prev) : await loadOffline(name);
    if (ok) await editorOpening;  // The chain editor shows the new one before the loading message goes
  } finally {
    chainLoading(null);
  }
  if (!ok && link.connected && !link.virtual) return false;
  if (!ok) {
    chainMsg(`'${name}' didn't load (see the log): still on '${prev}'`, true);
    showChain();
    return false;
  }
  localStorage.setItem(LAST_CHAIN_KEY, name);
  await applyingDo(async () => {
    for (const line of keep) if (state.byId.has(line.split(' ')[1])) await send(line);
  });
  return true;
}
// A chain clicked in the chain list. Once it's in, the list folds away and the chain's settings open
async function pickChain(want) {
  if (chainPick.loading || want === shownChain()) return;
  if (!(await keepWork('chain'))) return;
  if (link.connected && !link.virtual) {
    // The pedal keeps running its chain: this one opens to work on, and goes on the pedal with Build + flash.
    // The Preset and Triggers screens stay on the pedal's chain until then
    chainPick.offPedal = want === state.chain ? '' : want;
    await openInEditor(want);
    buildChainList();
    showChainSettings();
    return;
  }
  if (await selectChain(want)) showChainSettings();
}
// The chain the Chain screen shows: the one playing, or (a pedal connected) one opened to work on
const shownChain = () => chainPick.offPedal || state.chain;
function showChainSettings() {
  for (const d of document.querySelectorAll('#chain-sidebar .sb-sec')) {
    if (d.dataset.sec === 'select') d.open = false;
    if (d.dataset.sec === 'chain') d.open = true;
  }
}

// ---- The pedal picture ----

function shortName(dest) {
  if (dest === 'tempo.tap') return 'Tap tempo';
  if (dest === 'chain.on') return 'Effects on/off';
  if (dest.startsWith('led.')) return 'LED ' + dest.slice(4);
  const { id, part } = splitDest(dest);
  const name = state.byId.get(id)?.name ?? id;
  return part ? `${name} ${PART_NAMES[part]}` : name;
}
const PART_NAMES = { lo: 'min', hi: 'max', centre: 'centre', width: 'width' };

// A parameter with its module: "lpf.Q"
function fullName(dest) {
  const { id, part } = splitDest(dest);
  const p = state.byId.get(id);
  return p ? `${p.module}.${p.name}${part ? ' ' + PART_NAMES[part] : ''}` : dest;
}

// The envelopes' own settings: shown in their own boxes (Preset screen) and the Triggers screen
const isEnvModule = (module) => /^env\d$/.test(module);
const isEnvSetting = (p) => isEnvModule(p.module);

// The knob position at which an abs route puts its parameter at pos
const knobFor = (r, pos) => controlFor(state.byId.get(r.dest), r, pos);

// Virtual pedal: a knob or toggle moved in the page. It moves the virtual hardware; the pedal's app does the rest
// and its watch lines bring the parameters back. Value 0..1; for a toggle, hwValue is its position 0..2.
const hwTouched = new Map();  // control -> time it was last moved here; '@src' readings are ignored for a moment
function moveControl(src, value, hwValue = value) {
  state.sources[src] = value;
  hwTouched.set(src, performance.now());
  link.hw(src, hwValue);
  refreshPedal();
}

// What a knob's route has its parameter (or the part of a sweep) at, as text
function knobValue(r) {
  const p = state.target(r.dest);
  if (r.mode === 'abs') return display(p, p.value);
  const v = fromPos(p, controlPos(p, r, state.unit(r.src)));
  return splitDest(r.dest).part === 'width' ? `${Math.round(v * 100)}%` : display(p, v);
}

// Not the virtual pedal's: a knob turned in the picture sets every parameter it drives, each between its own ends, and
// moves what it sweeps
function turnKnob(src, pos) {
  state.sources[src] = pos;
  for (const r of state.absRoutes(src)) {
    const p = state.byId.get(r.dest);
    setParam(p.id, fromPos(p, controlPos(p, r, pos)));
  }
  if (state.routesFrom(src).some((r) => r.mode === 'range')) {
    // The pedal holds it there until its real knob is moved
    hwTouched.set(src, performance.now());
    soundChanged();
    queueCommand('source ' + src, `source ${src} ${fmt(pos)}`);
  }
  refreshPedal();
  showLfos();
}

function refreshPedal() {
  if (!view) return;
  for (let i = 0; i < 6; i++) {
    const src = 'knob' + (i + 1);
    const r = state.absRoute(src);
    const sweeps = state.routesFrom(src).filter((x) => x.mode === 'range');
    // What it drives: one value, or the names when there are several
    const all = [...state.absRoutes(src), ...sweeps];
    const label = all.length > 1 ? all.map((x) => shortName(x.dest)).join(' · ') : !all.length ? ''
      : `${shortName(all[0].dest)} ${knobValue(all[0])}`;
    if (link.virtual || (!r && sweeps.length)) {
      // A real knob: it stays where it was turned, and the parameter follows once it's picked up
      view.setKnob(i, state.sources[src], label, all.length > 0);
    } else if (r) {
      const p = state.byId.get(r.dest);
      view.setKnob(i, knobFor(r, toPos(p, p.value)), label, true);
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
    view.setLed(i, state.live ? state.leds[i] : state.ledOn(i + 1));
  }
  // The expression pedal: where it is, and what it drives
  if (document.activeElement !== $('exp')) $('exp').value = state.sources.exp;
  $('exp-value').textContent = `${Math.round(state.sources.exp * 100)}%`;
  const exp = state.routesFrom('exp').map((r) => shortName(r.dest));
  $('exp').title = exp.length ? `Expression pedal → ${exp.join(', ')}` : 'Expression pedal: not routed (⇢ on a parameter to route it)';
}

// With no pedal to report its LEDs: the one that flashes to the tempo
setInterval(() => {
  if (!view || state.live || !state.routes.some((r) => r.src === 'beat')) return;
  for (let i = 0; i < 2; i++) view.setLed(i, state.ledOn(i + 1));
}, 40);

// The expression slider beside the pedal: the virtual pedal's input, the pedal's "source exp", or the model
$('exp').addEventListener('input', async (e) => {
  const v = +e.target.value;
  if (link.virtual) { moveControl('exp', v); return; }
  state.sources.exp = v;
  hwTouched.set('exp', performance.now());
  if (link.connected) { refreshPedal(); queueCommand('source exp', `source exp ${fmt(v)}`); return; }
  // No pedal: what its abs routes would do, and the sound playing follows (its sweeps from exp)
  for (const r of state.routesFrom('exp')) {
    const p = state.byId.get(r.dest);
    if (r.mode === 'abs' && p) setParam(p.id, fromPos(p, controlPos(p, r, v)));
  }
  soundChanged();
  refreshPedal();
});

// No pedal: the model plays the switch's routes, and the sound playing is rendered with what they changed
function offlineSwitch(src, value) {
  state.switchSource(src, value);
  soundChanged();
}

async function makePedal() {
  const geometry = await (await fetch('img/geometry.json')).json();
  view = new PedalView($('pedal'), geometry, {
    knob(i, pos, final) {
      if (link.virtual) { moveControl('knob' + (i + 1), pos); return; }
      turnKnob('knob' + (i + 1), pos);
      void final;
    },
    knobReset(i) {
      const r = state.absRoute('knob' + (i + 1));
      if (link.virtual) {
        // Turn the knob to where the parameter's default is
        if (r) { const p = state.byId.get(r.dest); moveControl('knob' + (i + 1), knobFor(r, toPos(p, p.def))); }
        return;
      }
      if (r) { const p = state.byId.get(r.dest); turnKnob('knob' + (i + 1), knobFor(r, toPos(p, p.def))); }
    },
    async toggle(i, position) {
      const src = 'tog' + (i + 1);
      if (link.virtual) { moveControl(src, position / 2, position); return; }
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
      if (link.virtual) { link.hw(src, down ? 1 : 0); return; }
      if (link.connected) await send(`source ${src} ${down ? 1 : 0}`);
      else offlineSwitch(src, down ? 1 : 0);
    },
  });
  refreshPedal();
}

// ---- Parameters panel ----

const rows = new Map();  // id -> {update()}: every row showing that parameter (Play and Envelope)
function addRow(id, update) {
  const prev = rows.get(id);
  rows.set(id, { update: prev ? () => { prev.update(); update(); } : update });
}

const isLfo = (module) => /^lfo[A-H]$/.test(module);
const hasLfos = () => LFOS.length > 0 && state.byId.has(LFOS[0] + '.rate');
// The chain's LFOs and input envelopes (its `list`: "lfos 4", "envelopes 2"), kept up to date by syncSources
const LFOS = ['lfoA', 'lfoB', 'lfoC', 'lfoD'];
const ENVS = ['env1', 'env2'];
function syncSources() {
  LFOS.splice(0, LFOS.length, ...state.lfos());
  ENVS.splice(0, ENVS.length, ...state.envs());
  buildEnvShows();
  if (typeof buildPitchPresets === 'function' && pitchPresets.length) buildPitchPresets();
}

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
  const scroll = root.parentElement.scrollTop;  // A rebuild keeps the place
  root.innerHTML = '';
  rows.clear();
  modDots.clear();
  liveEnds.clear();
  const groups = [...state.modules()];
  const lfos = groups.filter(([m]) => isLfo(m));
  const leds = groups.filter(([m]) => m === 'led');
  // The effects: a card each, side by side, in the order they were dragged into (per chain), else the chain's
  const effects = groups.filter(([m]) => !isLfo(m) && m !== 'led' && !isEnvModule(m));
  const order = effectOrder()[state.chain] ?? [];
  const at = (m) => (m === 'chain' && !order.includes(m) ? -1 : order.includes(m) ? order.indexOf(m) : order.length + effects.findIndex(([x]) => x === m));
  effects.sort(([a], [b]) => at(a) - at(b));
  const grid = h('div', { className: 'effect-grid' }, ...effects.map(([module, params]) => effectCard(moduleBox(module, params), module)));
  root.append(grid);
  $('params-layout-reset').hidden = !order.length;
  if (hasEnvelopes()) root.append(h('h2', { className: 'section-title', textContent: 'Input envelope' }), envBox());
  if (lfos.length) {
    root.append(h('h2', { className: 'section-title', textContent: 'LFOs' }),
      h('div', { className: 'module-grid' }, ...lfos.map(([module, params]) => moduleBox(module, params))));
  }
  if (leds.length) {
    root.append(h('h2', { className: 'section-title', textContent: 'LEDs' }),
      h('div', { className: 'module-grid' }, ...leds.map(([module, params]) => moduleBox(module, params))));
  }
  buildEnvelope();
  for (const id of rows.keys()) rows.get(id).update();
  showLfos();
  root.parentElement.scrollTop = scroll;
}

// A bar that fills to a level (0..1), with a dot at its tip
function levelBar(color, title) {
  const fill = h('span', { className: 'fill' }), tip = h('span', { className: 'tip' });
  fill.style.background = color;
  tip.style.background = color;
  return h('span', { className: 'env-bar', title }, fill, tip);
}

// The input level as a bar (-80..0 dB), as the detector sees it, with each envelope's trigger level marked
const INPUT_FLOOR_DB = -80;
const dbPos = (db) => Math.min(1, Math.max(0, (db - INPUT_FLOOR_DB) / -INPUT_FLOOR_DB));
let inputDb = -120;  // The loudest level in the last report: the pedal's @env, or the sound playing

// The two envelopes, live, routed or not: on/off, a bar moving with each, its stage, and what it drives. Above
// them the input level, so you can see what makes them fire.
function envBox() {
  const box = h('div', { className: 'module env-box' });
  const input = levelBar('#4f8cff', 'The input level (RMS, -80..0 dB); the marks are the trigger levels');
  input.dataset.input = '1';
  ENVS.forEach((env, i) => {
    const mark = h('span', { className: 'mark' });
    mark.style.background = ENV_COLORS[i].line;
    mark.dataset.trigger = env;
    input.append(mark);
  });
  const db = h('span', { className: 'stage' });
  db.dataset.inputDb = '1';
  box.append(h('div', { className: 'env-live' }, h('span'), h('span', { textContent: 'Input' }), h('span'), input, db, h('span')));
  ENVS.forEach((env, i) => {
    const on = envParam(env, 'on');
    const cb = h('input', { type: 'checkbox', className: 'onoff', title: `${env}.on`, disabled: !on });
    if (on) cb.addEventListener('change', () => setParam(on.id, cb.checked ? 1 : 0));
    const meter = levelBar(ENV_COLORS[i].line, `${env} now (0 at rest, 1 at full)`);
    meter.dataset.env = env;
    const stage = h('span', { className: 'stage' });
    stage.dataset.envStage = i;
    const targets = state.routesFrom(env).map((r) => fullName(r.dest));
    const name = h('span', { textContent: `Envelope ${i + 1}` });
    name.style.color = ENV_COLORS[i].line;
    // What fires it: the preset's choice
    const src = envParam(env, 'source');
    const fire = h('select', { title: `${env}.source: what fires envelope ${i + 1}`, disabled: !src });
    for (const [v, text] of [['level', 'instrument'], ['exp', 'expression pedal']]) {
      fire.append(h('option', { value: v, textContent: text }));
    }
    // From before Trigger on: the instrument, level and delta. Offered only while it's chosen
    if (envLabel(env, 'source') === 'rise') fire.append(h('option', { value: 'rise', textContent: 'instrument, rise (old)' }));
    if (src) {
      fire.addEventListener('change', () => setParam(src.id, src.labels.indexOf(fire.value) + src.min));
      addRow(src.id, () => { fire.value = envLabel(env, 'source') === 'rise' ? 'rise' : envSource(env); showTriggerNote(); });
    }
    fire.value = envLabel(env, 'source') === 'rise' ? 'rise' : envSource(env);
    const row = h('div', { className: 'env-live' }, cb, name, fire, meter, stage,
      h('span', { className: 'targets', textContent: targets.length ? '→ ' + targets.join(', ') : 'not routed',
        title: targets.join(', ') }));
    const update = () => {
      const active = !on || on.value >= 0.5;
      cb.checked = active;
      row.classList.toggle('off', !active);
    };
    if (on) addRow(on.id, update);
    else update();
    box.append(row);
  });
  // The triggers are the instrument's: shown here, set in the Triggers screen
  // The triggers are the instrument's (the trigger file); the expression pedal's level is the preset's
  const cal = h('button', { textContent: 'Calibrate…' });
  cal.addEventListener('click', () => showScreen('triggers'));
  const noteText = h('span');
  function showTriggerNote() {
    const trig = ENVS.map((e, i) => {
      const l = envParam(e, 'level');
      if (!l) return '';
      const src = envSource(e), x = envParam(e, 'explevel');
      if (src === 'exp') return x ? `envelope ${i + 1} at ${Math.round(x.value * 100)}% of the pedal` : '';
      const m = envMeasure(e), d = envParam(e, 'dlevel');
      const by = state.routesTo(l.id)[0];
      const lv = by ? `by ${SHORT[by.src]}` : `at ${display(l, l.value)}`, dv = d ? `on a rise of ${display(d, d.value)}` : 'on a rise';
      return `envelope ${i + 1} ${m === 'delta' ? dv : m === 'level-or-delta' ? `${lv} or ${dv}`
        : m === 'level-and-delta' ? `${dv} ${lv}` : lv}`;
    }).filter(Boolean).join(', ');
    noteText.textContent = `Triggers: ${triggerName()}${trig ? ` (${trig})` : ''} `;
  }
  for (const e of ENVS) for (const k of ['level', 'dlevel', 'measure', 'explevel']) if (envParam(e, k)) addRow(`${e}.${k}`, showTriggerNote);
  showTriggerNote();
  box.append(h('p', { className: 'trigger-note' }, noteText, cal));
  box.append(h('div', { className: 'env-settings-grid' }, ...ENVS.map((e, i) => envSettingsBox(e, `Envelope ${i + 1}`))));
  return box;
}

// An envelope's (or the detector's) settings, folded away, each with its route: an LFO or a pedal control can
// sweep a setting (a knob on the trigger level, an LFO on the release). The values themselves are the envelope
// file's and are set in the Envelope tab; a route sweeps between its two ends and is kept in presets.
function envSettingsBox(module, title) {
  const params = state.params.filter((p) => p.module === module && (!isTriggerId(p.id) || p.key === 'level'));
  const routed = params.filter((p) => state.routesTo(p.id).length).length;
  const box = h('details', { className: 'module env-settings' });
  const key = `${state.chain}/${module}:settings`;
  box.open = openModules.get(key) ?? routed > 0;
  box.addEventListener('toggle', () => {
    openModules.set(key, box.open);
    localStorage.setItem(OPEN_KEY, JSON.stringify(Object.fromEntries(openModules)));
  });
  box.append(h('summary', { className: 'module-head' }, h('h3', { textContent: `${title} settings` }),
    h('span', { className: 'hint', textContent: routed ? `${routed} routed` : 'route LFOs and pedal controls to them' })));
  box.append(shapeRow(module));
  // What fires it first (on, source, the pedal's level), then its shape
  const order = ['on', 'source', 'explevel', 'level'];
  params.sort((a, b) => (order.indexOf(a.key) + 1 || 99) - (order.indexOf(b.key) + 1 || 99));
  box.append(h('div', { className: 'module-rows' }, ...params.map((p) => paramRow(p))));
  const level = rows.get(`${module}.level`) && state.routesTo(`${module}.level`).length === 0;
  if (level) {
    box.append(h('p', { className: 'hint', textContent: 'Trigger level: set here it\'s the instrument\'s, kept in the trigger file. '
      + 'Put a knob on it (⇢) to play it like a gate\'s threshold: that\'s kept in the preset.' }));
  }
  return box;
}

// The effect cards' order on the Preset screen, per chain: {chain: [module names]} (dragged by their handle)
const EFFECT_ORDER_KEY = 'pedal.effectOrder';
const effectOrder = () => { try { return JSON.parse(localStorage.getItem(EFFECT_ORDER_KEY) || '{}'); } catch { return {}; } };
function saveEffectOrder(order) {
  const all = effectOrder();
  if (order) all[state.chain] = order;
  else delete all[state.chain];
  localStorage.setItem(EFFECT_ORDER_KEY, JSON.stringify(all));
  $('params-layout-reset').hidden = !order;
}
$('params-layout-reset').addEventListener('click', () => { saveEffectOrder(null); buildParams(); });

let draggedCard = null;
// A module box as a card that can be dragged among the others by its handle. Only the handle starts a drag, so
// the sliders inside still slide
function effectCard(box, module) {
  box.classList.add('effect-card');
  box.dataset.module = module;
  const handle = h('span', { className: 'drag-handle', textContent: '⠿', title: 'Drag to move this card' });
  handle.addEventListener('pointerdown', () => { box.draggable = true; });
  handle.addEventListener('pointerup', () => { box.draggable = false; });  // A click, not a drag
  handle.addEventListener('click', (e) => e.preventDefault());  // Not a fold
  box.querySelector('summary').prepend(handle);
  box.addEventListener('dragstart', (e) => {
    draggedCard = box;
    box.classList.add('dragging');
    e.dataTransfer.effectAllowed = 'move';
    e.dataTransfer.setData('text/plain', module);
  });
  box.addEventListener('dragend', () => {
    box.draggable = false;
    box.classList.remove('dragging');
    draggedCard = null;
    saveEffectOrder([...box.parentElement.children].map((c) => c.dataset.module));
  });
  box.addEventListener('dragover', (e) => {
    if (!draggedCard || draggedCard === box) return;
    e.preventDefault();
    // The left half of a card: before it; the right half: after (the grid flows left to right, then down)
    const r = box.getBoundingClientRect();
    const before = e.clientX < r.left + r.width / 2;
    const ref = before ? box : box.nextSibling;
    if (ref !== draggedCard && draggedCard.nextSibling !== ref) box.parentElement.insertBefore(draggedCard, ref);
  });
  box.addEventListener('drop', (e) => e.preventDefault());
  return box;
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
    addRow(on.id, () => { cb.checked = on.value >= 0.5; });
  }
  head.append(h('h3', { textContent: module === 'chain' ? 'All effects' : module,
    title: module === 'chain' ? 'Around the whole chain. Guitar → triggers and envelopes measure it → Input gain → the effects, mixed with '
      + 'the signal before them (Mix: 1 is the effects alone) → Output gain. Off: the guitar passes through as it came, with neither gain' : '' }));
  const cls = moduleClasses.map.get(module);
  if (cls && cls.toLowerCase() !== module.toLowerCase()) head.append(h('span', { className: 'hint module-cls', textContent: cls }));
  if (on) head.append(routeChip(on, head));
  if (lfo) {
    const meter = h('span', { className: 'lfo-meter', title: 'Where the LFO is now' }, h('span'));
    meter.dataset.lfo = module;
    const targets = state.routesFrom(module).map((r) => r.dest).join(', ');
    head.append(meter, h('span', { className: 'hint', textContent: targets ? '→ ' + targets : 'not routed' }));
  }
  box.append(head);
  if (on && editingRoute === on.id) box.append(routeEditor(on));
  box.append(h('div', { className: 'module-rows' }, ...params.filter((p) => p !== on).map((p) => paramRow(p))));
  return box;
}

// LFO and envelope meters: from the pedal's @src, or the sound playing
function showLfos() {
  for (const m of document.querySelectorAll('.lfo-meter')) {
    if (m.dataset.lfo) m.firstChild.style.left = `${((state.sources[m.dataset.lfo] ?? 0) + 1) * 50}%`;
  }
  const bar = (el, v) => {
    el.querySelector('.fill').style.width = `${v * 100}%`;
    el.querySelector('.tip').style.left = `${v * 100}%`;
  };
  for (const m of document.querySelectorAll('.env-bar[data-env]')) bar(m, Math.min(1, Math.max(0, state.sources[m.dataset.env] ?? 0)));
  for (const m of document.querySelectorAll('.env-bar[data-input]')) bar(m, dbPos(inputDb));
  for (const m of document.querySelectorAll('.env-bar .mark')) m.style.left = `${dbPos(state.valueNow(`${m.dataset.trigger}.level`) ?? -40) * 100}%`;
  for (const show of liveEnds) show();
  for (const s of document.querySelectorAll('[data-input-db]')) s.textContent = inputDb > -120 ? `${inputDb.toFixed(0)} dB` : '';
  for (const s of document.querySelectorAll('[data-env-stage]')) s.textContent = STAGES[envStages[+s.dataset.envStage]] ?? '';
}

// The sliders whose sweep has an end that something drives: redrawn as it moves
const liveEnds = new Set();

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

const freeLfo = () => LFOS.find((l) => !state.routesFrom(l).length);

// A sweep of p by src (an LFO: 15 % of its travel either side of where it is; the envelope: from where it is,
// 30 % of its travel towards the far end)
function sweepRoute(p, src) {
  const pos = toPos(p, p.value);
  let lo, hi;
  if (p.curve === 'step') {
    // A switch or choice: sweep from where it is to the other end, so it flips halfway (an envelope above 0.5).
    // A small sweep would round to the same step at both ends, and never move it.
    lo = p.value;
    hi = pos < 0.5 ? p.max : p.min;
  } else if (src.startsWith('env')) {
    lo = p.value;
    hi = fromPos(p, pos <= 0.7 ? pos + 0.3 : pos - 0.3);
  } else {
    lo = fromPos(p, Math.max(0, pos - 0.15));
    hi = fromPos(p, Math.min(1, pos + 0.15));
  }
  return { src, dest: p.id, amount: 1, mode: 'range', lo, hi };
}

// ---- What drives a parameter: the chip on its row, and the editor it opens ----

const CONTROLS = [['knob1', 'Knob 1'], ['knob2', 'Knob 2'], ['knob3', 'Knob 3'], ['knob4', 'Knob 4'], ['knob5', 'Knob 5'],
  ['knob6', 'Knob 6'], ['exp', 'Expression'], ['fs1', 'Footswitch 1'], ['fs2', 'Footswitch 2'], ['tog1', 'Toggle 1'], ['tog2', 'Toggle 2']];
// What an LED can show by itself
const LED_SHOWS = [['engaged', 'Effects on'], ['beat', 'Tempo']];
const isLed = (p) => p.id.startsWith('led.');
const SHORT = { knob1: 'Knob 1', knob2: 'Knob 2', knob3: 'Knob 3', knob4: 'Knob 4', knob5: 'Knob 5', knob6: 'Knob 6', exp: 'EXP',
  fs1: 'FS 1', fs2: 'FS 2', tog1: 'Toggle 1', tog2: 'Toggle 2', engaged: 'Effects on', beat: 'Tempo',
  ...Object.fromEntries('ABCDEFGH'.split('').map((c) => [`lfo${c}`, `LFO ${c}`])),
  ...Object.fromEntries([1, 2, 3, 4].map((n) => [`env${n}`, `Env ${n}`])) };
const routeKind = (src) => (isLfo(src) ? 'lfo' : ENVS.includes(src) ? 'env' : 'ctl');
let editingRoute = null;  // The parameter whose route editor is open (kept across rebuilds)

// after: the element the editor opens under
function routeChip(p, after) {
  const mine = state.routesTo(p.id);
  const r = mine[0];
  const chip = h('button', {
    className: 'route-chip' + (r ? ` on ${routeKind(r.src)} ${r.src}` : ''),  // env2: its own colour
    textContent: r ? SHORT[r.src] + (mine.length > 1 ? ' +' : '') : '⇢',
    title: r ? `Driven by ${mine.map((x) => x.src).join(', ')}: click to change` : 'Drive it from an LFO, an envelope or a pedal control',
  });
  chip.addEventListener('click', (e) => {
    e.preventDefault();  // In a module head: don't fold the box
    const open = editingRoute === p.id;
    document.querySelectorAll('.route-edit').forEach((x) => x.remove());
    editingRoute = open ? null : p.id;
    if (!open) after.after(routeEditor(p));  // Under the row (or the module's head)
  });
  return chip;
}

// Replaces every route to p with route (or with none)
function setRouteOf(p, route) {
  // What drives its sweep's ends goes with the sweep
  const keeps = route?.mode === 'range' && p.curve !== 'step' && !CONTROLS.some(([s]) => s === route.src);
  const others = state.routes.filter((r) => r.dest !== p.id && (keeps || !(splitDest(r.dest).part && splitDest(r.dest).id === p.id)));
  setRoutes(route ? [...others, route] : others);
}

function controlRoute(p, src, mode) {
  if (LED_SHOWS.some(([s]) => s === src)) return { src, dest: p.id, amount: 1, mode: 'range', lo: p.min, hi: p.max };
  if (isEnvSetting(p)) {
    // A sweep between two ends, so the envelope file's value isn't overwritten by the control
    const old = state.routesTo(p.id).find((r) => r.lo !== undefined && routeKind(r.src) === 'ctl');
    // A trigger level across all its range would spend most of a knob's turn where nothing plays
    const [lo, hi] = isTriggerId(p.id) && p.key === 'level' ? [-70, -20] : [p.min, p.max];
    return { src, dest: p.id, amount: 1, mode: 'range', lo: old?.lo ?? lo, hi: old?.hi ?? hi };
  }
  const old = state.routesTo(p.id).find((r) => r.lo !== undefined && r.mode !== 'range');
  return { src, dest: p.id, amount: 1, mode, lo: old?.lo ?? p.min, hi: old?.hi ?? p.max };
}

function defaultRoute(p, kind) {
  if (kind === 'lfo') return sweepRoute(p, freeLfo() ?? LFOS.find((l) => l !== p.module) ?? LFOS[0]);
  if (kind === 'env') return sweepRoute(p, ENVS[0]);
  // A pedal control: an on/off flips on a footswitch; anything else goes on the first free knob
  if (p.curve === 'step' && p.max - p.min <= 1) return controlRoute(p, 'fs1', 'trigger');
  const used = new Set(state.routes.map((r) => r.src));
  return controlRoute(p, CONTROLS.map(([s]) => s).find((s) => s.startsWith('knob') && !used.has(s)) ?? 'knob1', 'abs');
}

function routeEditor(p) {
  const mine = state.routes.map((r, i) => [r, i]).filter(([r]) => r.dest === p.id);
  const [r, i] = mine[0] ?? [null, -1];
  const kind = r ? routeKind(r.src) : 'none';
  const box = h('div', { className: 'route-edit' });
  const seg = h('div', { className: 'seg' });
  for (const [k, label] of [['none', 'None'], ['lfo', 'LFO'], ['env', 'Envelope'], ['ctl', 'Pedal control']]) {
    const b = h('button', { textContent: label, className: k === kind ? 'on' : '' });
    b.disabled = (k === 'env' && (!hasEnvelopes() || isEnvSetting(p)))  // An envelope doesn't drive its own settings
      || (k === 'lfo' && (!hasLfos() || isLed(p)));
    b.addEventListener('click', () => { if (k !== kind) setRouteOf(p, k === 'none' ? null : defaultRoute(p, k)); });
    seg.append(b);
  }
  const close = h('button', { textContent: '✕', title: 'Close' });
  close.addEventListener('click', () => { editingRoute = null; box.remove(); });
  box.append(h('div', { className: 'line' }, seg, h('span', { style: 'flex:1' }), close));
  if (r) box.append(...routeDetails(p, r, i));
  if (mine.length > 1) {
    box.append(h('p', { className: 'hint', textContent: `Also driven by: ${mine.slice(1).map(([x]) => `${x.src} (${x.mode})`).join(', ')}. `
      + 'Picking above replaces them all.' }));
  }
  return box;
}

// ---- A sweep's two ends, each fixed or driven: as a minimum and maximum, or as a centre and a width ----

const endsView = new Map();  // parameter -> 'mm' or 'cw': how its ends are shown (what drives them decides, if any)
const octaves = (p) => (p.curve === 'log' && p.min > 0 ? Math.log2(p.max / p.min) : 0);
const widthText = (p, w) => (octaves(p) ? `${(w * octaves(p)).toFixed(1)} octaves` : `${fmt(w * (p.max - p.min))} ${p.unit}`);

// Replaces what drives one part of the sweep on p (or removes it)
function setPart(p, part, route) {
  const dest = `${p.id}.${part}`;
  const others = state.routes.filter((r) => r.dest !== dest);
  setRoutes(route ? [...others, { ...route, dest, amount: 1, mode: 'range' }] : others);
}

function sweepEnds(p, r, i, restName, peakName) {
  const parts = state.partsOf(p.id);
  const view = parts.centre || parts.width ? 'cw' : parts.lo || parts.hi ? 'mm' : endsView.get(p.id) ?? 'mm';
  const set = () => { setRange(i); state.changed('routes'); };
  const a = toPos(p, r.lo), b = toPos(p, r.hi);
  const around = (centre, width) => {
    const half = (b < a ? -0.5 : 0.5) * width;
    [r.lo, r.hi] = [fromPos(p, centre - half), fromPos(p, centre + half)];
    set();
  };
  const seg = h('div', { className: 'seg' });
  for (const [k, text] of [['mm', 'Min and max'], ['cw', 'Centre and width']]) {
    const btn = h('button', { textContent: text, className: k === view ? 'on' : '' });
    btn.addEventListener('click', () => {
      if (k === view) return;
      endsView.set(p.id, k);
      if (Object.keys(parts).length) setRoutes(state.routes.filter((x) => !(splitDest(x.dest).part && splitDest(x.dest).id === p.id)));
      else state.changed('all-routes-view');
    });
    seg.append(btn);
  }
  const swap = h('button', { textContent: '⇄', title: 'Sweep the other way' });
  swap.addEventListener('click', () => {
    [r.lo, r.hi] = [r.hi, r.lo];
    const { lo, hi } = parts;
    if (lo || hi) {  // What drives each end goes with it
      setRoutes(state.routes.map((x) => (x === lo ? { ...x, dest: `${p.id}.hi` } : x === hi ? { ...x, dest: `${p.id}.lo` } : x)));
    } else set();
  });
  const out = [h('div', { className: 'line' }, 'Range as', seg, swap)];
  const percent = (w, onChange) => {
    const el = h('input', { value: fmt(w * 100), spellcheck: false, title: '0..100 % of the parameter\'s travel' });
    el.addEventListener('change', () => {
      const v = parseFloat(el.value);
      if (isNaN(v)) el.value = fmt(w * 100);
      else onChange(Math.min(1, Math.max(0, v / 100)));
    });
    return el;
  };
  const rowsOf = view === 'mm'
    ? [['lo', restName, a, (v) => { r.lo = v; set(); }], ['hi', peakName, b, (v) => { r.hi = v; set(); }]]
    : [['centre', 'Centre', (a + b) / 2, (v) => around(toPos(p, v), Math.abs(b - a))], ['width', 'Width', Math.abs(b - a), (w) => around((a + b) / 2, w)]];
  for (const [part, name, pos, change] of rowsOf) {
    const by = parts[part];
    const wide = part === 'width';
    const sel = h('select', { title: `What sets ${shortName(`${p.id}.${part}`)}` });
    const sources = [['', 'fixed'], ...CONTROLS.filter(([s]) => !s.startsWith('fs')),
      ...LFOS.filter((l) => l !== p.module && l !== r.src).map((l) => [l, SHORT[l]]),
      ...ENVS.filter((e) => e !== r.src && e !== p.module).map((e) => [e, SHORT[e]])];
    for (const [v, t] of sources) {
      const used = v && state.routesFrom(v).some((x) => x !== by);
      sel.append(h('option', { value: v, textContent: t + (used ? ' (in use)' : '') }));
    }
    sel.value = by?.src ?? '';
    sel.addEventListener('change', () => {
      if (!sel.value) { setPart(p, part, null); return; }
      const near = (d) => fromPos(p, Math.min(1, Math.max(0, pos + d)));
      setPart(p, part, { src: sel.value, lo: by?.lo ?? (wide ? 0 : near(-0.2)), hi: by?.hi ?? (wide ? Math.min(1, Math.max(0.2, 2 * pos)) : near(0.2)) });
    });
    const line = h('div', { className: 'line sweep-end' }, h('span', { className: 'end-name', textContent: name }), sel);
    if (by) {
      const bi = state.routes.indexOf(by);
      const end = (k) => (v) => { by[k] = v; setRange(bi); state.changed('routes'); };
      line.append('from', wide ? percent(by.lo, end('lo')) : endInput(p, by.lo, end('lo')),
        'to', wide ? percent(by.hi, end('hi')) : endInput(p, by.hi, end('hi')));
    } else {
      line.append(wide ? percent(pos, change) : endInput(p, fromPos(p, pos), change));
    }
    line.append(h('span', { className: 'hint', textContent: !wide ? p.unit
      : by ? `% (${widthText(p, by.lo)} to ${widthText(p, by.hi)})` : `% (${widthText(p, pos)})` }));
    out.push(line);
  }
  return out;
}

// An end of a route, in the parameter's units: a list for a parameter with labels
function endInput(p, value, onChange) {
  let el;
  if (p.labels) {
    el = h('select');
    p.labels.forEach((l, k) => el.append(h('option', { value: p.min + k, textContent: l })));
    el.value = Math.round(value);
    el.addEventListener('change', () => onChange(+el.value));
  } else {
    el = h('input', { value: fmt(value), spellcheck: false, title: `${fmt(p.min)}..${fmt(p.max)} ${p.unit}` });
    el.addEventListener('change', () => {
      const v = state.parseValue(p, el.value.trim().split(' ')[0]);
      if (v === null) el.value = fmt(value);
      else onChange(v);
    });
  }
  return el;
}

function routeDetails(p, r, i) {
  const out = [];
  const kind = routeKind(r.src);
  const setEnd = (which, v) => { r[which] = v; setRange(i); state.changed('routes'); };
  const swap = h('button', { textContent: '⇄', title: 'Swap the ends' });
  swap.addEventListener('click', () => { [r.lo, r.hi] = [r.hi, r.lo]; setRange(i); state.changed('routes'); });
  const ends = (a, b) => h('div', { className: 'line' }, a, endInput(p, r.lo, (v) => setEnd('lo', v)), b,
    endInput(p, r.hi, (v) => setEnd('hi', v)), p.unit ? h('span', { className: 'hint', textContent: p.unit }) : '', swap);
  const pick = (options, value, onChange) => {
    const sel = h('select');
    for (const [v, t] of options) sel.append(h('option', { value: v, textContent: t }));
    sel.value = value;
    sel.addEventListener('change', () => onChange(sel.value));
    return sel;
  };
  const also = (src) => {
    const other = state.routesFrom(src).filter((x) => x.dest !== p.id).map((x) => shortName(x.dest));
    return other.length ? h('span', { className: 'hint', textContent: `also drives ${other.join(', ')}` }) : '';
  };
  if (kind === 'lfo') {
    const lfos = LFOS.filter((l) => l !== p.module);
    out.push(h('div', { className: 'line' }, 'Swept by',
      pick(lfos.map((l) => [l, SHORT[l] + (state.routesFrom(l).some((x) => x.dest !== p.id) ? ' (in use)' : '')]), r.src,
        (src) => setRouteOf(p, { ...r, src })), also(r.src)));
    out.push(...(p.curve === 'step' ? [ends('From', 'to')] : sweepEnds(p, r, i, 'From', 'To')));
    out.push(h('p', { className: 'hint', textContent: `The LFO swings between the two ends (the handles on the slider). Its speed and shape: ${r.src} under LFOs.` }));
  } else if (kind === 'env') {
    out.push(h('div', { className: 'line' }, 'Swept by',
      pick(ENVS.map((e, k) => [e, `Envelope ${k + 1}`]), r.src, (src) => setRouteOf(p, { ...r, src })), also(r.src)));
    out.push(...(p.curve === 'step' ? [ends('At rest', 'at peak')] : sweepEnds(p, r, i, 'At rest', 'At peak')));
    out.push(h('p', { className: 'hint', textContent: p.curve === 'step'
      ? 'A switch flips when the envelope passes halfway.' : 'Drag the handles on the slider, or type the ends. Either can follow a knob or an LFO instead of staying fixed.' }));
  } else if (['abs', 'trigger', 'long', 'double'].includes(r.mode) || kind === 'ctl') {
    const fs = r.src.startsWith('fs') && r.mode !== 'range';  // A range from a footswitch: held = the second end
    const line = h('div', { className: 'line' }, 'Control',
      pick(isLed(p) ? [...LED_SHOWS, ...CONTROLS] : CONTROLS, r.src, (src) => setRouteOf(p, controlRoute(p, src, src.startsWith('fs') ? (fs ? r.mode : 'trigger') : 'abs'))));
    if (fs) {
      line.append(pick(PRESS_MODES, r.mode, (mode) => setRouteOf(p, controlRoute(p, r.src, mode))));
    }
    line.append(also(r.src));
    out.push(line);
    const [a, b, hint] = r.src === 'engaged' ? ['Off', 'on', 'Lit while the effects are on (All effects).']
      : r.src === 'beat' ? ['Between', 'on the beat', 'Flashes to the tempo.']
      : r.src.startsWith('knob') ? ['Turned down', 'up', 'Soft takeover: after a preset or a change here, the knob takes over once it passes the value. One knob can drive several parameters: ⇄ makes this one go the other way.']
      : r.src === 'exp' ? ['Heel', 'toe', 'Calibrate heel and toe under the pedal.']
        : r.src.startsWith('tog') ? ['Left', 'right', 'The middle position gives halfway.']
          : r.mode === 'trigger' ? ['Between', 'and', 'Each press flips between the two.']
            : r.mode === 'long' ? ['Between', 'and', `Holding the switch for ${fmt(state.longpress)} s flips between the two (the time is under the pedal).`]
              : r.mode === 'double' ? ['Between', 'and', `Two presses within ${fmt(state.doubletap)} s flip between the two (the time is under the pedal).`]
                : ['Up', 'down', 'The first while the switch is up, the second while it\'s held down.'];
    out.push(ends(a, b));
    out.push(h('p', { className: 'hint', textContent: r.mode === 'range' && !isLed(p)
      ? 'An envelope setting: the control sweeps it between the two ends at once, and the envelope file keeps its own value (used again when this route goes).'
      : hint }));
  } else {
    out.push(h('p', { className: 'hint', textContent: `${r.src} → ${r.dest}: ${r.mode} ${fmt(r.amount)} (made elsewhere). Pick above to replace it.` }));
  }
  return out;
}

// Modules with a rate and a tempo sync beside it: the LFOs, Tremolo
const hasSync = (module) => state.byId.has(module + '.sync') && state.byId.has(module + '.rate');

// The speed a synced LFO (or tremolo) runs at (Hz), or null when it isn't synced. "1/4" is a beat, "4/1" four
// bars, "T" a triplet.
function syncedHz(module) {
  const s = state.byId.get(module + '.sync');
  if (!s || Math.round(s.value) === s.min) return null;
  const m = s.labels?.[Math.round(s.value - s.min)]?.match(/^(\d+)\/(\d+)(T?)$/);
  if (!m) return null;
  const beats = (4 * m[1]) / m[2] * (m[3] ? 2 / 3 : 1);
  return state.bpm / 60 / beats;
}

// A change made in the parameters panel. LFOs and tremolos: picking a sync moves the rate to the speed it gives
// (and turning sync off keeps that speed); moving the rate turns sync off.
function setFromPanel(p, v) {
  if (hasSync(p.module) && p.key === 'sync') {
    const before = syncedHz(p.module);
    setParam(p.id, v);
    const hz = syncedHz(p.module) ?? before;
    if (hz !== null) setParam(`${p.module}.rate`, hz);
    return;
  }
  if (hasSync(p.module) && p.key === 'rate' && syncedHz(p.module) !== null) setParam(`${p.module}.sync`, 0);
  setParam(p.id, v);
  followingKnobs(p);
}

// The virtual pedal's knobs are real knobs: they stay where they were turned. When a knob drives a parameter
// that was just changed here, turn that knob to match, so it shows the value and doesn't jump it back when next
// touched. (Offline and on a real pedal the picture already draws a routed knob at its parameter's value; a
// real knob can't be turned for you.)
function followingKnobs(p) {
  if (!link.virtual) return;
  const pos = toPos(p, p.value);
  for (const r of state.routesTo(p.id)) {
    if (!r.src.startsWith('knob') || r.mode !== 'abs' || !hasEnds(r)) continue;
    const a = toPos(p, r.lo), b = toPos(p, r.hi);
    if (pos < Math.min(a, b) - 1e-6 || pos > Math.max(a, b) + 1e-6) continue;  // Out of the knob's reach
    moveControl(r.src, Math.min(1, Math.max(0, knobFor(r, pos))));
  }
}

// routable: with the route button (in Play); the Envelope tab's rows have none
function paramRow(p, { routable = true } = {}) {
  const name = h('span', { className: 'pname', textContent: p.name, title: p.id });
  let control, update;
  const value = h('input', { className: 'pval', spellcheck: false });
  const set = (v) => setFromPanel(p, v);
  value.addEventListener('change', () => {
    const v = state.parseValue(p, value.value.trim().split(' ')[0]);
    if (v !== null) set(v);
    else update();
  });
  value.addEventListener('focus', () => value.select());

  const ri = state.routes.findIndex((r) => r.dest === p.id);
  if (ri >= 0 && hasEnds(state.routes[ri]) && !p.labels) {
    ({ control, update } = rangeRow(p, ri, value));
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
      // A synced LFO's (or tremolo's) rate shows the speed the tempo gives it
      const synced = p.key === 'rate' && hasSync(p.module) ? syncedHz(p.module) : null;
      const v = synced === null ? p.value : Math.min(p.max, Math.max(p.min, synced));
      slider.value = Math.round(toPos(p, v) * 1000);
      if (document.activeElement !== value) value.value = display(p, v);
    };
    const dot = h('span', { className: 'mod-dot' });
    addModDot(p.id, dot);
    control = h('div', { className: 'slider-wrap' }, control, dot);
  }
  const fixed = !routable;
  const row = h('div', { className: 'param' }, name, control, value);
  const wrap = h('div', { className: 'param-wrap' }, row);
  row.append(fixed ? h('span') : routeChip(p, row));
  if (!fixed && editingRoute === p.id) wrap.append(routeEditor(p));
  addRow(p.id, update);
  onlyWhen(p, wrap);
  return wrap;
}

// Settings that only count while another of the module's settings has certain values. They grey out:
//   the Synth's attack, hold and release are for its own envelope, not when it follows an input envelope (env1...)
//   an envelope's trigger: the instrument's levels don't count when the expression pedal fires it, and so on
const ONLY_WHEN = [
  { keys: ['attack', 'hold', 'release'], on: 'env', is: ['own'], why: 'only with Envelope: own (an input envelope shapes it now)' },
  { keys: ['measure', 'level', 'rearm', 'dlevel', 'drearm', 'window', 'floor', 'reset'], on: 'source', is: ['level', 'rise'],
    why: 'only when the instrument fires it (Trigger source: instrument, on the Preset screen)' },
  { keys: ['level', 'rearm'], on: 'measure', is: ['level', 'level-or-delta', 'level-and-delta'],
    why: 'only when Trigger on uses the level' },
  { keys: ['dlevel', 'drearm'], on: 'measure', is: ['delta', 'level-or-delta', 'level-and-delta'],
    why: 'only when Trigger on uses the delta (the change in level over one RMS window)' },
  { keys: ['peak', 'hold', 'holdend', 'holdby'], on: 'hcurve', is: ['linear', 'fast', 'slow', 's-curve'],
    why: 'not with Hold curve: follow-trigger (it stays at 1 for as long as the trigger is on)' },
  { keys: ['explevel'], on: 'source', is: ['exp'], why: 'only with Trigger source: exp' },
];
function onlyWhen(p, wrap) {
  const rules = [];
  for (const rule of ONLY_WHEN) {
    if (!rule.keys.includes(p.key)) continue;
    const dep = state.byId.get(`${p.module}.${rule.on}`);
    if (!dep?.labels || !rule.is.every((l) => dep.labels.includes(l))) continue;
    rules.push([rule, dep]);
  }
  if (!rules.length) return;
  // Inactive while any of its rules doesn't hold; the first that doesn't says why
  const apply = () => {
    const failed = rules.find(([rule, dep]) => !rule.is.includes(dep.labels[Math.round(dep.value - dep.min)]));
    wrap.classList.toggle('inactive', !!failed);
    for (const el of wrap.querySelectorAll('input, select')) el.disabled = !!failed;
    wrap.title = failed ? `${p.name}: ${failed[0].why}` : '';
  };
  for (const [, dep] of rules) addRow(dep.id, apply);
  apply();
}

// A parameter with a route that has ends: two handles. A sweep (range) starts at one (the LFO at -1, the envelope
// at rest) and ends at the other, and the parameter's own value doesn't count while it's swept. A pedal control
// sets it between them; the dot is where it is now.
function rangeRow(p, i, value) {
  const r = state.routes[i];
  const sweep = r.mode === 'range';
  const bipolar = isLfo(r.src);
  const lo = h('span', { className: 'h lo', title: sweep ? `${r.src} at ${bipolar ? '-1' : '0'}` : 'From' });
  const hi = h('span', { className: 'h hi', title: sweep ? `${r.src} at ${bipolar ? '+1' : '1'}` : 'To' });
  const fill = h('div', { className: 'fill' });
  const dot = h('span', { className: 'mod-dot' });
  if (sweep) addModDot(p.id, dot);
  const el = h('div', { className: 'range2', title: `${p.id}, ${SHORT[r.src] ?? r.src}: drag the ends` },
    h('div', { className: 'track' }), fill, lo, hi, dot);
  // Ends that a knob or an LFO has: shown where they are now, and not dragged here
  const parts = sweep ? state.partsOf(p.id) : {};
  const driven = { lo: !!(parts.lo || parts.centre || parts.width), hi: !!(parts.hi || parts.centre || parts.width) };
  for (const [k, el2] of [['lo', lo], ['hi', hi]]) {
    if (!driven[k]) continue;
    el2.classList.add('driven');
    el2.title = `Set by ${[parts[k], parts.centre, parts.width].filter(Boolean).map((x) => SHORT[x.src]).join(' and ')}`;
  }
  const update = () => {
    const [a, b] = sweep ? state.endsNow(r) : [toPos(p, r.lo), toPos(p, r.hi)];
    lo.style.left = `${a * 100}%`;
    hi.style.left = `${b * 100}%`;
    fill.style.left = `${Math.min(a, b) * 100}%`;
    fill.style.width = `${Math.abs(b - a) * 100}%`;
    if (!sweep) {
      // A synced rate shows the speed the tempo gives it: the control's route has no say until sync is off
      const synced = p.key === 'rate' && hasSync(p.module) ? syncedHz(p.module) : null;
      const v = synced === null ? p.value : Math.min(p.max, Math.max(p.min, synced));
      dot.style.display = 'block';
      dot.style.left = `${toPos(p, v) * 100}%`;
      if (document.activeElement !== value) value.value = display(p, v);
    } else if (document.activeElement !== value) value.value = `${fmt(fromPos(p, a))} – ${fmt(fromPos(p, b))}`;
  };
  if (driven.lo || driven.hi) { liveEnds.add(update); value.readOnly = true; }
  if (sweep) {
    value.title = `From – to (${p.unit || 'value'})`;
    value.addEventListener('change', (e) => {
      const [a, b] = value.value.trim().split(/\s*[–:]\s*|\s+/).map((t) => state.parseValue(p, t));
      if (a != null && b != null) { r.lo = a; r.hi = b; setRange(i); state.changed('routes'); } else update();
      e.stopImmediatePropagation();  // paramRow's handler would read this as one value
    }, { capture: true });
  }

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
    if (driven[which]) { which = null; return; }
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
    state.changed('routes');  // The editors show the new ends
  };
  el.addEventListener('pointerup', end);
  el.addEventListener('pointercancel', end);
  return { control: el, update };
}

// ---- Envelope tab ----

const STAGES = ['idle', 'attack', 'hold', 'release'];
const envParam = (env, key) => state.byId.get(`${env}.${key}`);
const hasEnvelopes = () => state.byId.has('env1.level');
// Whether an envelope is on now: env.on, or where the control swept onto it puts it (five_band_clip: FS1, latched,
// range 0..1 on env1.on). Firmware without env.on: always on
const envOnRoute = (env) => state.routes.find((r) => r.dest === `${env}.on` && r.mode === 'range');
function envOn(env) {
  const p = envParam(env, 'on');
  if (!p) return true;
  const r = envOnRoute(env);
  if (!r) return p.value >= 0.5;
  let s = state.sources[r.src] ?? 0;
  if (isLfo(r.src)) s = (s + 1) / 2;
  return r.lo + (r.hi - r.lo) * s >= 0.5;
}
// A stepped setting's label now
const envLabel = (env, key) => {
  const p = envParam(env, key);
  return p?.labels?.[Math.round(p.value - p.min)];
};
// What fires an envelope (env.source, the preset's): 'level' (the instrument) or 'exp'
// ('rise', from before env.measure, counts as the level)
const envSource = (env) => (envLabel(env, 'source') === 'exp' ? 'exp' : 'level');
// What of the instrument's level its trigger looks at (env.measure, the trigger file's; source rise: both)
const envMeasure = (env) => (envLabel(env, 'source') === 'rise' ? 'level-and-delta' : envLabel(env, 'measure') ?? 'level');
const usesLevel = (env) => envMeasure(env) !== 'delta';
const SOURCE_TEXT = { level: 'the instrument', exp: 'the expression pedal' };
// Why an envelope is off, for the graph: what turns it on (a footswitch routed to env.on, as five_band_clip's FS1)
function envOffText(env) {
  if (envOn(env)) return '';
  const r = envOnRoute(env);
  return r ? `off: ${SHORT[r.src] ?? r.src.toUpperCase()} turns it on (the preset's route)` : 'off in this preset (Envelope Shape: On)';
}
const scope = new EnvScope($('env-scope'), {
  // An envelope the expression pedal fires has no line on the input level. One switched off keeps its lines,
  // faded, saying what turns it on (it doesn't fire, so its output stays at 0)
  layers: () => (hasEnvelopes()
    ? ENVS.map((e) => ({ level: state.valueNow(`${e}.level`), rearm: envParam(e, 'rearm').value,
      active: envSource(e) !== 'exp' && usesLevel(e), off: envOffText(e) }))
    : []),
  onLevel: (i, db) => setParam(`${ENVS[i]}.level`, db),
});
const envStages = [0, 0, 0, 0];
const envCurves = [];

function envFeed(text) {
  if ($('env-source').textContent !== text) $('env-source').textContent = text;
}

function drawEnvCurves() {
  if (!hasEnvelopes() || !$('tab-env').classList.contains('active')) return;
  envCurves.forEach((canvas, i) => {
    const v = (k) => envParam(ENVS[i], k).value;
    drawCurve(canvas, { attack: v('attack'), hold: v('hold'), release: v('release'), peak: v('peak'), holdEnd: v('holdend'),
      aCurve: Math.round(v('acurve')), hCurve: Math.round(envParam(ENVS[i], 'hcurve')?.value ?? 0), rCurve: Math.round(v('rcurve')) }, ENV_COLORS[i].line, envOn(ENVS[i]));
  });
}

const envCardShows = [];
function buildEnvelope() {
  for (const id of ['env-global', 'env-layers', 'shape-layers']) $(id).innerHTML = '';
  envCurves.length = 0;
  envCardShows.length = 0;
  if (!hasEnvelopes()) {
    $('env-global').append(h('p', { className: 'hint', textContent: 'This chain\'s firmware has no input envelopes: rebuild it.' }));
    return;
  }
  $('env-global').append(h('p', { className: 'hint', textContent: 'Each envelope hears the instrument through its own '
    + 'level detector (an RMS over its window). Trigger on: level turns on when the level rises through Trigger '
    + 'level and off once it falls Re-arm dB below it; delta turns on when the level goes up by Trigger delta '
    + 'within one RMS window (a new note over one still ringing) and off once it goes down by Re-arm delta within '
    + 'one; or both, combined with OR or AND. The envelope fires as its trigger turns on. Window: shorter reacts '
    + 'faster. Floor: anything quieter counts as silence (-120 = off). Reset: when it fires, the level forgets the '
    + 'pick\'s attack and follows the note from there. Whether the instrument or the expression pedal fires each '
    + 'envelope is the preset\'s choice (Preset screen).' }));
  ENVS.forEach((env, i) => {
    const fired = h('span', { className: 'hint' });
    const card = h('div', { className: 'panel env-layer' },
      h('div', { className: 'panel-head' }, h('h3', { textContent: `Envelope ${i + 1}` }), fired));
    card.style.setProperty('--layer', ENV_COLORS[i].line);
    // The trigger: its levels, then how it hears the instrument (what doesn't count with the preset's source greys
    // out: onlyWhen)
    for (const k of TRIGGER_KEYS) {
      if (envParam(env, k)) card.append(paramRow(envParam(env, k), { routable: false }));
    }
    const show = () => {
      const src = envSource(env);
      const off = envOffText(env);
      const text = off ? `⚠ ${off[0].toUpperCase()}${off.slice(1)}: it doesn't fire`
        : `this preset fires it by ${SOURCE_TEXT[src]}` + (src === 'exp' ? ': nothing to calibrate' : '');
      if (fired.textContent !== text) fired.textContent = text;
      fired.classList.toggle('warn', Boolean(off));
      card.classList.toggle('env-off', Boolean(off));
    };
    if (envParam(env, 'source')) addRow(`${env}.source`, show);
    envCardShows.push(show);  // Again as the footswitch or toggle that turns it on moves (envLoop)
    show();
    $('env-layers').append(card);

    // Envelope Shape sub-tab: its curve, Load and Save (the shape library), and the shape's settings
    const canvas = h('canvas');
    envCurves.push(canvas);
    const shape = h('div', { className: 'panel env-layer' },
      h('div', { className: 'panel-head' }, h('h3', { textContent: `Envelope ${i + 1}` }), shapeRow(env, { compact: true })),
      canvas,
      ...state.params.filter((p) => p.module === env && isShapeKey(p.key)).map((p) => paramRow(p, { routable: false })));
    shape.style.setProperty('--layer', ENV_COLORS[i].line);
    $('shape-layers').append(shape);
  });

  drawEnvCurves();
  showEnvStatus();
}

// ---- The side panel's sub-tabs: Trigger (the trigger file) and Envelope Shape (part of the preset) ----

const SUBTAB_KEY = 'pedal.envSubtab';
function showSubtab(name) {
  for (const b of $('env-subtabs').querySelectorAll('button')) b.classList.toggle('on', b.dataset.sub === name);
  $('sub-trigger').hidden = name !== 'trigger';
  $('sub-shape').hidden = name !== 'shape';
  localStorage.setItem(SUBTAB_KEY, name);
  if (name === 'shape') drawEnvCurves();
}
for (const b of $('env-subtabs').querySelectorAll('button')) b.addEventListener('click', () => showSubtab(b.dataset.sub));
showSubtab(localStorage.getItem(SUBTAB_KEY) === 'shape' ? 'shape' : 'trigger');

// Where each sub-tab's changes go, and whether they're saved: the trigger file, or the preset (and, for both,
// what the chain starts with at power-up, which Build + flash sets). A dot on the sub-tab while unsaved.
function statusLine(kind, text, button) {
  const p = h('p', { className: kind }, text);
  if (button) {
    const b = h('button', { textContent: button.label });
    b.addEventListener('click', button.run);
    p.append(b);
  }
  return p;
}
// var: the session's listener can run before the lists below are declared; set once they are
var envStatusReady = false;  // eslint-disable-line no-var
function showEnvStatus() {
  if (!envStatusReady) return;
  const t = session.trigger, pr = session.preset, start = session.chain?.startup;
  const tName = triggerList.find((x) => x.name === t?.name)?.display ?? t?.name;
  const prName = presetList.find((x) => x.name === pr?.name)?.display ?? pr?.name;
  const trig = [], shape = [];
  if (t?.dirty) {
    trig.push(t.name && !t.builtin
      ? statusLine('warn', `⚠ Unsaved: these changes go into the trigger file '${tName}' when you save it.`, { label: 'Save', run: () => saveTrigger(false) })
      : statusLine('warn', `⚠ Unsaved: ${t.name ? `'${tName}' is built in, so these changes need` : 'these triggers need'} a name of their own.`,
        { label: 'Save as…', run: () => saveTrigger(true) }));
  }
  // A built-in chain names none: it starts with its own envelope file (CHAIN_ENVELOPE)
  const startTrigger = start ? start.trigger || state.envelope : '';
  if (start && t?.name && startTrigger !== t.name) {
    trig.push(statusLine('info', `The chain ${session.chain.name} starts with ${startTrigger ? `triggers '${startTrigger}'` : 'its own triggers'} at power-up, not these: Build + flash to change that.`));
  } else if (start && t?.dirty) {
    trig.push(statusLine('info', `The chain ${session.chain.name} starts with these triggers: after saving, Build + flash puts the changes on the pedal for power-up.`));
  }
  if (pr?.dirty) {
    shape.push(statusLine('warn', pr.name && !pr.builtin
      ? `⚠ Unsaved: shapes are part of the preset, and '${prName}' has changes. Save the preset to keep them.`
      : '⚠ Unsaved: shapes are part of the preset, which isn\'t saved yet. Save it to keep them.',
    { label: pr.name && !pr.builtin ? 'Save preset' : 'Save preset as…', run: () => savePreset(!pr.name || pr.builtin) }));
  } else if (pr?.name) {
    shape.push(statusLine('info', `Saved with the preset '${prName}'.`));
  }
  if (start && pr?.name && pr.name === start.preset && pr.dirty) {
    shape.push(statusLine('info', `The chain ${session.chain.name} starts with this preset: after saving, Build + flash puts the changes on the pedal for power-up.`));
  }
  $('trigger-status').replaceChildren(...trig);
  $('shape-status').replaceChildren(...shape);
  const dot = (b, on) => {
    b.querySelector('.dot')?.remove();
    if (on) b.append(h('span', { className: 'dot', textContent: '●', title: 'unsaved changes' }));
  };
  const [tb, sb] = $('env-subtabs').querySelectorAll('button');
  dot(tb, t?.dirty);
  dot(sb, pr?.dirty);
}

$('env-freeze').addEventListener('change', (e) => { scope.frozen = e.target.checked; });
// Show or hide each envelope on the graph (remembered)
const ENV_SHOWN_KEY = 'pedal.envShown';
scope.shown = JSON.parse(localStorage.getItem(ENV_SHOWN_KEY) || '[]');
// A show/hide box for each of the chain's envelopes, in its colour
function buildEnvShows() {
  const root = $('env-shows');
  root.innerHTML = '';
  ENVS.forEach((env, i) => {
    const box = h('input', { type: 'checkbox', checked: scope.shown[i] !== false });
    box.addEventListener('change', () => {
      scope.shown[i] = box.checked;
      localStorage.setItem(ENV_SHOWN_KEY, JSON.stringify(scope.shown));
    });
    root.append(h('label', { className: `env-show ${env}`, title: `Show envelope ${i + 1} on the graph` }, box, ` Env ${i + 1}`));
  });
}
buildEnvShows();
$('env-span').addEventListener('change', (e) => { scope.span = +e.target.value; });

(function envLoop() {
  if ($('tab-env').classList.contains('active')) {
    scope.draw();
    for (const show of envCardShows) show();
    const { peak, last } = scope.stats();
    const db = (v) => (v > -120 ? `${v.toFixed(1)} dB` : '–');
    $('env-readout').textContent = last
      ? `now ${db(last.lvl)} · loudest (3 s) ${db(peak)} · ` +
        ENVS.map((e, i) => `${e} ${last.env[i].toFixed(2)} ${STAGES[envStages[i]] ?? ''}`).join(' · ')
      : '';
  }
  requestAnimationFrame(envLoop);
})();

// ---- Triggers: how the envelopes react to the instrument (triggers/<name>.trigger) ----
//
// Each envelope's trigger levels and its level detector's settings: calibrated once per instrument, used by
// every chain and preset (WORKFLOW.md). Built in: the trigger half of the repository's envelope files
// (app/envelopes/<name>.cpp, which a chain starts with until Build + flash takes the triggers chosen here).

const ENV_IDS = /^env\d\./;
const isTriggerId = (id) => { const m = /^env\d\.([a-z]+)$/.exec(id ?? ''); return Boolean(m && isTriggerKey(m[1])); };

// A preset line that sets an envelope setting ("set env1.level -30", or "env1.level -30")
function isEnvelopeSetting(line) {
  const w = line.trim().split(/\s+/);
  return (w[0] === 'set' && ENV_IDS.test(w[1] ?? '')) || (w.length === 2 && ENV_IDS.test(w[0]));
}

// The current envelope settings as lines; labels where a setting has them ("set env1.mode gate")
function envelopeLines() {
  return state.params.filter((p) => ENV_IDS.test(p.id))
    .map((p) => `set ${p.id} ${p.labels ? display(p, p.value) : fmt(p.value)}`);
}
const triggerLines = () => envelopeLines().filter(isTriggerLine);

let triggerList = [];  // [{name, display, builtin}]
// The trigger file in use, as shown
function triggerName(none = 'none') {
  const t = triggerList.find((x) => x.name === session.trigger?.name);
  return t ? t.display : session.trigger ? 'new, not saved' : none;
}
async function buildTriggerList() {
  triggerList = await lib.list('trigger');
  // The Trigger sub-tab's Load
  const load = $('trigger-load');
  load.replaceChildren(h('option', { value: '', textContent: 'Load…' }),
    ...triggerList.map((t) => h('option', { value: t.name, textContent: t.display + (t.builtin ? ' (built in)' : '') })));
  showEnvelopeInfo();
}

function buildEnvelopeLists() {
  buildTriggerList();
}

function showEnvelopeInfo() {
  // The first chain loaded: the triggers it starts with are the ones in use
  if (!session.trigger && state.envelope && triggerList.some((t) => t.name === state.envelope)) {
    session.openTrigger({ name: state.envelope, builtin: lib.isBuiltin('trigger', state.envelope) });
  }
  $('envfile-name').textContent = triggerName('');
  $('envfile-info').textContent = 'Calibrate these once for your instrument: every chain and preset uses them. '
    + `Saved as triggers/<name>.trigger in ${lib.where}. What the envelopes draw when they fire is the Envelope Shape `
    + 'tab; that and what they drive are the preset\'s.';
}

async function applyTrigger(name) {
  let text;
  try { text = await lib.read('trigger', name); } catch (e) { log('triggers: ' + e.message, 'err'); return; }
  const lines = parseCommands(text).lines.filter(isTriggerLine);
  // A file older than a setting doesn't name it: that setting goes back to its default
  const named = new Set(lines.map((l) => l.split(' ')[1]));
  const missing = state.params.filter((p) => isTriggerId(p.id) && !named.has(p.id)).map((p) => `set ${p.id} ${fmt(p.def)}`);
  let errors = 0;
  await applyingDo(async () => {
    for (const line of [...missing, ...lines]) if (!(await send(line)).ok) errors++;
  });
  session.openTrigger({ name, builtin: lib.isBuiltin('trigger', name) });
  showEnvelopeInfo();
  log(`triggers: ${name}` + (errors ? ` with ${errors} errors` : ''), errors ? 'err' : 'info');
}

$('trigger-load').addEventListener('change', async () => {
  const name = $('trigger-load').value;
  $('trigger-load').value = '';
  if (!name || !(await keepWork('trigger'))) return;
  await applyTrigger(name);
});

// Saves the triggers in use: over their own file, or (new, built in, or asNew) under a name asked for.
// True if saved
async function saveTrigger(asNew = false) {
  let name = session.trigger?.name ?? '';
  let label = triggerList.find((t) => t.name === name)?.display ?? name;
  if (asNew || !name || lib.isBuiltin('trigger', name)) {
    label = prompt('A name for these triggers (your instrument), e.g. Tele bridge:', '')?.trim();
    if (!label) return false;
    name = fileName(label);
    if (await lib.exists('trigger', name)) {
      if (lib.isBuiltin('trigger', name)) { log(`${name} is built in: pick another name`, 'err'); return false; }
      if (!confirm(`Replace your triggers '${name}'?`)) return false;
    }
  }
  try {
    await lib.save('trigger', name, writeCommands({ name: label }, triggerLines()), { overwrite: true });
  } catch (e) {
    log('triggers: ' + e.message, 'err');
    return false;
  }
  session.triggerSaved(name);
  await buildTriggerList();
  log(`saved triggers/${name}.trigger in ${lib.where}`, 'info');
  return true;
}

$('envfile-save').addEventListener('click', () => saveTrigger(false));
$('envfile-saveas').addEventListener('click', () => saveTrigger(true));

// ---- Envelope shapes (envshapes/<name>.envshape): copied into presets, never linked ----

async function applyShapeTo(env, name) {
  let text;
  try { text = await lib.read('envshape', name); } catch (e) { log('shape: ' + e.message, 'err'); return; }
  const n = +env.slice(3);
  for (const line of applyShape(parseCommands(text).lines, n)) await send(line);
  log(`${env}: shape ${name}`, 'info');
}

async function saveShape(env) {
  const label = prompt(`A name for envelope ${env.slice(3)}'s shape, e.g. Slow swell:`, '')?.trim();
  if (!label) return;
  const name = fileName(label);
  if (lib.isBuiltin('envshape', name)) { log(`${name} is built in: pick another name`, 'err'); return; }
  if (await lib.exists('envshape', name) && !confirm(`Replace your shape '${name}'?`)) return;
  try {
    await lib.save('envshape', name, writeCommands({ name: label }, shapeOf(envelopeLines(), +env.slice(3))), { overwrite: true });
  } catch (e) {
    log('shape: ' + e.message, 'err');
    return;
  }
  log(`saved envshapes/${name}.envshape in ${lib.where}`, 'info');
  buildParams();
}

// The shape row on an envelope's settings: apply one from the library, or save this one there
function shapeRow(env, { compact = false } = {}) {
  const sel = h('select', { title: 'Envelope shapes in your library and built in: loading one copies it into this envelope' },
    h('option', { value: '', textContent: compact ? 'Load…' : 'Apply a shape…' }));
  lib.list('envshape').then((list) => {
    for (const e of list) sel.append(h('option', { value: e.name, textContent: e.display + (e.builtin ? ' (built in)' : '') }));
  });
  sel.addEventListener('change', async () => {
    if (sel.value) await applyShapeTo(env, sel.value);
    sel.value = '';
  });
  const save = h('button', { textContent: compact ? 'Save…' : 'Save to library…', title: 'Keep this shape in envshapes/ to apply to other envelopes and presets' });
  save.addEventListener('click', () => saveShape(env));
  if (compact) return h('span', { className: 'shape-row' }, sel, save);
  return h('div', { className: 'shape-row' }, h('span', { textContent: 'Shape' }), sel, save);
}

// ---- Pedal setup (under the pedal) and the tap tempo switch ----

function buildPedalSetup() {
  const tapSrc = $('tap-src');
  tapSrc.innerHTML = '';
  for (const s of ['none', 'fs1', 'fs2', 'tog1', 'tog2']) tapSrc.append(h('option', { value: s, textContent: s }));
  tapSrc.value = state.routes.find((r) => r.dest === 'tempo.tap')?.src ?? 'none';
  $('press-long').value = state.longpress;
  $('press-double').value = state.doubletap;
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
      state.changed('routes');  // Put the views back
      return;
    }
    swept.set(r.dest, r);
  }
  if (routes.length > 32) { log('the route table is full (32)', 'err'); state.changed('routes'); return; }
  await send('unroute all');
  for (const r of routes) {
    const res = await send(routeCommand(r, state.target(r.dest)));
    if (!res.ok && !link.connected) log(`${routeCommand(r, state.byId.get(r.dest))}: ${res.error}`, 'err');  // send() said it for the pedal
  }
  state.changed('routes');
}

$('route-unknobs').addEventListener('click', () => setRoutes(state.routes.filter((r) => !r.src.startsWith('knob'))));
$('press-long').addEventListener('change', (e) => send(`longpress ${e.target.value}`));
$('press-double').addEventListener('change', (e) => send(`doubletap ${e.target.value}`));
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

// ---- Presets: presets/<chain>/<name>.preset (WORKFLOW.md): everything but the triggers ----

let presetList = [];  // This chain's: [{name, display, builtin}]
envStatusReady = true;
const selectedPreset = () => presetList.find((pr) => pr.name === $('preset-select').value) ?? null;

async function buildPresets() {
  const chain = state.chain;
  presetList = chain ? await lib.list('preset', chain) : [];
  const sel = $('preset-select');
  sel.innerHTML = '';
  if (!presetList.length) sel.append(h('option', { value: '', textContent: `No presets for ${chain || 'this chain'} yet` }));
  const def = chainDefault();
  for (const pr of presetList) {
    sel.append(h('option', { value: pr.name, textContent: pr.display + (pr.builtin ? ' (built in)' : '') + (pr.name === def ? '  ★ default' : '') }));
  }
  if (presetList.some((pr) => pr.name === session.preset?.name)) sel.value = session.preset.name;
  $('preset-count').textContent = `${presetList.length} for ${chain || '?'} · in ${lib.where}`;
  for (const id of ['preset-load', 'preset-edit', 'preset-download', 'preset-delete']) $(id).disabled = !presetList.length;
}

async function readPreset(name, chain = state.chain) {
  const text = await lib.read('preset', name, chain);
  return { name, text, ...parseCommands(text) };
}

async function loadPreset(entry) {
  if (!(await keepWork('preset'))) return;
  let pr;
  try { pr = await readPreset(entry.name); } catch (e) { log('preset: ' + e.message, 'err'); return; }
  // Triggers are the instrument's, not the preset's: a preset older than that split has them, and they're skipped
  const lines = pr.lines.filter((l) => !isTriggerLine(l) && !/^chain /.test(l));
  if (lines.length < pr.lines.length - pr.lines.filter((l) => /^chain /.test(l)).length) {
    log(`preset '${pr.name}': skipped its trigger settings (the Triggers screen has those)`, 'info');
  }
  // A whole-state preset (it starts its routes over) that doesn't name a parameter is older than it (a new
  // setting such as clip.bias): that parameter goes back to its default, as the preset was made without it
  if (lines.includes('unroute all')) {
    const named = new Set(lines.map((l) => l.split(/\s+/)).filter((w) => w[0] === 'set').map((w) => w[1]));
    const missing = state.params.filter((p) => !named.has(p.id) && !isTriggerId(p.id) && Math.abs(p.value - p.def) > 1e-9);
    lines.unshift(...missing.map((p) => `set ${p.id} ${fmt(p.def)}`));
  }
  let errors = 0;
  await applyingDo(async () => {
    for (const line of lines) {
      const r = await send(line);
      if (!r.ok) { errors++; log(`preset '${pr.name}': ${line}: ${r.error}`, 'err'); }
    }
    if (link.connected) await sync();
    else state.changed('all');
  });
  await buildPresets();
  session.openPreset({ name: pr.name, builtin: entry.builtin, madeFor: pr.meta.chain || state.chain });
  await setPresetBaseline();
  log(`loaded preset '${pr.meta.name || pr.name}'` + (errors ? ` with ${errors} errors` : ''), errors ? 'err' : 'info');
}

// The preset as loaded or last saved (or the chain's start-up settings), for Undo changes
let presetBaseline = [];
async function setPresetBaseline() { presetBaseline = await presetNow(); }

$('preset-undo').addEventListener('click', async () => {
  if (!session.preset?.dirty) { log('no changes to undo', 'info'); return; }
  const what = session.preset.name ? `'${presetList.find((p) => p.name === session.preset.name)?.display ?? session.preset.name}' was loaded or saved`
    : 'the chain started';
  if (!confirm(`Undo every change since ${what}? This can't be undone.`)) return;
  await applyingDo(async () => {
    for (const line of presetBaseline) await send(line);
    if (link.connected) await sync();
    else state.changed('all');
  });
  session.presetReverted();
  log('preset changes undone', 'info');
});

// The current settings as a preset's lines
async function presetNow() {
  let lines = state.dump();
  if (link.connected) {
    const r = await link.command('dump', { quiet: true });
    if (r.ok) lines = r.lines;
  }
  return presetLines(lines);
}

// Saves the settings: over the preset open, or (new, built in, or asNew) under a name asked for. True if saved
async function savePreset(asNew = false) {
  const chain = state.chain;
  let name = session.preset?.name ?? '';
  let label = presetList.find((p) => p.name === name)?.display ?? name;
  if (asNew || !name || lib.isBuiltin('preset', name, chain) || session.preset?.madeFor !== chain) {
    label = prompt(`A name for this ${chain} preset:`, '')?.trim();
    if (!label) return false;
    name = fileName(label);
    if (await lib.exists('preset', name, chain)) {
      if (lib.isBuiltin('preset', name, chain)) { log(`${name} is built in: pick another name`, 'err'); return false; }
      if (!confirm(`Replace preset '${name}'?`)) return false;
    }
  }
  const lines = await presetNow();
  try {
    await lib.save('preset', name, writeCommands({ name: label, chain }, lines), { chain, overwrite: true });
  } catch (e) {
    log('preset: ' + e.message, 'err');
    return false;
  }
  await buildPresets();
  session.presetSaved(name, chain);
  presetBaseline = lines;
  log(`saved presets/${chain}/${name}.preset in ${lib.where}`, 'info');
  return true;
}

$('preset-load').addEventListener('click', () => { const pr = selectedPreset(); if (pr) loadPreset(pr); });
$('preset-save').addEventListener('click', () => savePreset(false));
$('preset-saveas').addEventListener('click', () => savePreset(true));
$('preset-edit').addEventListener('click', async () => {
  const entry = selectedPreset();
  if (!entry) return;
  const pr = await readPreset(entry.name);
  if (entry.builtin) { showModal(pr.text); return; }
  const text = prompt(`Commands of '${pr.meta.name || pr.name}' (one per line in the file; edit here as ' | '-separated):`,
    pr.lines.join(' | '));
  if (text === null) return;
  const lines = text.split('|').map((l) => l.trim()).filter(Boolean);
  await lib.save('preset', pr.name, writeCommands(pr.meta, lines), { chain: state.chain, overwrite: true });
  log(`saved presets/${state.chain}/${pr.name}.preset`, 'info');
});
$('preset-download').addEventListener('click', async () => {
  const entry = selectedPreset();
  if (entry) download(entry.name + '.preset', (await readPreset(entry.name)).text.trimEnd());
});
$('preset-delete').addEventListener('click', async () => {
  const entry = selectedPreset();
  if (!entry || entry.builtin) { if (entry) log(`${entry.name} is built in`, 'err'); return; }
  if (!confirm(`Delete preset '${entry.display}'?`)) return;
  await lib.remove('preset', entry.name, state.chain);
  if (session.preset?.name === entry.name) session.closePreset();
  buildPresets();
});
$('preset-import').addEventListener('click', () => $('preset-file').click());
$('preset-file').addEventListener('change', async (e) => {
  let n = 0;
  for (const f of e.target.files) {
    const { meta, lines } = parseCommands(await f.text());
    const chain = meta.chain || presetChainOf(lines) || state.chain;
    const label = meta.name || f.name.replace(/\.(preset|txt)$/, '');
    try {
      await lib.save('preset', fileName(label), writeCommands({ name: label, chain }, presetLines(lines)), { chain, overwrite: true });
      n++;
    } catch (err) {
      log(`${f.name}: ${err.message}`, 'err');
    }
  }
  buildPresets();
  log(`imported ${n} presets into ${lib.where}`, 'info');
  e.target.value = '';
});

const presetChainOf = (lines) => lines.find((l) => l.startsWith('chain '))?.slice(6).trim() ?? '';

// Presets kept in this browser before files (localStorage 'pedal.presets'): into the library, once
async function movePresetsFromStorage() {
  const OLD = 'pedal.presets';
  let old;
  try { old = JSON.parse(localStorage.getItem(OLD) || '[]'); } catch { return; }
  if (!old.length) return;
  let n = 0;
  for (const pr of old) {
    const { lines } = parseCommands(pr.text);
    const chain = presetChainOf(lines);
    if (!chain) continue;
    try {
      let name = fileName(pr.name);
      if (await lib.exists('preset', name, chain)) name = fileName(pr.name + ' old');
      await lib.save('preset', name, writeCommands({ name: pr.name, chain }, presetLines(lines)), { chain, overwrite: true });
      n++;
    } catch { /* kept in pedal.presets.old */ }
  }
  localStorage.setItem(OLD + '.old', localStorage.getItem(OLD));
  localStorage.removeItem(OLD);
  if (n) log(`moved ${n} presets from this browser's old list into ${lib.where}`, 'info');
}

// ---- A built-in chain's default preset (named in its setup commands) ----

const chainDefault = () => chains.find((c) => c.name === state.chain)?.preset ?? null;


function download(name, text) {
  const a = h('a', { href: URL.createObjectURL(new Blob([text + '\n'], { type: 'text/plain' })), download: name });
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

// ---- Keeping the views up to date ----

let rebuildQueued = false;
let presetChainSeen = '';
state.addEventListener('change', (e) => {
  const what = e.detail;
  if (what === 'all' && state.chain !== presetChainSeen) {
    // Another chain: it starts with its default preset (or none), whatever was open
    presetChainSeen = state.chain;
    const def = chainDefault();
    if (def) session.openPreset({ name: def, madeFor: state.chain });
    else session.closePreset();
    presetBaseline = presetLines(state.dump());
  } else if (what !== 'all' && what !== 'all-routes-view' && !applying) {
    if (what.startsWith('param:') && isTriggerId(what.slice(6))) session.editTrigger();
    else session.editPreset();
  }
  if (what === 'all' || what === 'routes' || what === 'all-routes-view' || what.startsWith('range:')) {
    // Several route commands in a row: rebuild once, after the last
    if (!rebuildQueued) {
      rebuildQueued = true;
      queueMicrotask(() => { rebuildQueued = false; buildPedalSetup(); buildParams(); loadModuleClasses(state.chain); });
    }
  } else if (what.startsWith('param:')) {
    const id = what.slice(6);
    rows.get(id)?.update();
    if (/^env[12]\./.test(id)) { drawEnvCurves(); showLfos(); }  // The curves, and the trigger marks in Play
    if (id.endsWith('.sync')) rows.get(id.replace(/sync$/, 'rate'))?.update();
  } else if (what === 'bpm') {
    for (const p of state.params) if (p.key === 'rate' && hasSync(p.module)) rows.get(p.id)?.update();
  }
  showChain();
  showRenderWhat();
  soundChanged();
  if (document.activeElement !== $('bpm')) $('bpm').value = fmt(state.bpm);
  refreshPedal();
  if (what === 'all') { buildPresets(); showEnvelopeInfo(); updatePitchButton(); }
});

// ---- Chain editor ----

const editor = new GraphEditor($('graph'));
let editing = { name: '', generated: false, dirty: false };

function chainMsg(text, err = false) {
  $('chain-msg').textContent = text;
  $('chain-msg').classList.toggle('err', err);
}

// The sidebar's sections and folders remember whether they're open
const SIDEBAR_KEY = 'pedal.sidebar';
const sidebarOpen = (() => { try { return JSON.parse(localStorage.getItem(SIDEBAR_KEY) || '{}'); } catch { return {}; } })();
function remembered(details, key, byDefault = true) {
  details.open = sidebarOpen[key] ?? byDefault;
  details.addEventListener('toggle', () => {
    if (details.dataset.searching) return;  // Opened by a search, not by the user
    if (details.autoOpened) { details.autoOpened = false; return; }  // Opened to show the chain on screen
    sidebarOpen[key] = details.open;
    try { localStorage.setItem(SIDEBAR_KEY, JSON.stringify(sidebarOpen)); } catch { /* private window */ }
  });
  return details;
}
for (const d of document.querySelectorAll('#chain-sidebar .sb-sec')) remembered(d, 'sec:' + d.dataset.sec);

// The effects' groups, in this order: by what they do (an effect can be in several), or by whose code they are. Each
// effect's header says which it's in (serve.py's module_tags); one that doesn't goes under its kind
const TYPE_ORDER = ['Drive', 'Amp & Cab', 'Dynamics', 'EQ & Filters', 'Modulation', 'Pitch', 'Delay', 'Reverb', 'Ambient',
  'Tape & Lo-Fi', 'Rhythm & Loop', 'Sources', 'Mixing'];
const SOURCE_ORDER = ['Built in'];  // Then the others by name
const KIND_GROUPS = { effect: 'Other effects', source: 'Sources', mixer: 'Mixing' };
const GROUP_BY_KEY = 'pedal.groupBy';
$('palette-by').value = localStorage.getItem(GROUP_BY_KEY) === 'source' ? 'source' : 'type';
$('palette-by').addEventListener('change', () => { localStorage.setItem(GROUP_BY_KEY, $('palette-by').value); buildPalette(); });

// Why a chain of just this effect can't go on the v3.x pedal ('' if it can, or if it isn't known)
function tooBig(cls) {
  const why = [];
  const keys = cpu?.flash?.base && flashKeys(cls), ram = cpu?.ram?.modules?.[cls];
  const flashPct = keys ? pctOf(cpu.flash.base.bytes + flashOf(keys), HARDWARE.v3.flash) : 0;
  const ramPct = ram == null ? 0 : pctOf(cpu.ram.base + ram, HARDWARE.v3.ram);
  if (flashPct > 100) why.push(`flash ${flashPct.toFixed(0)}%`);
  if (ramPct > 100) why.push(`RAM ${ramPct.toFixed(0)}%`);
  return why.join(', ');
}
// The CPU it needs at its worst settings, with the engine's, if the hardware chosen hasn't that much (else 0)
function tooSlow(cls) {
  const pct = share(cpuOf(cls)) + share(cpuBase());
  return pct > 100 ? pct : 0;
}

function buildPalette() {
  const pal = $('palette');
  const query = $('palette-search').value.trim().toLowerCase();
  const by = $('palette-by').value;
  const items = [
    ...modules.map((m) => ({ ...m, key: m.cls, cpu: cpuOf(m.cls), big: target() === 'v4' ? '' : tooBig(m.cls), slow: tooSlow(m.cls),
      add: () => editor.addNode(m.kind, m) })),
    { key: 'multiply', name: '× Multiply (ring mod)', kind: 'mixer', groups: ['Mixing', 'Modulation'], source: 'Built in',
      desc: 'A × B: one input times the other (ring modulation)', add: () => editor.addNode('multiply') },
  ].filter((it) => !query || `${it.name} ${it.key} ${it.desc} ${it.source} ${it.groups.join(' ')}`.toLowerCase().includes(query))
    .sort((a, b) => a.name.localeCompare(b.name));
  const groups = new Map((by === 'source' ? SOURCE_ORDER : TYPE_ORDER).map((g) => [g, []]));
  const sources = by === 'source' ? [...new Set(items.map((it) => it.source))].sort((a, b) => a.localeCompare(b)) : [];
  for (const g of sources) if (!groups.has(g)) groups.set(g, []);
  for (const it of items) {
    const own = by === 'source' ? [it.source] : it.groups.length ? it.groups : [KIND_GROUPS[it.kind] ?? 'Other effects'];
    for (const g of own) {
      if (!groups.has(g)) groups.set(g, []);
      groups.get(g).push(it);
    }
  }
  pal.replaceChildren();
  for (const [g, list] of groups) {
    if (!list.length) continue;
    const d = remembered(h('details', {}), (by === 'source' ? 'src:' : 'fx:') + g, by !== 'source' || g === 'Built in');
    if (query) { d.dataset.searching = '1'; d.open = true; }
    d.append(h('summary', {}, h('span', { className: 'folder-name', textContent: g }), h('span', { className: 'count', textContent: list.length })));
    const kids = h('div', { className: 'children' });
    for (const it of list) {
      const b = h('button', { className: 'item', title: [it.desc || it.name, it.source !== 'Built in' && `From ${it.source} (${it.license})`,
        it.big && `Virtual pedal only: too much for the v3.x pedal (${it.big})`,
        it.slow && `Too slow for ${TARGETS[target()].short} at its most demanding settings (CPU ${it.slow.toFixed(0)}%): it may need lighter ones`].filter(Boolean).join('\n') },
        h('span', { className: 'label', textContent: it.name }),
        ...(by === 'type' && it.source !== 'Built in' ? [h('span', { className: 'src', textContent: it.source })] : []),
        ...(it.big ? [h('span', { className: 'tag warn', textContent: 'virtual only' })] : it.slow ? [h('span', { className: 'tag warn', textContent: 'heavy' })] : []),
        h('span', { className: 'cpu', textContent: it.cpu ? `${pctText(it.cpu)}${it.cpu.approx ? ' ≈' : ''}` : '' }));
      b.addEventListener('click', it.add);
      kids.append(b);
    }
    d.append(kids);
    pal.append(d);
  }
  if (!items.length) pal.append(h('div', { className: 'empty', textContent: 'No effect matches' }));
}
$('palette-search').addEventListener('input', buildPalette);

// ---- Chains: the built-in ones (the server's) and the user's (chains/<name>.chain) ----

let userChains = [];  // [{name, display}]
const isUserChain = (name) => userChains.some((c) => c.name === name);

async function refreshUserChains() {
  userChains = (await lib.list('chain')).filter((e) => !e.builtin && !chains.some((c) => c.name === e.name));
  chainFolders = await lib.chainFolders();
  buildChainList();
}

// What a user chain starts with: its start-up preset's lines (presets/<chain>/), then its triggers'
async function startupOf(name, startup) {
  const read = async (kind, n, chain) => {
    if (!n) return [];
    try { return parseCommands(await lib.read(kind, n, chain)).lines; } catch {
      log(`${name} starts with ${kind} ${n}, which isn't there any more: left out`, 'err');
      return [];
    }
  };
  return startupLines(await read('preset', startup.preset, name), await read('trigger', startup.trigger));
}

// One of the user's chains, sent to the server to build (again only when it changed)
const sentChains = new Map();
async function toServer(name) {
  if (!isUserChain(name)) return;
  const c = parseChain(await lib.read('chain', name), name);
  const graph = { ...c.graph, setup: await startupOf(name, c.startup), envelope: 'default' };
  const key = JSON.stringify(graph);
  if (sentChains.get(name) === key) return;
  await api('chain-cache', { name, graph, source: generate(name, graph, modules) });
  sentChains.set(name, key);
}

// The chain list (the sidebar's Select Chain): the user's folders, their chains with no folder, then the built-in
// ones. Clicking one opens it on every screen
// loading: a chain on its way; offPedal: a pedal is connected and the Chain screen works on this other chain
const chainPick = { loading: '', offPedal: '' };
const chainListShows = { chain: null, dirty: false };  // What the list was drawn for
let chainFolders = [];
function buildChainList() {
  const tree = $('chain-tree');
  const real = link.connected && !link.virtual;
  const row = (c) => {
    const current = c.name === shownChain();
    const b = h('button', { className: 'item' + (current ? ' selected' : '') + (c.name === chainPick.loading ? ' loading' : ''),
      title: c.name, role: 'treeitem' }, h('span', { className: 'label', textContent: c.display ?? c.name }));
    if (current && session.chainDirty) b.append(h('span', { className: 'dot', textContent: '●', title: 'unsaved changes' }));
    if (real && c.name === state.chain) b.append(h('span', { className: 'tag', textContent: 'on pedal', title: 'The chain the pedal runs' }));
    b.addEventListener('click', () => pickChain(c.name));
    return b;
  };
  const folder = (name, list, key, { del = false, open = true } = {}) => {
    const d = remembered(h('details', {}), key, open);
    const sum = h('summary', {}, h('span', { className: 'folder-name', textContent: name }), h('span', { className: 'count', textContent: list.length }));
    if (del && !list.length) {
      const x = h('button', { className: 'folder-del', textContent: '✕', title: `Delete the empty folder ${name}` });
      x.addEventListener('click', async (e) => {
        e.preventDefault();
        try { await lib.removeChainFolder(name); } catch (err) { chainMsg(err.message, true); }
        await refreshUserChains();
      });
      sum.append(x);
    }
    d.append(sum, h('div', { className: 'children' }, ...(list.length ? list.map(row) : [h('div', { className: 'empty', textContent: 'empty' })])));
    // The folder holding the chain on screen opens, so it can be seen (not remembered as opened)
    if (list.some((c) => c.name === shownChain()) && !d.open) { d.autoOpened = true; d.open = true; }
    return d;
  };
  const parts = chainFolders.map((f) => folder(f, userChains.filter((c) => c.folder === f), 'folder:' + f, { del: true }));
  parts.push(...userChains.filter((c) => !chainFolders.includes(c.folder)).map(row));
  parts.push(folder('Built in', chains, 'folder:builtin', { open: false }));
  // A pedal's chain this helper doesn't have
  if (state.chain && ![...userChains, ...chains].some((c) => c.name === state.chain)) parts.push(row({ name: state.chain }));
  tree.replaceChildren(...parts);
  chainListShows.chain = shownChain() + '|' + state.chain + '|' + real;
  chainListShows.dirty = session.chainDirty;
  showPedalChainNote();
  showChainFolder();
  showChain();
}

// The chain settings' Folder picker: where the chain on screen is listed
function showChainFolder() {
  const sel = $('chain-folder');
  const now = editing.folder ?? '';
  sel.replaceChildren(h('option', { value: '', textContent: 'None' }), ...chainFolders.map((f) => h('option', { value: f, textContent: f })),
    h('option', { value: '\u0000new', textContent: 'New folder…' }));
  sel.value = chainFolders.includes(now) ? now : '';
}
$('chain-folder').addEventListener('change', async () => {
  let f = $('chain-folder').value;
  if (f === '\u0000new') {
    f = await newChainFolder();
    if (f === null) { showChainFolder(); return; }
  }
  editing.folder = f;
  // A saved chain of the user's moves now (only the list changes); otherwise it goes there when saved
  if (isUserChain(editing.name) && !session.chainDirty) {
    try {
      const file = parseChain(await lib.read('chain', editing.name), editing.name);
      await lib.save('chain', editing.name, writeChain({ ...file, folder: f }), { overwrite: true });
      chainMsg(f ? `moved to ${f}` : 'moved out of its folder');
    } catch (e) { chainMsg(e.message, true); }
  } else chainMsg(`goes in ${f || 'no folder'} when saved`);
  await refreshUserChains();
});

// Asks for a folder name and makes it. The name, or null if cancelled or refused
async function newChainFolder() {
  const name = prompt('A name for the folder (letters, digits, spaces, - and _):', '')?.trim();
  if (!name) return null;
  try { await lib.addChainFolder(name); } catch (e) { chainMsg(e.message, true); return null; }
  sidebarOpen['folder:' + name] = true;
  await refreshUserChains();
  return name;
}
$('chain-newfolder').addEventListener('click', newChainFolder);

// A pedal connected, and the Chain screen on another chain than the pedal's: says so
function showPedalChainNote() {
  const note = $('chain-pedal-note');
  const other = link.connected && !link.virtual && session.chain && session.chain.name !== state.chain;
  note.hidden = !other;
  if (!other) return;
  const back = h('button', { textContent: `Back to '${state.chain}'` });
  back.addEventListener('click', () => pickChain(state.chain));
  const flash = h('button', { className: 'primary', textContent: 'Build + flash' });
  flash.addEventListener('click', () => $('chain-flash').click());
  note.replaceChildren(h('span', { textContent: `⚠ The pedal runs '${state.chain}'. '${session.chain.name}' is only on screen: `
    + 'Build + flash puts it on the pedal (the pedal restarts with it). Until then the Preset and Triggers screens stay on '
    + `'${state.chain}'.` }), flash, back);
}

let editorOpening = null;  // The chain editor opening the chain picked
function showChain() {
  // Called on every change of the model: the list is drawn again only when the chain or its unsaved dot changed
  if (chainListShows.chain !== shownChain() + '|' + state.chain + '|' + (link.connected && !link.virtual)
    || chainListShows.dirty !== session.chainDirty) { buildChainList(); return; }
  showChainTitle();
  // The chain editor follows the chain playing, unless it has unsaved changes or another was opened to work on
  if (state.chain && state.chain !== editorChain && chains.length && !chainPick.offPedal) {
    if (session.chainDirty) chainMsg(`unsaved changes to ${editing.name}: ${state.chain} is the chain playing`, true);
    else editorOpening = openInEditor(state.chain);
  }
}

// The chain on screen's name: in the toolbar and the sidebar's Chain section
function showChainTitle() {
  const name = $('chain-name').value.trim() || editing.name || '';
  $('sb-chain-name').textContent = name;
  $('chain-title').replaceChildren(name, ...(session.chainDirty ? [h('span', { className: 'dot', textContent: '●', title: 'unsaved changes' })] : []));
}
$('chain-name').addEventListener('input', showChainTitle);

// ---- CPU: what each module costs on the pedal (tools/bench/cpu.json), added up for the chain being edited ----

let cpu = null;  // cpu.json: {clockHz, pc: {factor, base, baseFactor, ...}, pedalBase, modules: {cls: {pc, pedal, ...}}}

// The hardware the budget is for. Costs are kept as pedal cycles per second of audio (STM32H7B0, measured or
// estimated) and as this PC's ns per second; the GD32H7 is a Cortex-M7 too, so it is taken to need the same cycles.
const TARGETS = {
  v3: { label: 'v3.x: STM32H7B0, 280 MHz', short: 'the STM32H7B0', hz: 280e6,
    about: 'The pedal as built (GuitarPedal v3.x): STM32H7B0, Cortex-M7 at 280 MHz, 128 kB flash, 1 MB RAM.' },
  v4: { label: 'v4.0: GD32H7, 600 MHz', short: 'the GD32H7', hz: 600e6,
    about: 'GuitarPedal v4.0, planned: GD32H7, Cortex-M7 at 600 MHz. Taken to need the same cycles as the STM32H7B0 (same core; '
      + 'its caches and flash differ), so every figure is an estimate until there is a board to measure.' },
  pc: { label: 'This laptop', short: 'this laptop', pc: true,
    about: 'This computer running the virtual pedal: one core, timed by tools/bench/bench.py. The pitch detector is scaled from its operation count.' },
};
const target = () => (session.mode === 'virtual' && !hosted ? 'pc' : session.hardware || 'v3');
const CPU_BUDGET_KEY = 'pedal.cpuBudget';
const cpuBudget = () => +(localStorage.getItem(`${CPU_BUDGET_KEY}.${target()}`) || 80);
const pcFactor = () => cpu?.pc?.factor || 20;  // Pedal cycles per PC ns, for effects
// A cost ({cycles, ns}) as a share of the target's CPU, in percent
function share(c, t = target()) {
  if (!c) return 0;
  return TARGETS[t].pc ? 100 * (c.ns ?? c.cycles / pcFactor()) / 1e9 : 100 * c.cycles / TARGETS[t].hz;
}
const pctText = (c) => `${share(c).toFixed(TARGETS[target()].pc ? 2 : 1)}%`;
// A module's worst case: measured on the pedal if it has been, else estimated from this PC. approx: not
// measured on the target itself
function cpuOf(cls) {
  const e = cpu?.modules?.[cls];
  if (!e || (e.pedal == null && e.pc == null)) return null;
  const ns = e.pc != null ? e.pc / pcFactor() : e.pedal / pcFactor();
  const t = target();
  if (e.pedal != null) {
    return { cycles: e.pedal, ns, approx: t !== 'v3', worst: e.pedalWorst,
      from: `measured on the pedal (${e.pedalChain}, ${e.pedalDate})` + (t === 'v4' ? ', as GD32H7 cycles' : '') };
  }
  return { cycles: e.pc, ns, approx: t !== 'pc', worst: e.pcWorst, from: `estimated from this PC (${cpu.pc?.date})` };
}
const cpuBase = () => ({ cycles: cpu?.pedalBase?.cycles ?? cpu?.pc?.base ?? 0,
  ns: (cpu?.pc?.base ?? 0) / (cpu?.pc?.baseFactor || 3), approx: !cpu?.pedalBase || target() !== 'v3' });

// The pitch detector: its operations per second, from a short render with the settings (cached), at about 1.75
// cycles each on a Cortex-M7 (as the Pitch tab estimates; "bench pitch" on the pedal measures it)
const PITCH_OPS_KEY = 'pedal.pitchOps';
const pitchOps = (() => { try { return JSON.parse(localStorage.getItem(PITCH_OPS_KEY) || '{}'); } catch { return {}; } })();
const pitchPending = new Set();
function pitchCpu(settings) {
  if (!settings) return null;
  const ops = pitchOps[settings];
  if (ops == null) {
    if (!pitchPending.has(settings) && state.chain) {
      pitchPending.add(settings);
      api('render', { chain: state.chain, input: 'gen:pluck:110', commands: [], at: [], len: 0.3, tail: 0, pitch: settings })
        .then((r) => {
          if (r.ok && r.pitch?.ops) {
            pitchOps[settings] = r.pitch.ops;
            localStorage.setItem(PITCH_OPS_KEY, JSON.stringify(pitchOps));
          }
        })
        .catch(() => {})
        .finally(() => { pitchPending.delete(settings); showInspector(); });
    }
    return { pending: true };
  }
  return { cycles: ops * 1.75, ns: ops * 1.75 / pcFactor(), approx: true, ops };
}
const presetNameOf = (settings) => pitchPresets.find((p) => p.settings.trim() === settings)?.name;

// A node's cost: its class's worst case, and for a Synth only the voices the chain's pitch settings allow (it
// was timed with all six sounding)
function nodeCpu(n, graph) {
  const c = cpuOf(n.cls);
  if (!c || !FOLLOWS_PITCH.has(n.cls)) return c;
  const voices = pitchVoices(chainExtras(graph).pitch);
  return { ...c, cycles: c.cycles * voices / 6, ns: c.ns * voices / 6, approx: true, worst: `${voices} voice${voices > 1 ? 's' : ''}, ${c.worst}` };
}
function chainCpu(graph) {
  const rows = graph.nodes.filter((n) => n.cls).map((n) => ({ n, c: nodeCpu(n, graph) }));
  const pitch = pitchCpu(chainExtras(graph).pitch);
  const total = share(cpuBase()) + rows.reduce((s, r) => s + share(r.c), 0) + (pitch?.pending ? 0 : share(pitch));
  return { rows, total, pitch, unknown: rows.filter((r) => !r.c).length };
}
// Flash: the base every firmware has, plus the chain's modules' code, each source file once (Bpf, Hpf and Lpf share
// theirs), plus the pitch detector if the chain has one. From linker maps (tools/bench/bench.py): every Build adds
// what it links, Measure on this PC sizes every module
const kB = (bytes) => `${(bytes / 1024).toFixed(1)} kB`;
const pctOf = (n, cap) => (100 * n) / cap;
const flashKeys = (cls) => cpu?.flash?.modules?.[cls] ?? null;
const flashOf = (keys) => keys.reduce((s, k) => s + (cpu.flash.objects?.[k] ?? 0), 0);
function chainFlash(graph) {
  const f = cpu?.flash;
  if (!f?.base) return null;
  const keys = new Set(), unknown = [];
  for (const n of graph.nodes.filter((x) => x.cls)) {
    const ks = flashKeys(n.cls);
    if (!ks) unknown.push(n.cls);
    else ks.forEach((k) => keys.add(k));
  }
  const pitch = Boolean(chainExtras(graph).pitch);
  if (pitch) (f.pitch ?? []).forEach((k) => keys.add(k));
  const pitchKnown = !pitch || (f.pitch ?? []).some((k) => f.objects?.[k]);
  return { bytes: f.base.bytes + flashOf([...keys]), unknown, pitch, pitchKnown, built: f.builds?.[editorChain] };
}

// RAM: the base, plus each module of the chain (two of the same take twice as much)
function chainRam(graph) {
  const r = cpu?.ram;
  if (!r) return null;
  const sizes = graph.nodes.filter((n) => n.cls).map((n) => [n.cls, r.modules[n.cls]]);
  return { bytes: r.base + sizes.reduce((t, [, b]) => t + (b ?? 0), 0), unknown: sizes.filter(([, b]) => b == null).map(([c]) => c) };
}

editor.costText = (n) => { const c = n.cls && nodeCpu(n, editor.graph); return c ? ` · ${pctText(c)}` : ''; };

function cpuBox() {
  const { rows, total, pitch, unknown } = chainCpu(editor.graph);
  const t = target();
  const budget = cpuBudget();
  const used = total;
  const box = h('div', { className: 'cpu-box' });
  const targetSel = h('span', { className: 'hint', textContent: TARGETS[t].label,
    title: 'The hardware the budget is for: change it in the header (the virtual pedal: this computer)' });
  const head = h('div', { className: 'cpu-head' },
    h('b', { className: used > 100 ? 'over' : '', textContent: `CPU ~${used.toFixed(1)}%` }),
    h('span', { className: 'hint', textContent: ` of ${budget}% budget · ${Math.max(0, budget - used).toFixed(1)}% left` }));
  const bar = h('div', { className: 'cpu-bar', title: 'Each module at its worst settings, plus the base every chain has and the pitch detector. The line is the budget' });
  bar.append(h('div', { className: 'cpu-fill' + (used > budget ? ' over' : '') }), h('div', { className: 'cpu-mark' }));
  bar.firstChild.style.width = `${Math.min(100, used)}%`;
  bar.lastChild.style.left = `${budget}%`;
  // The real load the pedal measured, at the settings it had then: the estimate above is every module at its worst
  const nowRun = cpu?.pedalNow?.[editorChain];
  const nowLine = nowRun && h('div', { className: 'cpu-now', title: `bench fx on the pedal (${nowRun.date}): the whole engine, the chain at its settings then. `
      + 'Settings that cost more (a harder clip, a steeper filter) raise it, up to the worst-case estimate above' },
    h('span', { textContent: 'Measured now ' }), h('b', { textContent: share({ cycles: nowRun.cycles }).toFixed(1) + '%' }),
    h('span', { className: 'hint', textContent: ` on the pedal, ${nowRun.date}, at its settings then${t === 'v4' ? ' (its cycles on the GD32H7)' : ''}` }));
  // Flash: the chain's estimate, and its last build's real size
  const fl = chainFlash(editor.graph);
  // What the v3.x pedal has: the v4.0's isn't settled yet, and the virtual pedal has plenty
  const memory = (name, use, cap, title, more) => {
    const pct = pctOf(use.bytes, cap), over = use.bytes > cap;
    const bar = h('div', { className: 'cpu-bar', title }, h('div', { className: 'cpu-fill' + (over ? ' over' : '') }));
    bar.firstChild.style.width = `${Math.min(100, pct)}%`;
    return [h('div', { className: 'cpu-head' }, h('b', { className: over ? 'over' : '', textContent: `${name} ~${pct.toFixed(0)}%` }),
      h('span', { className: 'hint', textContent: ` ${kB(use.bytes)} of ${kB(cap)}${t === 'v3' ? '' : ' (the v3.x pedal\'s)'} · `
        + (over ? `${kB(use.bytes - cap)} too much` : `${kB(cap - use.bytes)} left`) + more
        + (use.unknown.length ? ` · not sized yet: ${use.unknown.join(', ')}` : '') })), bar];
  };
  const ram = chainRam(editor.graph);
  const flashRows = fl ? memory('Flash', fl, HARDWARE.v3.flash,
    'The base every firmware has (the HAL, the engine, the C library), the modules\' code (a file several share counts once) and the pitch detector',
    (fl.built ? ` · last build ${kB(fl.built.bytes)}` : '') + (fl.pitchKnown ? '' : ' · pitch detection not sized yet (build a chain with it)')) : [];
  const ramRows = ram ? memory('RAM', ram, HARDWARE.v3.ram, 'What the engine and each module keep: delays and reverbs take the most', '') : [];
  const tooMuch = [fl && fl.bytes > HARDWARE.v3.flash && 'flash', ram && ram.bytes > HARDWARE.v3.ram && 'RAM'].filter(Boolean);
  const warning = tooMuch.length && t !== 'v4' ? h('p', { className: 'hint err', textContent: `Too much ${tooMuch.join(' and ')} for the v3.x pedal: `
    + 'this chain can\'t be flashed. It does play in the virtual pedal and in Sample mode.' }) : null;
  const list = h('div', { className: 'cpu-list' });
  const base = cpuBase();
  const flashCell = (bytes) => h('span', { className: 'hint flash-kb', textContent: bytes == null ? '' : kB(bytes) });
  list.append(h('div', { title: 'The mod matrix, LFOs, envelopes: every chain has these (measured with 4 LFOs and 2 envelopes)' },
    h('span', { textContent: 'base' }), h('span', { className: 'hint', textContent: 'every chain' }),
    h('span', { textContent: pctText(base) + (base.approx ? ' ≈' : '') }), flashCell(cpu?.flash?.base?.bytes)));
  const ex = chainExtras(editor.graph);
  if (ex.pitch) {
    const name = presetNameOf(ex.pitch) ?? 'custom';
    list.append(h('div', { title: pitch.pending ? 'Working out its cost…' : `About ${(pitch.ops / 1e6).toFixed(1)} M operations a second, ~1.75 cycles each: an estimate. Its settings: ${ex.pitch}` },
      h('span', { textContent: 'pitch' }), h('span', { className: 'hint', textContent: name }),
      h('span', { textContent: pitch.pending ? '…' : pctText(pitch) + ' ≈' }),
      flashCell(cpu?.flash?.pitch && fl?.pitchKnown ? flashOf(cpu.flash.pitch) : null)));
  }
  for (const { n, c } of rows) {
    list.append(h('div', { title: c ? `${c.from}; worst with ${c.worst}` : 'Not measured yet: Measure on this PC' },
      h('span', { textContent: n.name }), h('span', { className: 'hint', textContent: n.cls }),
      h('span', { textContent: c ? pctText(c) + (c.approx ? ' ≈' : '') : '?' }),
      flashCell(flashKeys(n.cls) ? flashOf(flashKeys(n.cls)) : null)));
  }
  const budgetIn = h('input', { type: 'number', min: 5, max: 100, step: 5, value: budget, title: `How much of ${TARGETS[t].short}'s CPU the chain may use: room is left for the rest (the UI, control, spikes)` });
  budgetIn.addEventListener('change', () => { localStorage.setItem(`${CPU_BUDGET_KEY}.${t}`, String(+budgetIn.value || 80)); showInspector(); });
  const pcBtn = h('button', { className: 'local-only', textContent: 'Measure on this PC', title: 'Build every module into a test chain on this PC and time each at its worst settings, and size each one\'s flash (python tools/bench/bench.py). '
    + 'For the pedals, scaled by factors calibrated against what the pedal measured (playground all off and all on)' });
  pcBtn.addEventListener('click', async () => {
    pcBtn.disabled = true; pcBtn.textContent = 'Measuring…';
    try { cpu = await api('cpu/pc', {}); editor.draw(); buildPalette(); showInspector(); }
    catch (e) { log(e.message, 'err'); pcBtn.disabled = false; pcBtn.textContent = 'Measure on this PC'; }
  });
  const real = link.connected && !link.virtual;
  const pedalBtn = h('button', { textContent: 'Measure on pedal', disabled: !real || editorChain !== state.chain,
    title: real ? (editorChain === state.chain ? 'Run bench fx on the pedal: every module of its chain at its worst settings (the audio clicks while it runs)' : 'Open the chain the pedal runs to measure it')
      : 'Connect the pedal (not the virtual one) to measure the modules of the chain flashed on it' });
  pedalBtn.addEventListener('click', () => measureOnPedal(pedalBtn));
  box.append(h('div', { className: 'row-controls small' }, h('label', { title: TARGETS[t].about }, 'For ', targetSel)), head, bar, ...(nowLine ? [nowLine] : []), ...flashRows, ...ramRows, ...(warning ? [warning] : []), list,
    h('div', { className: 'row-controls small' }, h('label', {}, 'Budget ', budgetIn, ' %'), pcBtn, pedalBtn),
    h('p', { className: 'hint', textContent: (unknown ? `${unknown} module(s) not measured yet. ` : '')
      + `Shares of ${TARGETS[t].short}'s CPU. ≈: an estimate${t === 'v3' ? ' (from this PC); Measure on pedal to be sure' : ''}. `
      + 'Each module at its worst settings, so the real load is usually less.'
      + (fl ? ' kB: each module\'s code in flash; a file several share (Bpf, Hpf, Lpf) counts once in the total, '
        + 'and each Build checks the estimate against the real size.' : '') }));
  return box;
}

async function measureOnPedal(btn) {
  btn.disabled = true; btn.textContent = 'Measuring…';
  try {
    const r = await link.command('bench fx', { timeout: 30000 });
    if (!r.ok) throw new Error('bench fx: ' + (r.error || 'failed') + ' (firmware from before bench fx? rebuild and flash)');
    const clsOf = new Map(editor.graph.nodes.filter((n) => n.cls).map((n) => [n.name, n.cls]));
    const fx = {};
    let base = null, now = null, oldBase = false;
    for (const line of r.lines) {
      let m = line.match(/^\s*fx (\S+) max [\d.]+% \((\d+) cycles\/s, (.*)\)/);
      if (m && clsOf.has(m[1])) {
        const cls = clsOf.get(m[1]);
        if (!fx[cls] || fx[cls][0] < +m[2]) fx[cls] = [+m[2], m[3]];
      }
      m = line.match(/^\s*now [\d.]+% \((\d+) cycles\/s\)/);
      if (m) now = +m[1];
      m = line.match(/^\s*base [\d.]+% \((\d+) cycles\/s\)/);
      // Firmware from before the fix counted the modules' updates in the base as well as in each module: kept
      // out, as it made the total far too high
      if (m && /module updates excluded/.test(line)) base = +m[1];
      else if (m) oldBase = true;
    }
    cpu = await api('cpu/pedal', { chain: state.chain, base, fx, now });
    log(`Measured ${Object.keys(fx).length} module(s) on the pedal` + (now ? `: ${share({ cycles: now }).toFixed(1)}% now, at its current settings` : '')
      + (oldBase ? '. Its base wasn\'t kept: older firmware counts the modules\' updates twice there (Build + flash, then measure again)' : ''));
    editor.draw();
    buildPalette();
  } catch (e) { log(e.message, 'err'); }
  showInspector();
}

function showInspector() {
  const box = $('inspector');
  box.innerHTML = '';
  const problems = check(editor.graph, modules);
  problems.push(...missingSources(editor.graph));
  if (problems.length) box.append(h('div', { className: 'problems' }, ...problems.map((p) => h('div', { textContent: '⚠ ' + p }))));
  else box.append(h('div', { className: 'hint', textContent: '✓ Ready to build' }));
  box.append(cpuBox());
  box.append(h('p', { className: 'hint', textContent: 'Click a module to see its parameters in the panel below; click it '
    + 'again, or just type, to rename it (two filters "bass" and "treble": their parameters become bass.freq, treble.freq).' }));
}

editor.addEventListener('select', () => { showInspector(); showModulePanel(); });
editor.addEventListener('change', () => { chainEdited(); showInspector(); });
for (const [id, key, max] of [['chain-lfos', 'lfos', 8], ['chain-envs', 'envelopes', 4]]) {
  $(id).addEventListener('change', () => {
    const v = Math.max(0, Math.min(max, Math.round(+$(id).value || 0)));
    $(id).value = v;
    editor.graph[key] = v;
    chainEdited();
    showInspector();
  });
}
$('chain-pitch').addEventListener('change', (e) => {
  editor.graph.pitch = e.target.value;
  chainEdited();
  showInspector();
  showPitchChainNote();
});
// The pitch picker: off, the presets (Pitch tab), or the chain's own settings when they match none
function fillChainPitch() {
  const sel = $('chain-pitch');
  const now = chainExtras(editor.graph).pitch;
  sel.innerHTML = '';
  sel.append(h('option', { value: '', textContent: 'Off' }));
  for (const p of pitchPresets.filter((x) => !x.chain)) sel.append(h('option', { value: p.settings.trim(), textContent: p.name, title: p.settings }));
  if (now && ![...sel.options].some((o) => o.value === now)) sel.append(h('option', { value: now, textContent: 'Custom: ' + now }));
  sel.value = now;
}

// A change to the chain on screen: unsaved, and maybe not what's playing any more. Moving a block around
// changes neither (it's still kept when the chain is saved). touched: a change the key doesn't see (a
// built-in chain's setup commands)
function chainEdited(touched = false) {
  session.editChain(chainKey(editor.graph), touched);
  editing.dirty = session.chainDirty;
  chainMsg(session.chainDirty ? 'unsaved changes' : '');
  showChain();
}

// The chain as opened or last saved, for Undo changes
let chainBaseline = null;
$('chain-undo').addEventListener('click', () => {
  if (!chainBaseline || !session.chainDirty) { chainMsg('no changes to undo'); return; }
  if (!confirm(`Undo every change to ${session.chain.name} since it was ${chainBaseline.saved ? 'saved' : 'opened'}? This can't be undone.`)) return;
  const { graph, name, generated, chain, startup } = structuredClone(chainBaseline);
  openGraph(graph, name, generated, chain);
  session.chain.startup = startup;
  chainBaseline.saved = false;
  chainMsg('changes undone');
  showModulePanel();
});

// ---- The module panel: the block clicked, its parameters and their ranges (from the pedal's own code) ----

let moduleParams = null;  // {Class: [param]}: from /api/module-params, read once
async function loadModuleParams() {
  if (moduleParams) return moduleParams;
  const r = await api('module-params');
  const st = new PedalState();
  st.loadList(r.lines);
  moduleParams = {};
  for (const p of st.params) (moduleParams[r.modules[p.module]] ??= []).push(p);
  return moduleParams;
}

async function showModulePanel() {
  const panel = $('module-panel');
  const n = editor.selectedNode();
  if (!n?.cls) { panel.hidden = true; return; }
  const m = modules.find((x) => x.cls === n.cls);
  const close = h('button', { className: 'close', textContent: '✕', title: 'Close' });
  close.addEventListener('click', () => { panel.hidden = true; });
  const head = h('div', { className: 'mp-head' }, h('b', { textContent: n.name }), h('span', { className: 'hint', textContent: m?.name ?? n.cls }),
    h('span', { className: 'hint', textContent: m?.desc ?? '' }), close);
  const url = m?.upstream.match(/^https:\/\/\S+/)?.[0];
  if (url) head.append(h('span', { className: 'hint from' }, `From ${m.source}, ${m.license}: `, h('a', { href: url, target: '_blank', rel: 'noopener', textContent: m.upstream.replace('https://', '') })));
  panel.replaceChildren(head, h('p', { className: 'hint', textContent: 'Reading its parameters (the first time builds the module list: a minute)…' }));
  panel.hidden = false;
  let params;
  try { params = (await loadModuleParams())[n.cls] ?? []; } catch (e) {
    panel.replaceChildren(head, h('p', { className: 'hint err', textContent: e.message }));
    return;
  }
  if (editor.selectedNode() !== n) return;  // Another block clicked meanwhile
  const val = (p, v) => (p.labels ? p.labels[Math.round(v - p.min)] ?? fmt(v) : fmt(v));
  const rows = params.map((p) => h('tr', {},
    h('td', { textContent: p.name }), h('td', { className: 'id', textContent: `${n.name}.${p.key}` }),
    h('td', { textContent: val(p, p.min) }), h('td', { textContent: val(p, p.max) }), h('td', { textContent: val(p, p.def) }),
    h('td', { textContent: p.unit || '' }),
    h('td', { className: 'hint', textContent: p.labels ? p.labels.join(', ') : p.curve === 'log' ? 'logarithmic' : '' })));
  panel.replaceChildren(head, params.length
    ? h('table', {}, h('tr', {}, ...['Parameter', 'Name in commands', 'Min', 'Max', 'Default', 'Unit', ''].map((t) => h('th', { textContent: t }))), ...rows)
    : h('p', { className: 'hint', textContent: 'No parameters.' }));
}

// name: what the editor saves it as; chain: the chain it is (a hand-written chain opens as a copy to save
// under another name, and is still that chain until saved)
// folder: where it's listed (undefined: the one the last chain was in, for a new chain)
function openGraph(graph, name, generated, chain = name, folder) {
  editor.load({ ...graph, envelope: graph.envelope || 'default', ...chainExtras(graph) });
  $('chain-lfos').value = editor.graph.lfos;
  $('chain-envs').value = editor.graph.envelopes;
  fillChainPitch();
  $('chain-name').value = name;
  editing = { name, generated, dirty: false, folder: folder ?? editing.folder ?? '' };
  session.openChain({ name: chain, builtin: !isUserChain(chain), key: chainKey(editor.graph) });
  chainBaseline = { graph: structuredClone(editor.graph), name, generated, chain, startup: session.chain.startup, saved: false };
  showChainPitch();
  $('tab-chain').classList.toggle('user', isUserChain(chain));
  $('chain-log').textContent = '';
  chainMsg(generated ? `opened ${name}` : 'copy of a hand-written chain: save it under a new name');
  buildChainList();
  showStartup();
}

// The chain picked in the top bar, in the editor (a hand-written one: a copy to save under a new name)
let editorChain = '';
async function openInEditor(name) {
  editorChain = name;
  if (isUserChain(name)) {
    let file;
    try { file = parseChain(await lib.read('chain', name), name); } catch (e) { chainMsg(e.message, true); return; }
    openGraph({ ...file.graph, setup: [] }, name, true, name, file.folder);
    session.chain.startup = file.startup;
    showStartup();
    return;
  }
  let c;
  try { c = await api('chain?name=' + encodeURIComponent(name)); } catch (e) { chainMsg(e.message, true); return; }
  if (c.graph) { openGraph(c.graph, name, true, name, ''); return; }
  const t = TEMPLATES[name];
  if (!t) { chainMsg(`'${name}' is hand-written and has no graph: New starts a chain to edit`, true); return; }
  openGraph({ ...t, setup: parseSetup(c.source), envelope: parseEnvelope(c.source) }, name + '2', false, name, '');
}

$('chain-new').addEventListener('click', async () => {
  if (!(await keepWork('chain'))) return;
  openGraph({
    nodes: [{ id: 'in', type: 'input', x: 60, y: 200 }, { id: 'out', type: 'output', x: 600, y: 200 }],
    wires: [{ from: 'in', to: 'out', port: 0 }], setup: [],
  }, 'mychain', false);
  showChainSettings();  // To name it
  $('chain-name').focus();
  $('chain-name').select();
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

// Saves the chain on screen as chains/<name>.chain in the user's files. The name of the chain or null
async function saveChain() {
  const s = currentSource();
  if (!s) return null;
  if (chains.some((c) => c.name === s.name)) { chainMsg(`'${s.name}' is a built-in chain: pick another name`, true); return null; }
  if (isUserChain(s.name) && !(editing.generated && editing.name === s.name) && !confirm(`Replace your chain '${s.name}'?`)) return null;
  const startup = session.chain?.name === s.name ? { ...session.chain.startup } : { preset: '', trigger: '' };
  const g = editor.graph;
  // A copy of a built-in chain: what it started with (its set and route lines) becomes this chain's preset
  // "Defaults", and what it starts with. A chain of the user's has no start-up lines of its own: that's a preset
  const setup = (g.setup || []).map((l) => l.trim()).filter((l) => l && !l.startsWith('#'));
  if (setup.length && !isUserChain(s.name) && !startup.preset) {
    try {
      if (!(await lib.exists('preset', 'defaults', s.name))) {
        await lib.save('preset', 'defaults', writeCommands({ name: 'Defaults', chain: s.name }, presetLines(setup)), { chain: s.name });
      }
      startup.preset = 'defaults';
    } catch (e) { log(`${s.name}: its start-up settings weren't kept as a preset: ${e.message}`, 'err'); }
  }
  try {
    await lib.save('chain', s.name, writeChain({ name: s.name, folder: editing.folder,
      graph: { nodes: g.nodes, wires: g.wires, lfos: g.lfos, envelopes: g.envelopes, pitch: g.pitch }, startup }), { overwrite: true });
  } catch (e) {
    chainMsg(e.message, true);
    return null;
  }
  editing = { name: s.name, generated: true, dirty: false, folder: editing.folder };
  await refreshUserChains();
  session.chainSaved(s.name, { startup });
  chainBaseline = { graph: structuredClone(editor.graph), name: s.name, generated: true, chain: s.name, startup, saved: true };
  $('tab-chain').classList.add('user');
  editorChain = s.name;
  chainMsg(`saved chains/${s.name}.chain in ${lib.where}`);
  showStartup();
  // Every screen now works on the saved chain (a connected pedal gets it with Build + flash)
  if (!link.connected || link.virtual) selectChain(s.name, { force: true });
  else { chainPick.offPedal = s.name === state.chain ? '' : s.name; buildChainList(); }
  return s.name;
}

// What the chain on screen starts with, in the chain editor
function showStartup() {
  const st = session.chain?.startup;
  const setup = (editor.graph?.setup || []).filter((l) => l.trim() && !l.trim().startsWith('#'));
  $('chain-startup').textContent = (st?.preset || st?.trigger
    ? `The pedal starts with preset ${st.preset || 'none'} and triggers ${st.trigger || 'its default'} (chosen at Build + flash).`
    : 'What the pedal starts with (a preset and triggers) is chosen at Build + flash.')
    + (!isUserChain(editing.name) && setup.length
      ? ` This built-in chain starts with ${setup.length} settings of its own: saved under a name of yours, they become its preset Defaults.` : '');
}

// Build + flash of a user chain: what the pedal should start with, written into the chain file. False: cancelled
async function chooseStartup(name) {
  if (!(await keepWork('preset')) || !(await keepWork('trigger'))) return false;
  const file = parseChain(await lib.read('chain', name), name);
  const fill = (sel, list, want) => {
    sel.innerHTML = '';
    sel.append(h('option', { value: '', textContent: 'None' }));
    for (const e of list) sel.append(h('option', { value: e.name, textContent: e.display + (e.builtin ? ' (built in)' : '') }));
    sel.value = list.some((e) => e.name === want) ? want : '';
  };
  const presetNow = session.preset?.name && session.preset.madeFor === name ? session.preset.name : file.startup.preset;
  fill($('startup-preset'), await lib.list('preset', name), presetNow);
  fill($('startup-trigger'), await lib.list('trigger'), session.trigger?.name || file.startup.trigger);
  $('startup').hidden = false;
  const a = await new Promise((res) => {
    for (const b of $('startup').querySelectorAll('button')) b.onclick = () => { $('startup').hidden = true; res(b.dataset.a); };
  });
  if (a !== 'ok') return false;
  file.startup = { preset: $('startup-preset').value, trigger: $('startup-trigger').value };
  await lib.save('chain', name, writeChain(file), { overwrite: true });
  if (session.chain?.name === name) session.chain.startup = file.startup;
  session.changed();
  showStartup();
  return true;
}

$('chain-save').addEventListener('click', saveChain);

// While a chain goes on the pedal nothing else can be used: another screen would work on a pedal that's restarting.
// name: the chain, or null when it's over
let flashingChain = null, flashingSince = 0, flashingTimer = 0;
function showFlashing(name) {
  flashingChain = name;
  $('flashing').hidden = !name;
  for (const el of document.querySelectorAll('header, main')) el.inert = Boolean(name);
  clearInterval(flashingTimer);
  if (!name) return;
  flashingSince = performance.now();
  $('flashing-what').textContent = `Putting '${name}' on the pedal`;
  const base = 'Building and flashing…';
  const tick = () => flashingStep($('flashing-step').dataset.text);
  flashingStep(base);
  flashingTimer = setInterval(tick, 1000);
}
function flashingStep(text) {
  $('flashing-step').dataset.text = text;
  $('flashing-step').textContent = `${text} ${Math.round((performance.now() - flashingSince) / 1000)} s`;
}

// The chain just flashed, on every screen (the Preset screen's parameters, routes and start-up preset), before any
// of them is opened. False: the pedal didn't answer
async function showFlashedChain(name) {
  let ok = true;
  if (link.connected && !link.virtual) {
    // It's restarting: until it says it runs this chain
    const until = performance.now() + 15000;
    for (ok = false; !ok && link.connected && performance.now() < until;) {
      const r = await link.command('list', { quiet: true, timeout: 1500 });
      if (r.ok && r.lines.includes(`chain ${name}`)) ok = (await sync()) ?? false;
      else await new Promise((res) => setTimeout(res, 300));
    }
  }
  if (!link.connected) {  // Not connected here, or lost while flashing: the model
    ok = true;
    await selectChain(name, { force: true });
  }
  if (!ok || state.chain !== name) return false;
  const { preset = '', trigger = '' } = session.chain?.name === name ? session.chain.startup : {};
  if (link.connected && trigger && (session.trigger?.name !== trigger || session.trigger.dirty)) {
    session.openTrigger({ name: trigger, builtin: lib.isBuiltin('trigger', trigger) });
  }
  if (preset) session.openPreset({ name: preset, builtin: lib.isBuiltin('preset', preset, name), madeFor: name });
  else session.closePreset();
  await setPresetBaseline();
  await buildPresets();
  return true;
}

async function buildChain(flash) {
  const name = session.chainDirty || isUserChain(editing.name) || !session.chain ? await saveChain() : session.chain.name;
  if (!name) return;
  if (flash && isUserChain(name) && !(await chooseStartup(name))) return;
  const buttons = [$('chain-build'), $('chain-flash')];
  buttons.forEach((b) => { b.disabled = true; });
  const toPedal = flash && (!hosted || (link.connected && !link.virtual));  // Hosted with no pedal: only a download
  if (toPedal) showFlashing(name);
  chainMsg(flash ? `building and flashing ${name}…` : `building ${name}…`);
  $('chain-log').textContent = '';
  try {
    const r = await api(flash && !hosted ? 'flash' : 'build', { chain: name });
    $('chain-log').textContent = r.log || r.err || '';
    const size = r.flash ? `, ${(r.flash / 1024).toFixed(1)} of 128 kB flash (${pctOf(r.flash, HARDWARE.v3.flash).toFixed(0)}%)` : '';
    if (r.tooBig) chainMsg(r.tooBig, true);
    else if (!r.ok) chainMsg(`${flash && !hosted ? 'flash' : 'build'} failed (${r.seconds} s)`, true);
    else if (flash && hosted && link.connected && !link.virtual) {
      await serialFlash(name, (text) => { chainMsg(`flashing ${name}: ${text}`); flashingStep(text); });
      chainMsg(`built and flashed ${name}${size}`);
    } else if (flash && hosted) {
      if (await saveBuild(name)) {
        chainMsg(`built ${name} in ${r.seconds} s${size}: builds/${name}.hex in ${lib.where}, ${FLASH_HINT}`);
      } else {
        downloadFirmware(name);
        chainMsg(`built ${name} in ${r.seconds} s${size}: downloading pedal-${name}.hex, ${FLASH_HINT}`);
      }
    } else chainMsg(`${flash ? 'flashed' : 'built'} ${name} in ${r.seconds} s${size}`);
    if (r.ok && (toPedal || !flash) && await saveBuild(name)) {
      log(`saved builds/${name}.hex and .bin in ${lib.where}`, 'info');
    }
    if (r.ok && toPedal) session.chainFlashed();
    else if (r.ok && !flash) session.chainBuilt();
    if (r.ok && toPedal) {
      flashingStep('Flashed. Reading the pedal…');
      if (!(await showFlashedChain(name))) chainMsg(`flashed ${name}, but the pedal isn't answering: Connect it again`, true);
    }
  } catch (e) {
    chainMsg(e.message, true);
  } finally {
    if (toPedal) showFlashing(null);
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

// ---- The Sample Selector ----

let chosenSample = '';

let searchTimer = 0;
async function searchSamples() {
  const q = $('sample-search').value;
  const r = await api('samples?q=' + encodeURIComponent(q));
  const ul = $('sample-list');
  ul.innerHTML = '';
  if (!r.dirs.length && !lib.binary) {
    $('sample-count').textContent = 'No sample folder: start serve.py with --samples DIR';
    return;
  }
  const mine = await folderSamples(q);
  $('sample-count').textContent = (mine.length ? `${mine.length} in ${lib.where}, ` : '') + `${r.total} on the server`
    + (r.total > r.samples.length ? ` (first ${r.samples.length})` : '');
  for (const f of mine) {
    const li = h('li', { textContent: `📁 ${f}`, title: `samples/${f} in ${lib.where}`, className: sentSamples.get(f) === chosenSample ? 'chosen' : '' });
    li.addEventListener('click', async () => {
      try {
        const file = await lib.readFile('samples', f);
        const rel = await sendSample(f, file);
        ul.querySelectorAll('li').forEach((x) => x.classList.toggle('chosen', x === li));
        chosenSample = rel;
        document.querySelector('input[name=render-src][value=sample]').checked = true;
        $('sample-chosen').textContent = f;
        showSampleName();
        sampleChosen(rel, file);
      } catch (e) { log(`${f}: ${e.message}`, 'err'); }
    });
    li.addEventListener('dblclick', playInput);
    ul.append(li);
  }
  for (const s of r.samples) {
    const li = h('li', { textContent: s, title: s, className: s === chosenSample ? 'chosen' : '' });
    li.addEventListener('click', () => {
      chosenSample = s;
      document.querySelector('input[name=render-src][value=sample]').checked = true;
      ul.querySelectorAll('li').forEach((x) => x.classList.toggle('chosen', x === li));
      $('sample-chosen').textContent = s;
      showSampleName();
      sampleChosen(s);
    });
    li.addEventListener('dblclick', playInput);
    ul.append(li);
  }
}
$('sample-search').addEventListener('input', () => { clearTimeout(searchTimer); searchTimer = setTimeout(searchSamples, 200); });

// What to play: a generator or the chosen sample (the Sample Selector)
function currentInput() {
  const src = document.querySelector('input[name=render-src]:checked').value;
  if (src === 'sample') {
    if (!chosenSample) throw new Error('pick a sample in the Sample Selector');
    return 'sample:' + chosenSample;
  }
  const kind = $('gen-kind').value;
  return `gen:${kind}` + (kind === 'pluck' || kind === 'sine' ? `:${$('gen-freq').value}` : '');
}

function showRenderWhat() {
  $('render-what').textContent = state.chain
    ? `Chain '${state.chain}' with the preset's settings${state.live ? ' (from the pedal)' : ''}.` : '';
}

// ---- Playing (Samples Mode, the top bar's ▶) ----
//
// ▶ plays the input through the chain. It's rendered first, unless nothing changed since the last time; what
// changes while it plays is rendered and takes over where the sound is. The waveform, the level and envelopes
// (Triggers & Envelopes), the LFOs and the notes (Pitch Detection) all follow this one player.

// Compressed audio, where the browser plays it: hosted, a WAV can take longer to arrive than to play
const PLAYS_OPUS = document.createElement('audio').canPlayType('audio/ogg; codecs="opus"') !== '';

function renderRequest() {
  const input = currentInput();
  const at = $('render-events').value.split('\n').map((l) => l.trim()).filter(Boolean).map((l) => {
    const m = l.match(/^([\d.]+)\s+(.+)$/);
    if (!m) throw new Error(`event '${l}': seconds, then a command`);
    return [+m[1], m[2]];
  });
  const req = { chain: state.chain, input, commands: [...state.dump(), ...state.controlLines()], at,
    len: input.startsWith('gen:') ? +$('gen-len').value : 0, tail: +$('render-tail').value, follow: true, opus: PLAYS_OPUS };
  return pitchWanted() ? { ...req, pitch: pitchConfig().text, pitch_of: $('pitch-of').value } : req;
}

function showPlaying() {
  const b = $('listen');
  b.textContent = rendering.on ? '' : player.playing ? '⏸' : '▶';
  b.title = rendering.on ? 'Rendering… (click to stop)' : player.playing ? 'Pause' : 'Play the sound through the chain';
  b.setAttribute('aria-label', rendering.on ? 'Rendering, click to stop' : player.playing ? 'Pause' : 'Play');
  b.classList.toggle('rendering', rendering.on);
  b.classList.toggle('on', player.playing);
}

// A new request: the one before gives up. stale(): whether this one has been overtaken
function newRequest() {
  clearTimeout(rendering.timer);
  rendering.abort?.abort();
  rendering.abort = new AbortController();
  const id = ++rendering.id;
  return { signal: rendering.abort.signal, stale: () => id !== rendering.id };
}

function renderMsg(text, err = false) {
  $('render-msg').textContent = text;
  $('render-msg').classList.toggle('err', err);
}

async function playInput() {
  const { signal, stale } = newRequest();
  rendering.on = true;
  showPlaying();
  try {
    if (!state.chain) throw new Error('the chain is still loading: try again in a moment');
    await toServer(state.chain);
    if (stale()) return;
    const req = renderRequest();
    const key = JSON.stringify([req, sentChains.get(req.chain)]);
    const last = renderResult?.single ? null : renderResult;
    // Run locally, the helper is asked every time: an effect's code may have changed (it's quick when nothing has)
    if (!(hosted && last?.key === key)) {
      renderMsg('rendering…');
      const r = await api('render', req);
      if (stale()) return;
      if (!r.ok) throw new Error((r.err || r.error || 'render failed').trim());
      savedChainBuilt();
      if (last && last.urls.wet === r.wet && last.urls.dry === r.dry) last.key = key;
      else await useRender(req, r, key, signal);
      if (stale()) return;
      renderMsg(`${req.chain}: ${player.duration.toFixed(2)} s` + (r.cached ? '' : `, rendered in ${r.seconds} s`));
      loadFollow(req, r, renderResult);
    }
    if (!player.playing) player.play();
  } catch (e) {
    if (stale()) return;
    renderMsg(e.message, true);
    log('play: ' + e.message, 'err');
  } finally {
    if (!stale()) { rendering.on = false; showPlaying(); }
  }
}

// A render's audio, into the player and the waveform. The same input goes on from where it was
async function useRender(req, r, key, signal) {
  const before = renderResult, same = before?.input === req.input;
  // A WAV that's been looked at is here already: no need to get the input again
  const here = same && before.single && /\.wav$/i.test(req.input) ? before.buffers.dry : null;
  const [dry, wet] = await Promise.all([here ?? player.decode(r.dry, signal), player.decode(r.wet, signal)]);
  signal.throwIfAborted();
  const buffers = { dry: here ? fitLength(dry, wet.length) : dry, wet };
  const sample = req.input.startsWith('sample:') ? req.input.slice(7) : null;
  if (!same) { waveView = null; waveSel = null; }
  renderResult = { buffers, input: req.input, sample, key, urls: { dry: r.dry, wet: r.wet }, trace: null,
    specs: { dry: spectrum(buffers.dry), wet: spectrum(buffers.wet) } };
  const a = levels(buffers.dry), b = levels(buffers.wet);
  $('levels').textContent = `before: peak ${a.peak} dB, rms ${a.rms} dB · after: peak ${b.peak} dB, rms ${b.rms} dB`;
  player.use(buffers, same ? player.position : 0);
  if (sample && labels?.sample !== sample) loadLabels(sample).then(redrawPlots);
  showLabelTools();
  redrawPlots();
}

// What the engine did and the notes found, for the other screens to follow: after the audio, which doesn't wait
async function loadFollow(req, r, result) {
  const get = async (url) => (await fetch(url)).json();
  try {
    if (result.urls.trace !== r.trace) {
      result.urls.trace = r.trace;
      const trace = await get(r.trace);
      if (renderResult !== result) return;
      result.trace = trace;
    }
    if (result.urls.pitch === r.pitch) return;
    result.urls.pitch = r.pitch;
    const data = r.pitch ? await get(r.pitch) : null;
    if (renderResult === result && result.urls.pitch === r.pitch) showPitchResult(data, req.pitch);
  } catch (e) {
    result.urls.trace = result.urls.pitch = undefined;
    log(`levels and notes: ${e.message}`, 'err');
  }
}

function stopPlaying() {
  newRequest();
  rendering.on = false;
  player.stop();
  showPlaying();
}

$('listen').addEventListener('click', () => (player.playing || rendering.on ? stopPlaying() : playInput()));
player.addEventListener('state', () => { showPlaying(); redrawPlots(); pitchDirty = true; });
// Space plays and pauses, on the screens that show the sound
document.addEventListener('keydown', (e) => {
  if (session.mode !== 'samples' || !['input', 'pitch', 'triggers'].includes(screen)
    || ['INPUT', 'TEXTAREA', 'SELECT', 'SUMMARY'].includes(document.activeElement?.tagName)) return;
  if (e.code === 'Space') { e.preventDefault(); if (!e.repeat) $('listen').click(); }
});

// The trace, a line per chunk as it's heard: "lfo lfoA=0.1 ... id=value ... env1=0.5 stage1=2 ... trace=...".
// Moves the LFO meters, the dots on swept parameters, and the level and envelopes
let traceAt = 0;  // Chunks shown so far
function followTrace() {
  const tr = renderResult?.trace;
  if (player.playing && tr && !link.connected) {
    const pos = player.heard, now = performance.now(), len = tr.chunk / tr.rate;
    const done = Math.min(tr.lines.length, Math.floor(pos / len));
    if (done < traceAt || done - traceAt > 40) traceAt = Math.max(0, done - 1);  // Looped, or jumped
    if (traceAt < done) {
      for (; traceAt < done; traceAt++) showTraceLine(tr.lines[traceAt], now - (pos - (traceAt + 1) * len) * 1000, tr.rate);
      showLfos();
      envFeed('the sound playing, a point per 2 ms');
    }
  }
  requestAnimationFrame(followTrace);
}
requestAnimationFrame(followTrace);

function showTraceLine(line, end, rate) {
  for (const kv of line.split(' ').slice(1)) {
    const [id, v] = kv.split('=');
    if (/^(lfo[A-H]|env\d)$/.test(id)) state.sources[id] = +v;
    else if (/^stage\d$/.test(id)) envStages[+id.slice(5) - 1] = +v & 3;  // Plus 4 while its trigger is on
    else if (id === 'trace') {
      // "<points' step>:<levels>:<env1 values>:...:t<env1's trigger, a 0 or 1 per point>:..."
      const [step, l, ...rest] = v.split(':');
      const lvls = l.split(',').map(Number);
      const envs = rest.filter((t) => !t.startsWith('t')).map((t) => t.split(',').map(Number));
      const ons = rest.filter((t) => t.startsWith('t')).map((t) => [...t.slice(1)].map(Number));
      scope.pushTrace(end, (lvls.length * step * 1000) / rate, lvls, envs, ons);
      inputDb = Math.max(...lvls);
    } else showModulated(id, +v);
  }
}

// ---- The waveform: zoom, play from a point, select a span (to label it) ----

let waveView = null;  // {t0, t1}: the seconds shown; null = all
let waveSel = null;   // {a, b}: the selection, seconds
const waveDur = () => renderResult?.buffers.wet.duration ?? 0;
const viewOf = () => waveView ?? { t0: 0, t1: waveDur() };
function setView(t0, t1) {
  const dur = waveDur();
  const span = Math.min(dur, Math.max(0.005, t1 - t0));
  t0 = Math.max(0, Math.min(t0, dur - span));
  waveView = span >= dur - 1e-9 ? null : { t0, t1: t0 + span };
  const v = viewOf();
  $('wave-view').textContent = waveView ? `${v.t0.toFixed(3)}–${v.t1.toFixed(3)} s of ${dur.toFixed(2)} s` : '';
  redrawPlots();
}
const zoom = (factor, at) => {
  const v = viewOf();
  at ??= (v.t0 + v.t1) / 2;
  setView(at - (at - v.t0) * factor, at + (v.t1 - at) * factor);
};
function waveOpts() {
  const lab = labelsShown();
  return {
    view: waveView, single: !!renderResult?.single, sel: waveSel,
    labels: lab ? labels.segments.map((s, i) => ({ on: s.on, end: s.end, chosen: i === labels.chosen,
      text: s.notes.join(' ') + (s.optional?.length ? ` (${s.optional.join(' ')})` : '') })) : [],
  };
}
function redrawPlots() {
  drawWave($('wave'), renderResult?.buffers, renderResult ? player.position : null, waveOpts());
  drawSpectrum($('spectrum'), renderResult?.specs);
}

function animate() {
  if (player.playing && renderResult && $('tab-render').classList.contains('active')) {
    // Zoomed in: the view follows the playhead
    const pos = player.position, v = viewOf();
    if (waveView && (pos > v.t1 || pos < v.t0)) setView(pos, pos + (v.t1 - v.t0));
    else drawWave($('wave'), renderResult.buffers, pos, waveOpts());
  }
  requestAnimationFrame(animate);
}
requestAnimationFrame(animate);

$('loop').addEventListener('change', (e) => { player.loop = e.target.checked; if (player.playing) player.play(player.position); });

const waveTime = (e) => {
  const r = $('wave').getBoundingClientRect(), v = viewOf();
  return Math.max(0, Math.min(waveDur(), v.t0 + (e.clientX - r.left) / r.width * (v.t1 - v.t0)));
};
$('wave').addEventListener('pointerdown', (e) => {
  if (!renderResult || e.button !== 0) return;
  const startX = e.clientX, t = waveTime(e);
  let dragging = false;
  $('wave').setPointerCapture(e.pointerId);
  const move = (ev) => {
    if (!dragging && Math.abs(ev.clientX - startX) < 4) return;
    dragging = true;
    waveSel = { a: t, b: waveTime(ev) };
    showSelection();
    redrawPlots();
  };
  const up = (ev) => {
    $('wave').removeEventListener('pointermove', move);
    $('wave').removeEventListener('pointerup', up);
    if (dragging) {
      const a = Math.min(waveSel.a, waveSel.b), b = Math.max(waveSel.a, waveSel.b);
      waveSel = { a, b };
      if (labels) labels.chosen = -1;
      showSelection();
      redrawPlots();
      return;
    }
    // A click: on a label, choose it; anywhere, play from there
    const at = waveTime(ev);
    if (labelsShown()) {
      const i = labels.segments.findIndex((s) => at >= s.on && at < s.end);
      chooseLabel(i);
    }
    player.seek(at);
    if (!player.playing) playInput();
  };
  $('wave').addEventListener('pointermove', move);
  $('wave').addEventListener('pointerup', up);
});
$('wave').addEventListener('wheel', (e) => {
  if (!renderResult) return;
  e.preventDefault();
  const v = viewOf(), span = v.t1 - v.t0;
  if (e.shiftKey || Math.abs(e.deltaX) > Math.abs(e.deltaY)) {
    const d = (Math.abs(e.deltaX) > Math.abs(e.deltaY) ? e.deltaX : e.deltaY) / 500 * span;
    setView(v.t0 + d, v.t1 + d);
  } else {
    zoom(Math.pow(1.2, e.deltaY / 100), waveTime(e));
  }
}, { passive: false });
$('wave-in').addEventListener('click', () => zoom(0.5, waveSel ? (waveSel.a + waveSel.b) / 2 : undefined));
$('wave-out').addEventListener('click', () => zoom(2));
$('wave-fit').addEventListener('click', () => setView(0, waveDur()));
document.addEventListener('keydown', (e) => {
  if (!$('tab-render').classList.contains('active') || ['INPUT', 'TEXTAREA', 'SELECT'].includes(document.activeElement?.tagName)) return;
  if (e.key === 'a' || e.key === 'b') listenAB(player.which === 'dry' ? 'wet' : 'dry');
});

// ---- A sample on its own: picked in the list, its waveform shows before any render ----

// file: the sample itself, when it's in the user's folder: no need to get it back from the server
function sampleChosen(s, file = null) {
  if (player.playing || rendering.on) playInput();
  else previewSample(s, file);
}

async function previewSample(s, file) {
  const { signal, stale } = newRequest();
  try {
    renderMsg('loading…');
    const data = file ?? await fetch('/api/sample-file?path=' + encodeURIComponent(s), { signal });
    if (data.ok === false) throw new Error((await data.json().catch(() => ({}))).error || 'no such sample');
    const buf = await player.decodeData(await data.arrayBuffer());
    if (stale()) return;
    const buffers = { dry: buf, wet: buf };
    player.use(buffers);
    waveView = null;
    waveSel = null;
    renderResult = { buffers, specs: { dry: spectrum(buf) }, input: 'sample:' + s, sample: s, single: true };
    const a = levels(buf);
    $('levels').textContent = `peak ${a.peak} dB, rms ${a.rms} dB · ${buf.duration.toFixed(2)} s`;
    renderMsg('');
    $('wave-view').textContent = '';
    showPitchResult(null);
    await loadLabels(s);
    redrawPlots();
  } catch (e) { if (!stale()) { renderMsg(''); log(`${s}: ${e.message}`, 'err'); } }
}

// ---- Labels: what's played where, for scoring the pitch detector (tools/pitch/labels.json, eval.py) ----

let labels = null;  // {sample, key, segments: [{on, end, notes, optional}], chosen: index or -1, dirty}
const labelsShown = () => labels && renderResult?.sample === labels.sample;
const NOTE_WORD = /^[A-Ga-g]#?-?\d$/;
const noteWords = (text) => text.trim().split(/[\s,]+/).filter(Boolean).map((w) => w[0].toUpperCase() + w.slice(1));
function labelMsg(text, err = false) { $('label-msg').textContent = text; $('label-msg').classList.toggle('err', err); }
async function loadLabels(sample) {
  try {
    const r = await api('labels?sample=' + encodeURIComponent(sample));
    labels = { sample, key: r.key, segments: r.segments, chosen: -1, dirty: false };
    labelMsg('');
  } catch (e) {
    labels = null;
    labelMsg(e.message, true);
  }
  showLabelTools();
}
function showLabelTools() {
  const on = !!labelsShown();
  for (const el of $('label-tools').querySelectorAll('input, button')) el.disabled = !on;
  $('label-what').textContent = on
    ? `${labels.key}: ${labels.segments.length} label${labels.segments.length === 1 ? '' : 's'}${labels.dirty ? ' (not saved)' : ''}`
    : 'pick a sample (not a generator) to label it';
  if (on) {
    $('label-update').disabled = $('label-delete').disabled = labels.chosen < 0;
    $('label-save').disabled = !labels.dirty;
  }
}
function showSelection() {
  if (!waveSel) return;
  $('label-on').value = waveSel.a.toFixed(3);
  $('label-end').value = waveSel.b.toFixed(3);
}
function chooseLabel(i) {
  labels.chosen = i;
  if (i >= 0) {
    const s = labels.segments[i];
    waveSel = { a: s.on, b: s.end };
    showSelection();
    $('label-notes').value = s.notes.join(' ');
    $('label-optional').value = (s.optional || []).join(' ');
  }
  showLabelTools();
  redrawPlots();
}
function labelFromForm() {
  const on = +$('label-on').value, end = +$('label-end').value;
  if (!(end > on && on >= 0)) throw new Error('select a span first: drag on the waveform');
  const notes = noteWords($('label-notes').value), optional = noteWords($('label-optional').value);
  const bad = [...notes, ...optional].find((w) => !NOTE_WORD.test(w));
  if (bad) throw new Error(`'${bad}': note names like E2, C#4`);
  if (!notes.length) throw new Error('the notes played: E2 B2 E3');
  const s = { on: Math.round(on * 1000) / 1000, end: Math.round(end * 1000) / 1000, notes };
  if (optional.length) s.optional = optional;
  return s;
}
function labelsChanged() {
  labels.segments.sort((a, b) => a.on - b.on);
  labels.dirty = true;
  showLabelTools();
  redrawPlots();
}
$('label-add').addEventListener('click', () => {
  try {
    const s = labelFromForm();
    labels.segments.push(s);
    labelsChanged();
    chooseLabel(labels.segments.indexOf(s));
    labelMsg('added: Save labels to keep it');
  } catch (e) { labelMsg(e.message, true); }
});
$('label-update').addEventListener('click', () => {
  if (labels.chosen < 0) return;
  try {
    const old = labels.segments[labels.chosen];
    const s = { ...old, ...labelFromForm() };
    if (!s.optional || !$('label-optional').value.trim()) delete s.optional;
    labels.segments[labels.chosen] = s;
    labelsChanged();
    chooseLabel(labels.segments.indexOf(s));
  } catch (e) { labelMsg(e.message, true); }
});
$('label-delete').addEventListener('click', () => {
  if (labels.chosen < 0) return;
  labels.segments.splice(labels.chosen, 1);
  labels.chosen = -1;
  labelsChanged();
});
$('label-save').addEventListener('click', async () => {
  try {
    const r = await api('labels', { sample: labels.sample, segments: labels.segments });
    labels.segments = r.segments;
    labels.dirty = false;
    labels.chosen = -1;
    labelMsg(`saved to tools/pitch/labels.json as "${r.key}"`);
    showLabelTools();
    redrawPlots();
  } catch (e) { labelMsg(e.message, true); }
});
// The chord detector over the sample (cached by the helper), then the notes held most of the selection
$('label-suggest').addEventListener('click', async () => {
  const on = +$('label-on').value, end = +$('label-end').value;
  if (!(end > on)) { labelMsg('select a span first: drag on the waveform', true); return; }
  labelMsg('detecting…');
  try {
    const r = await api('render', { chain: state.chain, input: 'sample:' + labels.sample, commands: [], at: [], len: 4, tail: 0,
      pitch: 'mode=poly low=40 high=88' });
    if (!r.ok) throw new Error((r.err || r.error || 'render failed').trim());
    const delay = r.pitch.delay;
    const from = on + Math.min(0.08, (end - on) / 3);  // Past the attack
    const frames = r.pitch.frames.filter(([t]) => t + delay >= from && t + delay <= end);
    const count = new Map();
    for (const f of frames) for (const [m] of f[4]) count.set(Math.round(m), (count.get(Math.round(m)) || 0) + 1);
    const notes = [...count].filter(([, c]) => c >= frames.length / 2).map(([m]) => m).sort((a, b) => a - b);
    if (!notes.length) throw new Error('nothing steady there');
    $('label-notes').value = notes.map(noteName).join(' ');
    labelMsg(`suggested from ${frames.length} readings: check by ear`);
  } catch (e) { labelMsg(e.message, true); }
});
for (const id of ['label-on', 'label-end']) {
  $(id).addEventListener('change', () => { waveSel = { a: +$('label-on').value, b: +$('label-end').value }; redrawPlots(); });
}
showLabelTools();

// ---- Import: files into samples/imported ----

$('sample-import').addEventListener('click', () => $('sample-file').click());
$('sample-file').addEventListener('change', async (e) => {
  let last = null;
  for (const f of e.target.files) {
    try {
      if (lib.binary) {  // Kept in the user's folder; the server gets a copy to play
        await lib.writeFile('samples', f.name, f);
        last = await sendSample(f.name, f);
        log(`imported samples/${f.name} into ${lib.where}`);
      } else {
        last = await sendSample(f.name, f, false);
        log(`imported ${last}`);
      }
    } catch (err) { log(`${f.name}: ${err.message}`, 'err'); }
  }
  e.target.value = '';
  if (last) await pickSample(last);
});

// A sample to the server, to render or listen to: its path there. Once per visit for the folder's own
const sentSamples = new Map();  // file name -> path on the server
async function sendSample(name, file, overwrite = true) {
  if (overwrite && sentSamples.has(name)) return sentSamples.get(name);
  const r = await fetch(`/api/sample-import?name=${encodeURIComponent(name)}${overwrite ? '&overwrite=1' : ''}`, { method: 'POST', body: file });
  const data = await r.json();
  if (!r.ok) throw new Error(data.error);
  if (overwrite) sentSamples.set(name, data.sample);
  return data.sample;
}

// The folder's samples (samples/ in it): listed first in the Sample Selector
const AUDIO_EXTS = ['.wav', '.mp3', '.flac'];
async function folderSamples(q) {
  const words = q.toLowerCase().split(/\s+/).filter(Boolean);
  return (await lib.listFiles('samples', AUDIO_EXTS)).filter((f) => words.every((w) => f.toLowerCase().includes(w)));
}
// Shows a sample in the list and picks it (after an import or a recording)
async function pickSample(rel) {
  const base = rel.split(/[\\/]/).pop();
  $('sample-search').value = base.replace(/\.[^.]+$/, '');
  await searchSamples();
  const li = [...$('sample-list').children].find((x) => x.textContent.split(/[\\/]/).pop() === base);
  li?.click();
}

window.addEventListener('resize', redrawPlots);

// ---- Pitch: runs the pitch detector (pedal/lib/pitch) in the render tool, and shows what it found ----

// The detector runs with the sound ▶ plays when the chain has one, or once Detect was pressed (to try it on a chain
// without), and the keyboard, tuner and roll follow the player
let pitchTried = '';  // The chain Detect was pressed on
const pitchWanted = () => Boolean(state.pitch) || pitchTried === state.chain;
// Live: the virtual pedal runs the detector on its interface's input and sends a "@pitch" line a reading
// (tools/vpedal/LivePitch). frames are the render tool's: [s, dB, held main, raw notes, held notes]
const PITCH_LIVE_SECONDS = 10;
const pitchLive = { on: false, frames: [], info: null, cfg: null, rollAt: 0 };
let pitchResult = null;  // {data (the detector's frames), mode, low, high, roll}
let pitchDirty = true;   // Redraw the keyboard and fretboard at the next frame
const PITCH_KEY = 'pedal.pitch';
const PITCH_FIELDS = {
  algo: 'pitch-algo', rate: 'pitch-rate', low: 'pitch-low', high: 'pitch-high', thresh: 'pitch-thresh',
  polythresh: 'pitch-polythresh', maxnotes: 'pitch-maxnotes', window: 'pitch-window', pick: 'pitch-pick',
  gate: 'pitch-gate', hop: 'pitch-hop', steady: 'pitch-steady', of: 'pitch-of', peakdb: 'pitch-peakdb', mwin: 'pitch-mwin',
  onset: 'pitch-onset', skew: 'pitch-skew',
};
// What a preset leaves out is this (PitchConfig's defaults)
const PITCH_DEFAULTS = {
  mode: 'mono', algo: 'peak', rate: 12000, low: 23, high: 88, thresh: 0.85, polythresh: 0.3, maxnotes: 6, window: 170,
  pick: 'lowest', gate: -50, hop: 10, steady: 2, peakdb: 15, mwin: 50, onset: 9, skew: 0.5,
};
const segValue = (id) => $(id).querySelector('button.on').dataset.v;
const setSeg = (id, v) => { for (const b of $(id).querySelectorAll('button')) b.classList.toggle('on', b.dataset.v === v); };

for (const sel of [$('pitch-low'), $('pitch-high')]) {
  for (let m = 12; m <= 108; m++) sel.append(h('option', { value: m, textContent: `${noteName(m)} (${noteHz(m).toFixed(m < 60 ? 1 : 0)} Hz)` }));
}
$('pitch-low').value = 23;
$('pitch-high').value = 88;
{
  const saved = JSON.parse(localStorage.getItem(PITCH_KEY) || '{}');
  for (const [k, id] of Object.entries(PITCH_FIELDS)) if (saved[k] != null) $(id).value = saved[k];
  if (saved.mode) setSeg('pitch-mode', saved.mode);
  if (saved.instrument) setSeg('pitch-instrument', saved.instrument);
  if (saved.source) setSeg('pitch-source', saved.source);
}

let pitchRestartTimer = null;
function pitchSettingsChanged() {
  const saved = { mode: segValue('pitch-mode'), instrument: segValue('pitch-instrument'), source: segValue('pitch-source') };
  for (const [k, id] of Object.entries(PITCH_FIELDS)) saved[k] = $(id).value;
  localStorage.setItem(PITCH_KEY, JSON.stringify(saved));
  $('pitch-settings').classList.toggle('poly', saved.mode === 'poly');
  $('pitch-settings').classList.toggle('algo-peak', saved.algo === 'peak');
  $('pitch-peakdb-v').textContent = saved.peakdb;
  $('pitch-skew-v').textContent = (+saved.skew).toFixed(2);
  if (!applyingPreset) { showPresetMatch(); showPitchChainNote(); }
  $('pitch-thresh-v').textContent = (+saved.thresh).toFixed(2);
  $('pitch-polythresh-v').textContent = (+saved.polythresh).toFixed(2);
  $('tab-pitch').classList.toggle('live', saved.source === 'live');
  $('tab-pitch').classList.toggle('poly', saved.mode === 'poly');
  if (saved.source !== 'live' && pitchLive.on) pitchLiveStop();
  if (pitchLive.on) {  // Listening live: the virtual pedal restarts the detector with the new settings
    clearTimeout(pitchRestartTimer);
    pitchRestartTimer = setTimeout(() => { if (pitchLive.on) pitchLiveStart(); }, 300);
  }
  updatePitchButton();
  pitchDirty = true;
  soundChanged();
}
for (const id of Object.values(PITCH_FIELDS)) $(id).addEventListener('input', pitchSettingsChanged);
for (const id of ['pitch-mode', 'pitch-instrument', 'pitch-source']) {
  $(id).addEventListener('click', (e) => {
    const b = e.target.closest('button');
    if (!b) return;
    setSeg(id, b.dataset.v);
    pitchSettingsChanged();
  });
}
for (const b of document.querySelectorAll('.pitch-presets button')) {
  b.addEventListener('click', () => {
    [$('pitch-low').value, $('pitch-high').value] = b.dataset.range.split(',');
    pitchSettingsChanged();
  });
}

// ---- Pitch presets: settings for a purpose (tools/pitch/presets.json), built in or saved here ----

let pitchPresets = [];
let applyingPreset = false;
const PITCH_PRESET_KEY = 'pedal.pitchPreset';
// The settings as name=value pairs, the defaults filled in
function presetValues(settings) {
  const v = { ...PITCH_DEFAULTS };
  for (const w of settings.trim().split(/\s+/)) {
    const [k, val] = w.split('=');
    if (k in v || k in PITCH_FIELDS) v[k] = val;
  }
  return v;
}
const currentValues = () => presetValues(pitchConfig().text);
const sameSettings = (a, b) => Object.keys(PITCH_DEFAULTS).every((k) => String(a[k]) === String(b[k]) || +a[k] === +b[k]);
// The tab against the chain's own pitch settings (step 2 is part of the chain: Apply to chain, then build)
function showPitchChainNote() {
  const chainPitch = chainExtras(editor.graph).pitch;
  const same = Boolean(chainPitch) && sameSettings(currentValues(), presetValues(chainPitch));
  $('pitch-chain-note').hidden = same;
  $('pitch-chain-text').textContent = chainPitch
    ? '⚠ These settings aren\'t applied to the chain yet: it still has its own. Apply them, then save and build the chain.'
    : 'This chain has no pitch detection. Apply to chain adds it with these settings (then save and build it).';
  const changed = Boolean(chainPitch) && !same;
  $('step-pitch-state').textContent = changed ? '● not applied' : '';
  $('step-pitch-state').className = 'step-state' + (changed ? ' dirty' : '');
}
$('pitch-apply').addEventListener('click', () => {
  editor.graph.pitch = pitchConfig().text;
  fillChainPitch();
  chainEdited();
  showInspector();
  showPitchChainNote();
  log(`pitch detection applied to ${session.chain?.name ?? 'the chain'}: save and build it to hear it`, 'info');
});

// The chain's own settings in the tab, when a chain opens
function showChainPitch() {
  const pitch = chainExtras(editor.graph).pitch;
  if (pitch && !sameSettings(currentValues(), presetValues(pitch))) {
    applyingPreset = true;
    const v = presetValues(pitch);
    setSeg('pitch-mode', v.mode);
    for (const [k, id] of Object.entries(PITCH_FIELDS)) if (k !== 'of' && v[k] != null) $(id).value = v[k];
    pitchSettingsChanged();
    applyingPreset = false;
    showPresetMatch();
  }
  showPitchChainNote();
}

function applyPreset(p) {
  const v = presetValues(p.settings);
  applyingPreset = true;
  setSeg('pitch-mode', v.mode);
  for (const [k, id] of Object.entries(PITCH_FIELDS)) if (k !== 'of' && v[k] != null) $(id).value = v[k];
  pitchSettingsChanged();
  applyingPreset = false;
  localStorage.setItem(PITCH_PRESET_KEY, p.name);
  showPresetMatch();
}
// The picker shows the preset the settings match, or "(changed)"
function showPresetMatch() {
  const sel = $('pitch-preset');
  if (!sel || !pitchPresets.length) return;
  const now = currentValues();
  const want = localStorage.getItem(PITCH_PRESET_KEY);
  const match = allPresets().find((p) => p.name === want && sameSettings(presetValues(p.settings), now))
    ?? allPresets().find((p) => sameSettings(presetValues(p.settings), now));
  sel.value = match ? match.name : '';
  const p = match;
  $('pitch-preset-info').textContent = p ? `${p.about || ''}${p.scores ? ' ' + p.scores : ''}` : 'Changed from the preset: Save as… keeps these settings.';
  $('pitch-preset-delete').disabled = !p || p.builtin;
}
// The settings the chain picked in the top bar declares (chain editor: Pitch), as a preset of its own
const chainPreset = () => (state.pitch ? { name: `Chain ${state.chain}`, settings: state.pitch, builtin: true, chain: true,
  about: `The pitch settings chain '${state.chain}' declares (chain editor, Pitch).` } : null);
const allPresets = () => [chainPreset(), ...pitchPresets].filter(Boolean);
function buildPitchPresets() {
  const sel = $('pitch-preset');
  sel.innerHTML = '';
  sel.append(h('option', { value: '', textContent: '(your settings)', disabled: true }));
  const group = (label, list) => {
    if (!list.length) return;
    const g = h('optgroup', { label });
    for (const p of list) g.append(h('option', { value: p.name, textContent: p.name, title: p.about || '' }));
    sel.append(g);
  };
  group('This chain', [chainPreset()].filter(Boolean));
  group('Built in', pitchPresets.filter((p) => p.builtin));
  group('Yours', pitchPresets.filter((p) => !p.builtin));
  showPresetMatch();
}
async function loadPitchPresets() {
  try { pitchPresets = (await api('pitch-presets')).presets || []; } catch { pitchPresets = []; }
  buildPitchPresets();
  fillChainPitch();
}
$('pitch-preset').addEventListener('change', (e) => {
  const p = allPresets().find((x) => x.name === e.target.value);
  if (p) applyPreset(p);
});
$('pitch-preset-save').addEventListener('click', async () => {
  const name = prompt('Name for these settings:', '')?.trim();
  if (!name) return;
  if (pitchPresets.some((p) => p.name === name && p.builtin)) { log(`"${name}" is built in: pick another name`, 'err'); return; }
  if (pitchPresets.some((p) => p.name === name) && !confirm(`Replace your preset "${name}"?`)) return;
  const about = prompt('What is it for? (optional)', '') ?? '';
  try {
    pitchPresets = (await api('pitch-presets', { name, settings: pitchConfig().text, about })).presets;
    localStorage.setItem(PITCH_PRESET_KEY, name);
    buildPitchPresets();
    log(`Saved pitch preset "${name}"`);
  } catch (e) { log(e.message, 'err'); }
});
$('pitch-preset-delete').addEventListener('click', async () => {
  const name = $('pitch-preset').value;
  if (!name || !confirm(`Delete the preset "${name}"?`)) return;
  try { pitchPresets = (await api('pitch-presets/delete', { name })).presets; buildPitchPresets(); } catch (e) { log(e.message, 'err'); }
});

pitchSettingsChanged();
loadPitchPresets();

// The settings as the detector takes them (PitchConfig::Set): name=value words
function pitchConfig() {
  let low = +$('pitch-low').value, high = +$('pitch-high').value;
  if (low > high) [low, high] = [high, low];
  return {
    low, high, mode: segValue('pitch-mode'),
    text: [`mode=${segValue('pitch-mode')}`, `algo=${$('pitch-algo').value}`, `rate=${$('pitch-rate').value}`,
      `low=${low}`, `high=${high}`, `thresh=${$('pitch-thresh').value}`, `pick=${$('pitch-pick').value}`,
      `gate=${$('pitch-gate').value}`, `hop=${$('pitch-hop').value}`, `steady=${$('pitch-steady').value}`,
      `maxnotes=${$('pitch-maxnotes').value}`, `polythresh=${$('pitch-polythresh').value}`,
      `window=${$('pitch-window').value}`, `peakdb=${$('pitch-peakdb').value}`, `mwin=${$('pitch-mwin').value}`,
      `onset=${$('pitch-onset').value}`, `skew=${$('pitch-skew').value}`].join(' '),
  };
}

// The detector's input follows the mode: Samples, the Sample Selector's sound (File); Virtual Pedal, the audio
// interface (Live). Live Pedal: the pedal doesn't report what it hears, so there's nothing to test it on; the
// settings still go into the chain
function lockPitchToMode(m) {
  const src = m === 'virtual' ? 'live' : 'file';
  $('pitch-source').style.display = 'none';
  if (segValue('pitch-source') !== src) { setSeg('pitch-source', src); pitchSettingsChanged(); }
  $('tab-pitch').classList.toggle('pedal-mode', m === 'live');
  updatePitchButton();
}

function updatePitchButton() {
  const live = segValue('pitch-source') === 'live';
  if (session.mode === 'live') {
    $('pitch-go').textContent = 'Detect';
    $('pitch-go').disabled = true;
    $('pitch-msg').classList.remove('err');
    $('pitch-msg').textContent = 'The pedal doesn\'t report the notes it hears yet: to try the detector, use Samples Mode '
      + 'or Virtual Pedal Mode. The settings here still go into the chain.';
    return;
  }
  $('pitch-go').disabled = false;
  if (/^The pedal doesn't report/.test($('pitch-msg').textContent)) $('pitch-msg').textContent = '';
  $('pitch-go').textContent = !live ? 'Detect' : pitchLive.on ? '■ Stop' : '● Listen';
  if (live && !pitchLive.on) {
    $('pitch-msg').classList.remove('err');
    $('pitch-msg').textContent = link.virtual ? 'listens to your instrument through the virtual pedal' : 'turn the virtual pedal on first (Virtual Pedal: OFF, top right)';
  } else if (!live && (!$('pitch-msg').textContent || /virtual pedal|listening|sound playing/i.test($('pitch-msg').textContent))) {
    $('pitch-msg').classList.remove('err');
    $('pitch-msg').textContent = pitchWanted()
      ? 'on: follows the sound playing (▶, top right)' : 'off in this chain: Detect tries it on the sound playing (top right)';
  }
}

function pitchStatsText(info) {
  const mops = info.ops / 1e6;
  return `Analysed at ${(info.rate / 1000).toFixed(1)} kHz: ${(info.window * 1000).toFixed(0)} ms ` +
    `window, a reading every ${(info.hop * 1000).toFixed(0)} ms, each describing about ${(info.delay * 1000).toFixed(0)} ms ` +
    `back (plus the steady readings). Work: about ${mops < 10 ? mops.toFixed(1) : mops.toFixed(0)} million ` +
    `multiply-adds a second: roughly ${Math.round(info.ops * 1.75 / 2.8e6)}% of the pedal's STM32 (280 MHz), ` +
    `${Math.round(info.ops * 1.75 / 6e6)}% of a 600 MHz GD32H7 (estimates; "bench pitch" on the pedal measures it).`;
}

function pitchLiveStart() {
  const msg = $('pitch-msg');
  if (!link.virtual) {
    msg.textContent = 'turn the virtual pedal on first (Virtual Pedal: OFF, top right): it listens to the audio interface';
    msg.classList.add('err');
    return;
  }
  pitchResult = null;
  pitchLive.cfg = pitchConfig();
  pitchLive.frames = [];
  pitchLive.on = true;
  link.post([`pitch on ${pitchLive.cfg.text}`]);
  msg.classList.remove('err');
  msg.textContent = 'listening…';
  updatePitchButton();
  pitchDirty = true;
}

// Recording the interface's input (Live): the virtual pedal writes samples/recordings/<name>.wav
const pitchRec = { on: false, started: 0, timer: null };
function pitchRecShow() {
  const s = Math.floor((performance.now() - pitchRec.started) / 1000);
  $('pitch-rec').textContent = pitchRec.on ? `■ Stop  ${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}` : '⏺ Record';
  $('pitch-rec').classList.toggle('recording', pitchRec.on);
}
function pitchRecEnded() {
  pitchRec.on = false;
  clearInterval(pitchRec.timer);
  pitchRecShow();
}
$('pitch-rec').addEventListener('click', () => {
  const msg = $('rec-msg');
  if (!link.virtual) {
    msg.textContent = 'turn the virtual pedal on first (top right): it records the audio interface';
    msg.classList.add('err');
    return;
  }
  if (pitchRec.on) { link.post(['pitch rec off']); return; }
  const stamp = new Date().toISOString().slice(0, 19).replace(/[-:]/g, '').replace('T', '-');
  const name = $('pitch-rec-name').value.trim().replace(/\s+/g, '-') || 'rec-' + stamp;
  if (!/^[A-Za-z0-9_-][A-Za-z0-9_.-]*$/.test(name)) {
    msg.textContent = 'name: letters, digits, - _ . only';
    msg.classList.add('err');
    return;
  }
  link.post([`pitch rec ${name}`]);
});
function pitchRecEvent(w) {  // "@pitchrec started <file>", "@pitchrec saved <file> <s>", "@pitchrec error <why>"
  const msg = $('rec-msg');
  if (w[1] === 'started') {
    pitchRec.on = true;
    pitchRec.started = performance.now();
    clearInterval(pitchRec.timer);
    pitchRec.timer = setInterval(pitchRecShow, 250);
    pitchRecShow();
    msg.classList.remove('err');
    msg.textContent = `recording samples/recordings/${w[2]}…`;
  } else if (w[1] === 'saved') {
    pitchRecEnded();
    msg.classList.remove('err');
    msg.textContent = `saved samples/recordings/${w[2]} (${w[3]} s)`;
    log(`recording saved: samples/recordings/${w[2]} (${w[3]} s)`, 'info');
    pickSample(w[2]);
  } else {
    pitchRecEnded();
    msg.textContent = 'recording: ' + w.slice(2).join(' ');
    msg.classList.add('err');
  }
}

function pitchLiveStop(send = true) {
  if (pitchLive.on && send && link.virtual) link.post(['pitch off']);
  pitchLive.on = false;
  updatePitchButton();
}

function pitchLiveInfo(w) {
  if (!pitchLive.on) return;
  pitchLive.info = { rate: +w[1], window: +w[2], hop: +w[3], delay: +w[4], ops: +w[5] };
  pitchLive.frames = [];
  $('pitch-stats').textContent = pitchStatsText(pitchLive.info);
}

function pitchLiveFrame(w) {
  if (!pitchLive.on) return;
  let i = 4;
  const notes = () => {
    const n = +w[i++], out = [];
    for (let k = 0; k < n; k++, i += 2) out.push([+w[i], +w[i + 1]]);
    return out;
  };
  const raw = notes(), held = notes();
  const f = [+w[1], +w[2], +w[3], raw, held], fr = pitchLive.frames;
  fr.push(f);
  let drop = 0;
  while (drop < fr.length && fr[drop][0] < f[0] - PITCH_LIVE_SECONDS) drop++;
  if (drop) fr.splice(0, drop);
  pitchDirty = true;
}

// Live: the latest reading, and the last 10 seconds on the roll (redrawn at most 20 times a second)
function showPitchLive() {
  const fr = pitchLive.frames, cfg = pitchLive.cfg;
  const last = fr.length ? fr[fr.length - 1] : null;
  showPitchFrame(last, cfg.mode, cfg.low, cfg.high);
  const now = performance.now();
  if (now - pitchLive.rollAt < 50) { pitchDirty = true; return; }
  pitchLive.rollAt = now;
  const t0 = last ? last[0] - PITCH_LIVE_SECONDS : 0;
  const frames = fr.map(([t, ...rest]) => [t - t0, ...rest]);
  const roll = renderRoll($('pitch-roll'), { frames, hop: pitchLive.info?.hop ?? 0.01, duration: PITCH_LIVE_SECONDS }, cfg.low, cfg.high);
  drawRoll($('pitch-roll'), roll, null);
}

function showPitchTab() {
  let what;
  try { what = currentInput().replace(/^sample:/, ''); } catch { what = 'no sample picked yet (Sample Selector)'; }
  $('pitch-input').textContent = what;
  if (pitchResult) drawPitchRoll();
  updatePitchButton();
  pitchDirty = true;
}

// What the detector found in the sound playing (its --pitch-out; null: it didn't run), with the settings it had
function showPitchResult(data, settings = '') {
  const v = presetValues(settings);
  pitchResult = data && { data, mode: v.mode, low: +v.low, high: +v.high, roll: null };
  if (data) {
    data.duration = player.duration;
    $('pitch-stats').textContent = pitchStatsText(data);
  }
  if ($('tab-pitch').classList.contains('active')) showPitchTab();  // Else when it's opened: the roll needs its size
}
function drawPitchRoll() {
  pitchResult.roll = renderRoll($('pitch-roll'), pitchResult.data, pitchResult.low, pitchResult.high);
}

function showPitchAt(t) {
  const r = pitchResult;
  showPitchFrame(r ? frameAt(r.data.frames, t) : null, r?.mode, r?.low ?? +$('pitch-low').value, r?.high ?? +$('pitch-high').value);
  drawRoll($('pitch-roll'), r?.roll, r ? t : null);
}

// One reading on the keyboard, the fretboard and the readout. mode: 'mono' or 'poly'
function showPitchFrame(f, mode, low, high) {
  const held = f ? f[4] : [], main = f ? f[2] : -1;
  if (!held.length) tuner.note = null;
  drawKeyboard($('pitch-keys'), low, high, held, main);
  drawFretboard($('pitch-frets'), INSTRUMENTS[segValue('pitch-instrument')], held, main);
  if (!held.length) {
    $('pitch-chord').textContent = '–';
    $('pitch-notes').textContent = f ? `${f[1].toFixed(0)} dBFS` : '';
  } else if (mode === 'mono') {
    const [m, clarity] = held[0];
    const cents = Math.round((m - Math.round(m)) * 100);
    tuner.target = (m - Math.round(m)) * 100;
    if (tuner.note !== Math.round(m)) tuner.at = tuner.target;  // A new note: the needle jumps, then settles
    tuner.note = Math.round(m);
    $('pitch-chord').textContent = noteName(m);
    $('pitch-notes').textContent = `${noteHz(m).toFixed(1)} Hz · ${cents >= 0 ? '+' : ''}${cents} cents · clarity ${clarity.toFixed(2)}`;
  } else {
    const c = chordName(held);
    $('pitch-chord').textContent = c.name;
    $('pitch-notes').textContent = c.detail;
  }
}

// The tuner's needle eases toward the latest reading, so it doesn't jitter
const tuner = { note: null, target: 0, at: 0 };
function animateTuner() {
  if (segValue('pitch-mode') !== 'mono') return;
  if (tuner.note == null) {
    drawTuner($('pitch-tuner'), null);
    $('tuner-note').textContent = '–';
    $('tuner-cents').textContent = '';
    return;
  }
  tuner.at += (tuner.target - tuner.at) * 0.25;
  drawTuner($('pitch-tuner'), tuner.at);
  const c = Math.round(tuner.at);
  $('tuner-note').textContent = noteName(tuner.note);
  $('tuner-cents').textContent = Math.abs(c) <= 2 ? 'in tune' : `${c > 0 ? '+' : ''}${c} cents`;
}

function animatePitch() {
  if ($('tab-pitch').classList.contains('active')) animateTuner();
  if (!$('tab-pitch').classList.contains('active')) {
    // Not shown: nothing to draw
  } else if (pitchLive.on) {
    if (pitchDirty) { pitchDirty = false; showPitchLive(); }
  } else if (pitchDirty || player.playing) {
    pitchDirty = false;
    showPitchAt(player.heard);
  }
  requestAnimationFrame(animatePitch);
}
requestAnimationFrame(animatePitch);

$('pitch-go').addEventListener('click', () => {
  if (segValue('pitch-source') !== 'live') { pitchTried = state.chain; updatePitchButton(); playInput(); }
  else if (pitchLive.on) pitchLiveStop();
  else pitchLiveStart();
});
$('pitch-roll').addEventListener('click', (e) => {
  if (!pitchResult?.roll) return;
  const rect = e.target.getBoundingClientRect();
  const { left, dur } = pitchResult.roll;
  player.seek(Math.max(0, (e.clientX - rect.left - left) / (rect.width - left)) * dur);
  pitchDirty = true;
});
window.addEventListener('resize', () => { if ($('tab-pitch').classList.contains('active')) showPitchTab(); });

// The helper built the saved chain to play it: the chain on screen, if it's that one unchanged
function savedChainBuilt() {
  const c = session.chain;
  if (c?.name !== state.chain || session.chainDirty || session.built.get(c.name) === c.key) return;  // Known already
  session.chainBuilt();
}

// ---- Before / After and volume (the top bar): the sound playing's, or the virtual pedal's ----

const listenAB = (which) => {
  if (link.virtual) link.hw('bypass', which === 'dry' ? 1 : 0);
  player.select(which);
  $('listen-dry').classList.toggle('on', which === 'dry');
  $('listen-wet').classList.toggle('on', which === 'wet');
};
$('listen-dry').addEventListener('click', () => listenAB('dry'));
$('listen-wet').addEventListener('click', () => listenAB('wet'));
$('listen-volume').addEventListener('input', (e) => {
  player.setVolume(+e.target.value);
  if (link.virtual) link.hw('volume', +e.target.value / 0.7);  // The slider's default (0.7) is the pedal's own level
});
// A new input, or how it's rendered
for (const id of ['gen-kind', 'gen-freq', 'gen-len', 'render-tail', 'render-events']) {
  $(id).addEventListener('change', () => { showSampleName(); soundChanged(); });
}
document.querySelectorAll('input[name=render-src]').forEach((r) => r.addEventListener('change', () => { showSampleName(); soundChanged(); }));

// Samples Mode's top right: what's playing, scrolling when it doesn't fit
function inputName() {
  const src = document.querySelector('input[name=render-src]:checked')?.value;
  if (src === 'sample') return chosenSample ? chosenSample.split('/').pop() : 'No sample chosen';
  const kind = $('gen-kind').value;
  return `Test sound: ${$('gen-kind').selectedOptions[0]?.textContent ?? kind}` + (kind === 'pluck' || kind === 'sine' ? `, ${$('gen-freq').value} Hz` : '');
}
function showSampleName() {
  const b = $('sample-selector'), s = $('sample-name');
  s.textContent = inputName();
  b.title = `${s.textContent}: click to choose another sample or test sound`;
  b.classList.remove('scroll');
  requestAnimationFrame(() => {
    const over = s.scrollWidth - (b.clientWidth - 20);
    if (over <= 0 || !b.clientWidth) return;
    b.style.setProperty('--marquee-shift', `-${over}px`);
    b.style.setProperty('--marquee-time', `${Math.max(6, over / 12).toFixed(1)}s`);
    b.classList.add('scroll');
  });
}

// ---- Virtual pedal: the firmware app on this computer, played through the audio interface ----

const VP_KEY = 'pedal.virtual';  // The last choices
function vpMsg(text, err = false) {
  $('vp-msg').textContent = text;
  $('vp-msg').classList.toggle('err', err);
}

async function openVirtual() {
  if (link.virtual) { $('connect').click(); return; }  // On: the button stops it
  const saved = JSON.parse(localStorage.getItem(VP_KEY) || '{}');
  $('vp-channel').value = saved.channel ?? 1;
  $('vp-gain').value = saved.gain ?? 0;
  $('vp-shared').checked = !!saved.shared;
  $('vp-start').disabled = true;
  $('vp-dialog').hidden = false;
  vpMsg('Finding the audio interfaces (the first time builds the virtual pedal: about a minute)…');
  let devices;
  try {
    devices = await api('vpedal/devices?chain=' + encodeURIComponent(state.chain || 'flinch'));
  } catch (e) {
    vpMsg(e.message, true);
    return;
  }
  if (devices.error) { vpMsg(devices.error, true); return; }
  const fill = (sel, list, want) => {
    sel.innerHTML = '';
    for (const d of list) sel.append(h('option', { value: d.index, textContent: d.name + (d.default ? ' (default)' : '') }));
    const byName = list.find((d) => d.name === want);
    sel.value = byName ? byName.index : (list.find((d) => d.default)?.index ?? list[0]?.index ?? '');
  };
  fill($('vp-in'), devices.inputs, saved.inName);
  fill($('vp-out'), devices.outputs, saved.outName);
  // Driver: the ASIO drivers first (the interface's own, lowest latency), then Windows audio. The default is the
  // one picked last time, else an ASIO driver named like the chosen input (Focusrite...), else Windows audio.
  const drv = $('vp-driver');
  drv.innerHTML = '';
  for (const a of devices.asio ?? []) drv.append(h('option', { value: 'asio:' + a.index, textContent: `ASIO: ${a.name}` }));
  drv.append(h('option', { value: 'wasapi', textContent: `Windows audio (${devices.backend || 'WASAPI'})` }));
  const inName = $('vp-in').selectedOptions[0]?.textContent ?? '';
  const brand = (devices.asio ?? []).find((a) => inName && a.name.split(' ')[0] && inName.includes(a.name.split(' ')[0])
    && !/thunderbolt/i.test(a.name));
  drv.value = [...drv.options].some((o) => o.textContent === saved.driver)
    ? [...drv.options].find((o) => o.textContent === saved.driver).value
    : brand ? 'asio:' + brand.index : 'wasapi';
  showDriver();
  vpMsg(`${devices.backend}: ${devices.inputs.length} inputs, ${devices.outputs.length} outputs.`);
  $('vp-start').disabled = false;
}

function showDriver() {
  document.querySelector('.vp-grid').classList.toggle('asio', $('vp-driver').value.startsWith('asio:'));
}
$('vp-driver').addEventListener('change', showDriver);

$('vconnect').addEventListener('click', openVirtual);
$('vp-cancel').addEventListener('click', () => { $('vp-dialog').hidden = true; });
let lastVirtual = null;         // The options the virtual pedal was started with
let restartingVirtual = false;  // Stopping it only to start it again on another chain

async function startVirtual(opts) {
  // The page's own audio would hold the interface open, and exclusive mode needs it to itself
  stopPlaying();
  await player.release();
  await toServer(opts.chain);
  const info = await link.connectVirtual(opts);
  lastVirtual = opts;
  setOnline(true);
  listenAB(player.which ?? 'wet');
  log(`virtual pedal: chain '${info.chain}', ${info.audio}`, 'info');
  await sync();
  if (pitchLive.on) link.post([`pitch on ${pitchLive.cfg.text}`]);  // Back after a chain switch
  updatePitchButton();
}

// The chain picker while the virtual pedal runs: the same interface and settings, another chain
// True if it runs `chain`; if not it goes back to `prev` (or offline, if that fails too)
async function restartVirtual(chain, prev) {
  restartingVirtual = true;
  await link.disconnect();
  restartingVirtual = false;
  log(`virtual pedal: switching to '${chain}' (building it first if it changed)…`, 'info');
  const start = async (name) => {
    try {
      await startVirtual({ ...lastVirtual, chain: name, volume: +$('listen-volume').value / 0.7 });
      return true;
    } catch (e) {
      log(`virtual pedal (${name}): ` + e.message, 'err');
      return false;
    }
  };
  if (await start(chain)) return true;
  if (prev && prev !== chain && await start(prev)) return false;
  setOnline(false);
  hwTouched.clear();
  await loadOffline(prev || chain);
  return false;
}

$('vp-start').addEventListener('click', async () => {
  const opts = {
    chain: state.chain || 'flinch', in: +$('vp-in').value, out: +$('vp-out').value,
    channel: +$('vp-channel').value || 1, gain: +$('vp-gain').value || 0, shared: $('vp-shared').checked,
    volume: +$('listen-volume').value / 0.7,
    asio: $('vp-driver').value.startsWith('asio:') ? +$('vp-driver').value.slice(5) : -1,
  };
  localStorage.setItem(VP_KEY, JSON.stringify({
    chain: opts.chain, channel: opts.channel, gain: opts.gain, shared: opts.shared,
    driver: $('vp-driver').selectedOptions[0]?.textContent,
    inName: $('vp-in').selectedOptions[0]?.textContent.replace(/ \(default\)$/, ''),
    outName: $('vp-out').selectedOptions[0]?.textContent.replace(/ \(default\)$/, ''),
  }));
  $('vp-start').disabled = true;
  vpMsg(`Starting '${opts.chain}' (building it first if it changed)…`);
  try {
    await startVirtual(opts);
    $('vp-dialog').hidden = true;
  } catch (e) {
    vpMsg(e.message, true);
  }
  $('vp-start').disabled = false;
});

// ---- Leaving the page with unsaved work, or live changes the pedal won't start with ----

window.addEventListener('beforeunload', (e) => {
  if (!flashingChain && !session.unsaved().length && !session.lostAtPowerOff().length) return;
  e.preventDefault();
  e.returnValue = '';
});

// ---- Start ----

async function start() {
  setOnline(false);
  hosted = await api('config').then((c) => c.hosted, () => false);
  document.body.classList.toggle('hosted', hosted);
  session.hosted = hosted;
  if (session.mode && session.modeProblem(session.mode)) session.mode = null;
  showSession();
  if (!session.ready) openLanding();
  try {
    [chains, modules, envelopes] = await Promise.all([api('chains'), api('modules'), api('envelopes')]);
    cpu = await api('cpu').catch(() => null);
  } catch (e) {
    log(hosted ? 'The server is not answering: try again in a moment' : 'The helper is not running: start software/tools/web/serve.py', 'err');
  }
  builtins = await loadBuiltins();
  lib = new Library(lib.store, builtins);
  const handle = canPickFolder() ? await rememberedFolder() : null;
  if (handle) {
    const perm = await handle.queryPermission({ mode: 'readwrite' }).catch(() => 'denied');
    if (perm === 'granted') lib = new Library(new FolderStore(handle), builtins);
    else folderWaiting = handle;
  }
  showFolder();
  await movePresetsFromStorage();
  buildPalette();
  await refreshUserChains();
  buildEnvelopeLists();
  await makePedal();
  const last = localStorage.getItem(LAST_CHAIN_KEY);
  await loadOffline([...chains, ...userChains].some((c) => c.name === last) ? last : 'flinch');
  showScreen('chain', { force: true });
  searchSamples();
  if (!PedalLink.supported()) log('No Web Serial in this browser: offline only. Chrome or Edge can connect to the pedal.', 'info');
}

start();
