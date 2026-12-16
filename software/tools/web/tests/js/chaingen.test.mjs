// The chain editor's checks and code generator (js/chaingen.js)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { check, generate, order, chainExtras, missingSources, pitchVoices, parseSetup, parseEnvelope, mixerChannels,
  TEMPLATES } from '../../js/chaingen.js';

// A catalogue like serve.py's modules()
const MODULES = [
  { cls: 'Flinch', kind: 'effect', header: 'effects/flinch/Flinch.h' },
  { cls: 'Tremolo', kind: 'effect', header: 'effects/tremolo/Tremolo.h' },
  { cls: 'Synth', kind: 'source', header: 'effects/synth/Synth.h' },
  { cls: 'Oscillator', kind: 'source', header: 'effects/oscillator/Oscillator.h' },
  { cls: 'Mixer', kind: 'mixer', header: 'lib/dsp/Mixer.h' },
];

const IN = { id: 'in', type: 'input', x: 0, y: 0 };
const OUT = { id: 'out', type: 'output', x: 0, y: 0 };
const fx = (id, cls = 'Flinch', type = 'effect') => ({ id, type, cls, name: id, x: 0, y: 0 });
const wire = (from, to, port = 0) => ({ from, to, port });

function series(...nodes) {
  const all = [IN, ...nodes, OUT];
  return { nodes: all, wires: all.slice(1).map((n, i) => wire(all[i].id, n.id)), setup: [] };
}

test('a straight chain passes and generates its process function', () => {
  const g = series(fx('flinch'), fx('trem', 'Tremolo'));
  assert.deepEqual(check(g, MODULES), []);
  const src = generate('mine', g, MODULES);
  assert.match(src, /^\/\/ graph: \{/);
  assert.match(src, /const char \*const kChainName = "mine";/);
  assert.match(src, /#include "effects\/flinch\/Flinch.h"/);
  assert.match(src, /static Flinch\s+flinch\("flinch"\);/);
  assert.match(src, /flinch\.Run\(buf, frames\);\n {4}trem\.Run\(buf, frames\);/);
  assert.match(src, /CHAIN_ENVELOPE\(default\);/);
});

test('the graph line opens again as the same graph', () => {
  const g = { ...series(fx('flinch')), setup: ['set flinch.duty 50'], envelope: 'tele1', lfos: 2, envelopes: 1 };
  const src = generate('mine', g, MODULES);
  const back = JSON.parse(src.split('\n')[0].slice('// graph: '.length));
  assert.deepEqual(back.nodes, g.nodes);
  assert.deepEqual(back.wires, g.wires);
  assert.deepEqual(back.setup, g.setup);
  assert.equal(back.envelope, 'tele1');
  assert.equal(back.lfos, 2);
  assert.equal(back.envelopes, 1);
  assert.deepEqual(parseSetup(src), ['set flinch.duty 50']);
  assert.equal(parseEnvelope(src), 'tele1');
  assert.match(src, /#define CHAIN_LFOS 2\b/);
  assert.match(src, /#define CHAIN_ENVELOPES 1\b/);
});

test('check: one input, one output, and every input wired', () => {
  assert.ok(check({ nodes: [IN], wires: [] }, MODULES).includes('needs exactly one output'));
  const g = series(fx('flinch'));
  g.wires = g.wires.filter((w) => w.to !== 'flinch');
  assert.ok(check(g, MODULES).some((p) => /flinch: input {2}isn't connected|flinch: input .*isn't connected/.test(p)));
});

test('check: names, reserved words, duplicates and unknown classes', () => {
  const bad = (node) => check(series(node), MODULES);
  assert.ok(bad(fx('Flinch')).some((p) => p.includes('names are lowercase')));
  assert.ok(bad(fx('buf')).some((p) => p.includes('reserved')));
  assert.ok(bad(fx('chain')).some((p) => p.includes('reserved')));  // The engine's: chain.on
  assert.ok(bad(fx('class')).some((p) => p.includes('reserved')));
  assert.ok(bad({ ...fx('x1'), cls: 'Nope' }).some((p) => p.includes("unknown module class 'Nope'")));
  const twice = series(fx('a'), { ...fx('b'), name: 'a' });
  assert.ok(check(twice, MODULES).some((p) => p.includes("two modules called 'a'")));
});

test('check: a loop is refused, order() says null', () => {
  const m = { id: 'mix', type: 'mixer', cls: 'Mixer', name: 'mix', x: 0, y: 0 };
  const g = {
    nodes: [IN, m, fx('a'), OUT],
    wires: [wire('in', 'mix', 0), wire('a', 'mix', 1), wire('mix', 'a'), wire('a', 'out')],
    setup: [],
  };
  assert.equal(order(g), null);
  assert.ok(check(g, MODULES).includes('the wiring has a loop'));
});

test('a split feeds both branches: the second branch copies the buffer', () => {
  const g = {
    nodes: [IN, fx('a'), fx('b', 'Tremolo'), { id: 'mix', type: 'mixer', cls: 'Mixer', name: 'mix', x: 0, y: 0 }, OUT],
    wires: [wire('in', 'a'), wire('in', 'b'), wire('a', 'mix', 0), wire('b', 'mix', 1), wire('mix', 'out')],
    setup: [],
  };
  assert.deepEqual(check(g, MODULES), []);
  const src = generate('split', g, MODULES);
  assert.match(src, /std::copy_n\(buf, frames, b\d\);/);
  assert.match(src, /mix\.Process\(/);
  assert.equal(mixerChannels(g, g.nodes[3]), 2);
});

test('a Synth needs the chain to have pitch settings', () => {
  const g = series(fx('syn', 'Synth', 'source'));
  g.wires = [wire('syn', 'out')];
  assert.ok(check(g, MODULES).some((p) => p.includes('pick Pitch')));
  g.pitch = 'mode=mono algo=peak';
  assert.deepEqual(check(g, MODULES), []);
  assert.match(generate('s', g, MODULES), /#define CHAIN_PITCH "mode=mono algo=peak"/);
});

test('chainExtras: defaults, limits, and pitch settings checked', () => {
  assert.deepEqual(chainExtras({}), { lfos: 4, envelopes: 2, pitch: '' });
  assert.deepEqual(chainExtras({ lfos: 9, envelopes: -1 }), { lfos: 4, envelopes: 2, pitch: '' });
  assert.deepEqual(chainExtras({ lfos: 0, envelopes: 4 }), { lfos: 0, envelopes: 4, pitch: '' });
  assert.equal(chainExtras({ pitch: 'mode=poly; rm -rf' }).pitch, '');
  assert.equal(chainExtras({ pitch: ' mode=poly maxnotes=4 ' }).pitch, 'mode=poly maxnotes=4');
});

test('the module registry has room for 32: LFOs and envelopes take theirs', () => {
  const many = Array.from({ length: 30 }, (_, i) => fx('m' + i));
  const g = { ...series(...many), lfos: 4, envelopes: 2 };
  assert.ok(check(g, MODULES).some((p) => p.includes('a chain can have up to')));
});

test('missingSources: setup lines using LFOs or envelopes the chain lacks', () => {
  const g = { lfos: 2, envelopes: 1, setup: ['route lfoC flinch.duty range 10 90', 'route env2 flinch.edge range 1 5', 'route lfoA x range 1 2'] };
  const out = missingSources(g);
  assert.equal(out.length, 2);
  assert.match(out[0], /no lfoC/);
  assert.match(out[1], /no env2/);
});

test('pitchVoices: one for a melody, maxnotes for chords', () => {
  assert.equal(pitchVoices(''), 1);
  assert.equal(pitchVoices('mode=mono'), 1);
  assert.equal(pitchVoices('mode=poly'), 6);
  assert.equal(pitchVoices('mode=poly maxnotes=3'), 3);
  assert.equal(pitchVoices('mode=poly maxnotes=12'), 6);
});

test('setup strings are escaped in the C++', () => {
  const g = { ...series(fx('flinch')), setup: ['name "a\\b"'] };
  assert.match(generate('q', g, MODULES), /"name \\"a\\\\b\\"",/);
});

test('every template is a graph that passes with the classes it uses', () => {
  for (const [name, t] of Object.entries(TEMPLATES)) {
    const g = typeof t === 'function' ? t() : (t.graph ?? t);
    const used = new Set(g.nodes.filter((n) => n.cls).map((n) => n.cls));
    const mods = [...used].map((cls) => ({ cls, kind: g.nodes.find((n) => n.cls === cls).type, header: `x/${cls}.h` }));
    assert.deepEqual(check(g, mods), [], `template ${name}`);
  }
});
