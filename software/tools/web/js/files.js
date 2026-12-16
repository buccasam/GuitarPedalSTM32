// The user's files (WORKFLOW.md, "Files"): what each kind holds, and reading and writing them. Pure: no
// browser, no pedal, so tests run it under Node. Where the files are kept is js/folder.js.
//
//   chains/<name>.chain               JSON: the chain editor's graph, and what the pedal starts with
//   presets/<chain>/<name>.preset     commands: values, routes, LFOs, tempo, expression, envelope shapes
//   envshapes/<name>.envshape         commands for one envelope, naming none: "set env.attack 20"
//   triggers/<name>.trigger           commands: each envelope's trigger levels and level detector settings
//
// The command files are protocol lines as `dump` prints them, with "# key: value" lines at the top: the display
// name ("# name: Slow swell") and, in a preset, the chain it was made for ("# chain: mychain").

export const KINDS = {
  chain: { folder: 'chains', ext: '.chain', label: 'chain' },
  preset: { folder: 'presets', ext: '.preset', label: 'preset' },
  envshape: { folder: 'envshapes', ext: '.envshape', label: 'envelope shape' },
  trigger: { folder: 'triggers', ext: '.trigger', label: 'trigger file' },
};

// File names: lowercase letters, digits and _, starting with a letter: safe on every system, and what the server
// accepts as a chain name (serve.py NAME_RE)
export const NAME_RE = /^[a-z][a-z0-9_]{0,23}$/;
export const validName = (name) => NAME_RE.test(name ?? '');

// A file name from a display name: "Slow swell" -> "slow_swell"
export function fileName(display) {
  let s = (display ?? '').toLowerCase().normalize('NFKD').replace(/[\u0300-\u036f]/g, '').replace(/[^a-z0-9]+/g, '_').replace(/^_+|_+$/g, '');
  if (!/^[a-z]/.test(s)) s = 'x' + (s ? '_' + s : '');
  return s.slice(0, 24).replace(/_+$/, '');
}

// ---- Command files ----

const META_RE = /^#\s*([a-z]+):\s*(.*?)\s*$/;

// {meta: {name, chain, ...}, lines: [commands]}. "# key: value" lines before the first command are the meta;
// other comments and blank lines are dropped
export function parseCommands(text) {
  const meta = {};
  const lines = [];
  for (const raw of (text ?? '').split(/\r?\n/)) {
    const line = raw.trim();
    if (!line) continue;
    if (line.startsWith('#')) {
      const m = !lines.length && META_RE.exec(line);
      if (m) meta[m[1]] = m[2];
      continue;
    }
    lines.push(line.replace(/\s+/g, ' '));
  }
  return { meta, lines: migrateLines(lines) };
}

export function writeCommands(meta, lines) {
  const head = Object.entries(meta).filter(([, v]) => v !== undefined && v !== null && v !== '')
    .map(([k, v]) => `# ${k}: ${String(v).replace(/[\r\n]+/g, ' ')}`);
  return [...head, ...lines].join('\n') + '\n';
}

// ---- Triggers and presets: one dump, two files ----

// An envelope's settings (lib/mod/Envelope.h) fall in three groups (WORKFLOW.md, "Triggers"):
//   the trigger file's: how it hears the instrument, calibrated once per instrument
export const TRIGGER_KEYS = ['measure', 'level', 'rearm', 'dlevel', 'drearm', 'window', 'floor', 'reset'];
//   the preset's own: whether it's on and what fires it (the instrument, or the expression pedal)
export const FIRE_KEYS = ['on', 'source', 'explevel'];
//   and the rest is its shape: what it draws once it fires (holdby, retrig, attack ... rcurve)
const TRIGGER_RE = new RegExp(`^set env\\d\\.(${TRIGGER_KEYS.join('|')}) `);
export const isTriggerLine = (line) => TRIGGER_RE.test(line);
export const isTriggerKey = (key) => TRIGGER_KEYS.includes(key);
export const isShapeKey = (key) => !TRIGGER_KEYS.includes(key) && !FIRE_KEYS.includes(key);
// Any envelope setting
export const isEnvelopeLine = (line) => /^set env\d\.[a-z]+ /.test(line);

// Lines from before each envelope had its own trigger: the shared detector's settings (set detect.window 5)
// become each envelope's own, and env1.mode shot/gate is env1.holdby time/trigger. From before the delta:
// env1.rise 6 is env1.dlevel 6, and env1.risetime goes (the delta is over the RMS window). Same as serve.py
// migrate_env_lines. Other lines pass as they are (env1.source rise stays: the firmware reads it as the level
// with measure level-and-delta, what it was).
export function migrateLines(lines) {
  const detect = [];
  const out = [];
  for (const l of lines) {
    const d = /^set detect\.([a-z]+) (\S+)$/.exec(l);
    if (d) { detect.push([d[1], d[2]]); continue; }
    const m = /^set (env\d?)\.mode (shot|gate)$/.exec(l);
    if (m) { out.push(`set ${m[1]}.holdby ${m[2] === 'shot' ? 'time' : 'trigger'}`); continue; }
    if (/^set env\d?\.risetime /.test(l)) continue;
    const r = /^set (env\d?)\.rise (\S+)$/.exec(l);
    if (r) { out.push(`set ${r[1]}.dlevel ${r[2]}`); continue; }
    out.push(l);
  }
  if (detect.length) {
    const envs = [...new Set(out.map((l) => /^set (env\d)\./.exec(l)?.[1]).filter(Boolean))].sort();
    for (const env of envs.length ? envs : ['env1', 'env2']) {
      const own = new Set(out.map((l) => l.split(' ')[1]));
      for (const [k, v] of detect) if (!own.has(`${env}.${k}`)) out.push(`set ${env}.${k} ${v}`);
    }
  }
  return out;
}

// A dump (or any command list) split into what a preset keeps and what a trigger file keeps
export function splitDump(lines) {
  const preset = [], trigger = [];
  for (const l of lines) (isTriggerLine(l) ? trigger : preset).push(l);
  return { preset, trigger };
}

// What a preset file holds: everything but the triggers, and nothing that names the chain. Nor whether the effects were
// switched off (FS1) when it was saved: a preset always loads with them on
export const presetLines = (lines) => lines.filter((l) => !isTriggerLine(l) && !/^(chain|set chain\.on) /.test(l));

// ---- Envelope shapes ----

const SHAPE_RE = /^set env(\d)?\.([a-z]+) (.+)$/;

// Envelope `env` (1 to 4)'s shape from a preset's lines, as an envshape: "set env.attack 20"
export function shapeOf(lines, env) {
  const out = [];
  for (const l of lines) {
    const m = SHAPE_RE.exec(l);
    if (m && m[1] === String(env) && isShapeKey(m[2])) out.push(`set env.${m[2]} ${m[3]}`);
  }
  return out;
}

// An envshape's lines for envelope `env`: "set env.attack 20" -> "set env2.attack 20" (only the shape: a file
// from before kept the trigger and on, which are skipped)
export function applyShape(shape, env) {
  return shape.map((l) => SHAPE_RE.exec(l)).filter((m) => m && isShapeKey(m[2]))
    .map((m) => `set env${env}.${m[2]} ${m[3]}`);
}

// Today's envelope files (app/envelopes/<name>.cpp: trigger and shapes together) as the new files:
// {trigger: [lines], shapes: {1: [envshape lines], ...}}
export function splitEnvelopeFile(lines) {
  lines = migrateLines(lines);
  const trigger = lines.filter(isTriggerLine);
  const shapes = {};
  for (const l of lines) {
    const m = SHAPE_RE.exec(l);
    if (m?.[1] && !shapes[m[1]]) shapes[m[1]] = shapeOf(lines, +m[1]);
  }
  return { trigger, shapes };
}

// ---- Chains ----

// A .chain file: {name, label (the display name), folder (where the chain list shows it: '' for none),
// graph: {nodes, wires, lfos, envelopes, pitch}, startup: {preset, trigger}}
export function parseChain(text, name = '') {
  let data;
  try {
    data = JSON.parse(text);
  } catch {
    throw new Error(`${name || 'the chain'} isn't a chain file (not JSON)`);
  }
  const graph = data?.graph;
  if (!graph || !Array.isArray(graph.nodes) || !Array.isArray(graph.wires)) {
    throw new Error(`${name || 'the chain'} isn't a chain file (no graph)`);
  }
  const startup = data.startup ?? {};
  return {
    name: data.name || name,
    label: typeof data.label === 'string' ? data.label : '',
    folder: typeof data.folder === 'string' ? data.folder : '',
    graph: { nodes: graph.nodes, wires: graph.wires, lfos: graph.lfos, envelopes: graph.envelopes, pitch: graph.pitch ?? '' },
    startup: { preset: startup.preset ?? '', trigger: startup.trigger ?? '' },
  };
}

export function writeChain({ name, label, folder, graph, startup }) {
  const g = { nodes: graph.nodes, wires: graph.wires };
  for (const k of ['lfos', 'envelopes', 'pitch']) if (graph[k] !== undefined && graph[k] !== '') g[k] = graph[k];
  const out = { name, ...(label ? { label } : {}), ...(folder ? { folder } : {}), graph: g };
  if (startup?.preset || startup?.trigger) out.startup = { preset: startup.preset || '', trigger: startup.trigger || '' };
  return JSON.stringify(out, null, 1) + '\n';
}

// A chain folder's name: what people type, kept short and printable (folders only sort the chain list: chain
// names stay unique across them, since presets, builds and the firmware go by the chain's name)
export const validFolder = (name) => typeof name === 'string' && /^[A-Za-z0-9][A-Za-z0-9 _-]{0,31}$/.test(name);

// The same chain? (what decides "needs build": the graph only, not where it's drawn or what it starts with)
export function chainKey(graph) {
  const nodes = graph.nodes.map(({ id, type, cls, name }) => ({ id, type, cls, name }))
    .sort((a, b) => (a.id < b.id ? -1 : 1));
  const wires = graph.wires.map(({ from, to, port }) => `${from}>${to}:${port}`).sort();
  return JSON.stringify({ nodes, wires, lfos: graph.lfos ?? 4, envelopes: graph.envelopes ?? 2, pitch: graph.pitch ?? '' });
}

// What a chain starts with at power-up: the start-up preset's lines, then the trigger file's (the triggers last,
// so a preset made before the split can't override them)
export function startupLines(preset, trigger) {
  return [...presetLines(preset ?? []), ...(trigger ?? []).filter(isTriggerLine)];
}
