// The user's files (WORKFLOW.md, "Files"): what each kind holds, and reading and writing them. Pure: no
// browser, no pedal, so tests run it under Node. Where the files are kept is js/folder.js.
//
//   chains/<name>.chain               JSON: the chain editor's graph, and what the pedal starts with
//   presets/<chain>/<name>.preset     commands: values, routes, LFOs, tempo, expression, envelope shapes
//   envshapes/<name>.envshape         commands for one envelope, naming none: "set env.attack 20"
//   triggers/<name>.trigger           commands: each envelope's level and re-arm, the detector's settings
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
  return { meta, lines };
}

export function writeCommands(meta, lines) {
  const head = Object.entries(meta).filter(([, v]) => v !== undefined && v !== null && v !== '')
    .map(([k, v]) => `# ${k}: ${String(v).replace(/[\r\n]+/g, ' ')}`);
  return [...head, ...lines].join('\n') + '\n';
}

// ---- Triggers and presets: one dump, two files ----

// A trigger line: how the envelopes react to the instrument (WORKFLOW.md: calibrated once per instrument)
export const isTriggerLine = (line) => /^set (detect\.[a-z]+|env\d\.(level|rearm)) /.test(line);
// Any envelope or detector setting
export const isEnvelopeLine = (line) => /^set (detect|env\d)\.[a-z]+ /.test(line);

// A dump (or any command list) split into what a preset keeps and what a trigger file keeps
export function splitDump(lines) {
  const preset = [], trigger = [];
  for (const l of lines) (isTriggerLine(l) ? trigger : preset).push(l);
  return { preset, trigger };
}

// What a preset file holds: everything but the triggers, and nothing that names the chain
export const presetLines = (lines) => lines.filter((l) => !isTriggerLine(l) && !/^chain /.test(l));

// ---- Envelope shapes ----

const SHAPE_RE = /^set env(\d)?\.([a-z]+) (.+)$/;

// Envelope `env` (1 to 4)'s shape from a preset's lines, as an envshape: "set env.attack 20"
export function shapeOf(lines, env) {
  const out = [];
  for (const l of lines) {
    const m = SHAPE_RE.exec(l);
    if (m && m[1] === String(env) && !['level', 'rearm'].includes(m[2])) out.push(`set env.${m[2]} ${m[3]}`);
  }
  return out;
}

// An envshape's lines for envelope `env`: "set env.attack 20" -> "set env2.attack 20" (trigger lines skipped)
export function applyShape(shape, env) {
  return shape.map((l) => SHAPE_RE.exec(l)).filter((m) => m && !['level', 'rearm'].includes(m[2]))
    .map((m) => `set env${env}.${m[2]} ${m[3]}`);
}

// Today's envelope files (app/envelopes/<name>.cpp: trigger and shapes together) as the new files:
// {trigger: [lines], shapes: {1: [envshape lines], ...}}
export function splitEnvelopeFile(lines) {
  const trigger = lines.filter(isTriggerLine);
  const shapes = {};
  for (const l of lines) {
    const m = SHAPE_RE.exec(l);
    if (m?.[1] && !shapes[m[1]]) shapes[m[1]] = shapeOf(lines, +m[1]);
  }
  return { trigger, shapes };
}

// ---- Chains ----

// A .chain file: {name, label (the display name), graph: {nodes, wires, lfos, envelopes, pitch},
// startup: {preset, trigger}}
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
    graph: { nodes: graph.nodes, wires: graph.wires, lfos: graph.lfos, envelopes: graph.envelopes, pitch: graph.pitch ?? '' },
    startup: { preset: startup.preset ?? '', trigger: startup.trigger ?? '' },
  };
}

export function writeChain({ name, label, graph, startup }) {
  const g = { nodes: graph.nodes, wires: graph.wires };
  for (const k of ['lfos', 'envelopes', 'pitch']) if (graph[k] !== undefined && graph[k] !== '') g[k] = graph[k];
  const out = { name, ...(label ? { label } : {}), graph: g };
  if (startup?.preset || startup?.trigger) out.startup = { preset: startup.preset || '', trigger: startup.trigger || '' };
  return JSON.stringify(out, null, 1) + '\n';
}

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
