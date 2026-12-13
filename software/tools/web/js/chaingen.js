// Turns a chain graph into a chain file (app/chains/<name>.cpp), and checks the graph first.
//
// A graph is {nodes: [{id, type, cls, name, x, y}], wires: [{from, to, port}], setup: [lines], envelope}:
//   type  'input' | 'output' | 'effect' | 'source' | 'mixer' | 'multiply'
//   cls   C++ class for effect/source/mixer nodes ("Tremolo"), with its header in the module catalogue
//   name  instance name: the parameters' prefix ("trem" -> trem.rate)
//   wire  from node `from`'s output to input `port` (0; 0/1 for multiply; 0..7 for a mixer, channels A-H) of
//         node `to`. An output may feed several inputs (that's a split). A mixer needs only the inputs it uses:
//         it gets as many channels as its last wired input.
//   envelope  the envelope file the chain starts with (app/envelopes/<envelope>.cpp), default 'default'
//
// The file starts with the graph as JSON on one line ("// graph: {...}"), so the editor can open it again.

export const INPUTS = { input: 0, output: 1, effect: 1, source: 0, mixer: 8, multiply: 2 };
export const HAS_OUTPUT = (type) => type !== 'output';
const RESERVED = new Set(['led', 'tempo', 'buf', 'frames', 'in', 'out', 'route', 'set']);
const CPP_WORDS = new Set(['and', 'auto', 'bool', 'break', 'case', 'char', 'class', 'const', 'default', 'delete', 'do',
  'double', 'else', 'enum', 'float', 'for', 'if', 'int', 'long', 'new', 'not', 'or', 'return', 'short', 'static',
  'struct', 'switch', 'this', 'union', 'void', 'while', 'xor']);

// Problems that stop the graph from becoming a chain; [] when it's fine
// Module classes that follow the chain's pitch detector (CHAIN_PITCH)
export const FOLLOWS_PITCH = new Set(['Synth']);

// Voices a Synth gets from the chain's pitch settings: 1 for one note, maxnotes (6 unless set) for chords
export function pitchVoices(settings) {
  if (!/(^| )mode=poly( |$)/.test(settings || '')) return 1;
  const m = (settings.match(/(?:^| )maxnotes=(\d+)/) || [])[1];
  return Math.max(1, Math.min(6, m ? +m : 6));
}

export function check(graph, modules) {
  const problems = [];
  const byId = new Map(graph.nodes.map((n) => [n.id, n]));
  const inputs = graph.nodes.filter((n) => n.type === 'input');
  const outputs = graph.nodes.filter((n) => n.type === 'output');
  if (inputs.length !== 1) problems.push('needs exactly one input');
  if (outputs.length !== 1) problems.push('needs exactly one output');

  const names = new Set();
  for (const n of graph.nodes) {
    if (n.type === 'input' || n.type === 'output' || n.type === 'multiply') continue;
    if (!/^[a-z][a-z0-9_]{0,11}$/.test(n.name)) problems.push(`'${n.name}': names are lowercase letters, digits and _ (up to 12)`);
    else if (RESERVED.has(n.name) || CPP_WORDS.has(n.name)) problems.push(`'${n.name}' is reserved`);
    else if (names.has(n.name)) problems.push(`two modules called '${n.name}'`);
    names.add(n.name);
    if (!modules.some((m) => m.cls === n.cls)) problems.push(`unknown module class '${n.cls}'`);
  }

  for (const n of graph.nodes) {
    if (n.type === 'mixer' && !graph.wires.some((w) => w.to === n.id)) problems.push(`${label(n)}: no input is connected`);
    for (let port = 0; port < INPUTS[n.type]; port++) {
      const count = graph.wires.filter((w) => w.to === n.id && w.port === port).length;
      if (count === 0 && n.type !== 'mixer') problems.push(`${label(n)}: input ${portName(n, port)} isn't connected`);
      if (count > 1) problems.push(`${label(n)}: input ${portName(n, port)} has ${count} wires`);
    }
  }
  for (const w of graph.wires) {
    if (!byId.has(w.from) || !byId.has(w.to)) problems.push('a wire ends nowhere');
  }
  // The pedal's registry holds 32 modules, some of them its own: the LEDs, the LFOs, the level detector and envelopes
  const { lfos, envelopes, pitch } = chainExtras(graph);
  const room = 32 - 1 - lfos - (envelopes ? envelopes + 1 : 0);
  const modulesUsed = graph.nodes.filter((n) => ['effect', 'source', 'mixer'].includes(n.type)).length;
  if (modulesUsed > room) problems.push(`${modulesUsed} modules: with ${lfos} LFOs and ${envelopes} envelopes a chain can have up to ${room}`);
  // Modules that play the notes found need the chain's pitch detector
  for (const n of graph.nodes.filter((x) => FOLLOWS_PITCH.has(x.cls))) {
    if (!pitch) problems.push(`${label(n)}: plays the notes the pitch detector finds: pick Pitch in the toolbar`);
  }
  if (!problems.length && order(graph) === null) problems.push('the wiring has a loop');
  return problems;
}

export function label(n) {
  if (n.type === 'input') return 'in';
  if (n.type === 'output') return 'out';
  if (n.type === 'multiply') return `× (${n.id})`;
  return n.name;
}

export function portName(n, port) {
  return INPUTS[n.type] > 1 ? 'ABCDEFGH'[port] : '';
}

// A mixer's channels: up to its last wired input
export function mixerChannels(graph, n) {
  return Math.max(1, ...graph.wires.filter((w) => w.to === n.id).map((w) => w.port + 1));
}

// Nodes that feed the output, in processing order; null if there's a loop
export function order(graph) {
  const byId = new Map(graph.nodes.map((n) => [n.id, n]));
  const out = graph.nodes.find((n) => n.type === 'output');
  const result = [];
  const state = new Map();  // id -> 'visiting' | 'done'
  const visit = (id) => {
    if (state.get(id) === 'done') return true;
    if (state.get(id) === 'visiting') return false;
    state.set(id, 'visiting');
    const ins = graph.wires.filter((w) => w.to === id).sort((a, b) => a.port - b.port);
    for (const w of ins) if (!visit(w.from)) return false;
    state.set(id, 'done');
    result.push(byId.get(id));
    return true;
  };
  if (!out) return [];
  return visit(out.id) ? result : null;
}

function cString(s) {
  return '"' + s.replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
}

// The chain file for a graph that passed check()
export function generate(name, graph, modules) {
  const nodes = order(graph);
  const used = graph.nodes.filter((n) => !nodes.includes(n));
  const fanout = (id) => graph.wires.filter((w) => w.from === id).length;
  const inputOf = (n, port) => graph.wires.find((w) => w.to === n.id && w.port === port)?.from;
  const cls = new Map(modules.map((m) => [m.cls, m]));
  const instances = nodes.filter((n) => ['effect', 'source', 'mixer'].includes(n.type));

  // Each node's output buffer. An effect, mixer or multiply works in place on its (first) input's buffer
  // when nothing else reads that buffer; otherwise it gets its own.
  const bufOf = new Map();
  const decls = [];
  const body = [];
  let nextBuf = 0;
  const newBuf = () => { const b = `b${nextBuf++}`; decls.push(b); return b; };
  for (const n of nodes) {
    if (n.type === 'input') { bufOf.set(n.id, 'buf'); continue; }
    if (n.type === 'output') {
      const src = bufOf.get(inputOf(n, 0));
      if (src !== 'buf') body.push(`std::copy_n(${src}, frames, buf);`);
      continue;
    }
    if (n.type === 'source') {
      const b = newBuf();
      bufOf.set(n.id, b);
      body.push(`${n.name}.Process(${b}, frames);`);
      continue;
    }
    if (n.type === 'mixer') {
      // In place on the first wired input's buffer when nothing else reads it
      const ins = Array.from({ length: mixerChannels(graph, n) }, (_, port) => inputOf(n, port));
      const a = ins.find(Boolean);
      const inPlace = fanout(a) === 1 && ins.filter((x) => x === a).length === 1;
      const target = inPlace ? bufOf.get(a) : newBuf();
      bufOf.set(n.id, target);
      const bufs = ins.map((x) => (x ? bufOf.get(x) : 'nullptr'));
      if (bufs.length === 2 && !bufs.includes('nullptr')) body.push(`${n.name}.Process(${bufs[0]}, ${bufs[1]}, ${target}, frames);`);
      else body.push(`{ const float *in[] = {${bufs.join(', ')}}; ${n.name}.Process(in, ${target}, frames); }`);
      continue;
    }
    const a = inputOf(n, 0);
    const inPlace = fanout(a) === 1 && !(INPUTS[n.type] === 2 && inputOf(n, 1) === a);
    let target = bufOf.get(a);
    if (!inPlace) {
      target = newBuf();
      if (n.type === 'effect') body.push(`std::copy_n(${bufOf.get(a)}, frames, ${target});`);
    }
    bufOf.set(n.id, target);
    if (n.type === 'effect') body.push(`${n.name}.Run(${target}, frames);`);
    if (n.type === 'multiply') body.push(`Multiply(${bufOf.get(a)}, ${bufOf.get(inputOf(n, 1))}, ${target}, frames);`);
  }

  // A readable summary of the wiring for the file's header
  const summary = nodes.filter((n) => n.type !== 'input').map((n) => {
    const ins = graph.wires.filter((w) => w.to === n.id).sort((a, b) => a.port - b.port)
      .map((w) => (n.type === 'mixer' ? `${portName(n, w.port)}: ` : '') + label(graph.nodes.find((x) => x.id === w.from)));
    const what = n.cls ? ` (${n.cls})` : '';
    return `//   ${label(n)}${what} <- ${ins.join(', ') || '-'}`;
  });

  const headers = new Set(['app/Chain.h']);
  for (const n of instances) headers.add(cls.get(n.cls).header);
  if (nodes.some((n) => n.type === 'multiply')) headers.add('lib/dsp/Blocks.h');
  const setup = (graph.setup || []).map((l) => l.trim()).filter((l) => l && !l.startsWith('#'));
  const width = Math.max(0, ...instances.map((n) => n.cls.length));
  const envelope = graph.envelope || 'default';
  const { lfos, envelopes, pitch } = chainExtras(graph);

  const lines = [
    '// graph: ' + JSON.stringify({ nodes: graph.nodes, wires: graph.wires, setup: graph.setup || [], envelope, lfos, envelopes, pitch }),
    `// Chain '${name}', made with the chain editor (software/tools/web). Edit it there: saving from the editor`,
    '// replaces this file.',
    '//',
    ...summary,
    ...(used.length ? ['//', `// Not connected to the output, so left out: ${used.map(label).join(', ')}`] : []),
    '',
    `#define CHAIN_LFOS ${lfos}       // LFOs lfoA... (up to 8)`,
    `#define CHAIN_ENVELOPES ${envelopes}  // Input envelopes env1... (up to 4)`,
    ...(pitch ? [`#define CHAIN_PITCH ${cString(pitch)}  // The pitch detector's settings (a Synth follows it)`] : []),
    '',
    '#include <algorithm>',
    '',
    ...[...headers].sort((a, b) => (a === 'app/Chain.h' ? -1 : b === 'app/Chain.h' ? 1 : a.localeCompare(b)))
      .map((h) => `#include "${h}"`),
    '',
    `const char *const kChainName = ${cString(name)};`,
    `CHAIN_ENVELOPE(${envelope});  // The input envelopes' settings: app/envelopes/${envelope}.cpp`,
    'const char *const kChainSetup[] = {',
    ...setup.map((l) => `    ${cString(l)},`),
    '    nullptr,',
    '};',
    '',
    ...instances.map((n) => `static ${n.cls.padEnd(width)} ${n.name}(${cString(n.name)}`
      + (n.type === 'mixer' && mixerChannels(graph, n) !== 2 ? `, ${mixerChannels(graph, n)}` : '') + ');'),
    '',
    instances.length
      ? `static Module *const kModules[] = {${instances.map((n) => '&' + n.name).join(', ')}};`
      : 'static Module *const kModules[] = {nullptr};',
    '',
    'Module *const *Chain_Modules(size_t &count)',
    '{',
    instances.length ? '    count = sizeof(kModules) / sizeof(kModules[0]);' : '    count = 0;',
    '    return kModules;',
    '}',
    '',
    'void Chain_Process(float *buf, size_t frames)',
    '{',
    ...(decls.length ? [`    float ${decls.map((b) => `${b}[kMaxBlockFrames]`).join(', ')};`] : []),
    ...body.map((l) => '    ' + l),
    ...(body.length ? [] : ['    (void) buf;', '    (void) frames;']),
    '}',
    '',
  ];
  return lines.join('\n');
}

// The LFOs, input envelopes and pitch settings a graph asks for (4, 2 and none unless it says: app/Chain.h)
export function chainExtras(graph) {
  const int = (v, def, max) => (Number.isInteger(v) && v >= 0 && v <= max ? v : def);
  const pitch = typeof graph.pitch === 'string' && /^[a-z]+=[A-Za-z0-9.\-]+( [a-z]+=[A-Za-z0-9.\-]+)*$/.test(graph.pitch.trim())
    ? graph.pitch.trim() : '';
  return { lfos: int(graph.lfos, 4, 8), envelopes: int(graph.envelopes, 2, 4), pitch };
}

// Setup lines that use an LFO or envelope the chain doesn't have ("route lfoF lpf.freq" with 4 LFOs)
export function missingSources(graph) {
  const { lfos, envelopes } = chainExtras(graph);
  const out = [];
  for (const line of graph.setup || []) {
    for (const m of line.matchAll(/\b(lfo([A-H])|env([1-4]))\b/g)) {
      const over = m[2] ? m[2].charCodeAt(0) - 65 >= lfos : +m[3] > envelopes;
      if (over) out.push(`"${line.trim()}": the chain has ${m[2] ? `${lfos} LFOs` : `${envelopes} envelopes`}, no ${m[1]}`);
    }
  }
  return out;
}

// Reads kChainSetup's strings out of a chain file
export function parseSetup(source) {
  const m = source.match(/kChainSetup\[\]\s*=\s*\{([\s\S]*?)\};/);
  if (!m) return [];
  return [...m[1].matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((x) => x[1].replace(/\\(.)/g, '$1'));
}

// The envelope file a chain starts with (CHAIN_ENVELOPE(<name>)), or 'default'
export function parseEnvelope(source) {
  return source.match(/^\s*CHAIN_ENVELOPE\((\w+)\)/m)?.[1] ?? 'default';
}

// Graphs for the hand-written chains, so they can be opened as a starting point
const IN = (x = 40, y = 200) => ({ id: 'in', type: 'input', x, y });
const OUT = (x, y = 200) => ({ id: 'out', type: 'output', x, y });
const FX = (id, cls, x, y = 200, type = 'effect') => ({ id, type, cls, name: id, x, y });
const line = (...ids) => ids.slice(1).map((to, i) => ({ from: ids[i], to, port: 0 }));

export const TEMPLATES = {
  flinch: { nodes: [IN(), FX('flinch', 'Flinch', 240), OUT(440)], wires: line('in', 'flinch', 'out') },
  softclip: { nodes: [IN(), FX('clip', 'SoftClip', 240), OUT(440)], wires: line('in', 'clip', 'out') },
  tremolo: { nodes: [IN(), FX('trem', 'Tremolo', 240), OUT(440)], wires: line('in', 'trem', 'out') },
  detune: { nodes: [IN(), FX('det', 'Detune', 240), OUT(440)], wires: line('in', 'det', 'out') },
  chorus: { nodes: [IN(), FX('chorus', 'Chorus', 240), OUT(440)], wires: line('in', 'chorus', 'out') },
  flanger: { nodes: [IN(), FX('flanger', 'Flanger', 240), OUT(440)], wires: line('in', 'flanger', 'out') },
  rectifier: { nodes: [IN(), FX('rect', 'Rectifier', 240), OUT(440)], wires: line('in', 'rect', 'out') },
  filters: {
    nodes: [IN(), FX('hpf', 'Hpf', 220), FX('bpf', 'Bpf', 400), FX('lpf', 'Lpf', 580), OUT(760)],
    wires: line('in', 'hpf', 'bpf', 'lpf', 'out'),
  },
  playground: {
    nodes: [IN(), FX('clip', 'SoftClip', 200), FX('trem', 'Tremolo', 360), FX('hpf', 'Hpf', 520), FX('bpf', 'Bpf', 680),
      FX('lpf', 'Lpf', 840), OUT(1000)],
    wires: line('in', 'clip', 'trem', 'hpf', 'bpf', 'lpf', 'out'),
  },
  ringmod: {
    nodes: [IN(40, 140), FX('carrier', 'Oscillator', 220, 300, 'source'), { id: 'm1', type: 'multiply', x: 420, y: 240 },
      FX('blend', 'Mixer', 620, 160, 'mixer'), OUT(820, 160)],
    wires: [{ from: 'in', to: 'blend', port: 0 }, { from: 'in', to: 'm1', port: 0 }, { from: 'carrier', to: 'm1', port: 1 },
      { from: 'm1', to: 'blend', port: 1 }, { from: 'blend', to: 'out', port: 0 }],
  },
};
