// The user's file formats (js/files.js)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { parseCommands, writeCommands, splitDump, presetLines, shapeOf, applyShape, splitEnvelopeFile, parseChain,
  writeChain, chainKey, startupLines, fileName, validName, isTriggerLine, migrateLines } from '../../js/files.js';

const dump = readFileSync(new URL('../fixtures/flinch.txt', import.meta.url), 'utf8').split('\n')
  .slice(-60).filter((l) => /^(set|route|bpm|exprange|unroute|longpress|doubletap) /.test(l) || l === 'unroute all');

test('names: safe file names from display names', () => {
  assert.equal(fileName('Slow swell'), 'slow_swell');
  assert.equal(fileName('  Télé bridge #2 '), 'tele_bridge_2');
  assert.equal(fileName('2nd try'), 'x_2nd_try');
  assert.equal(fileName(''), 'x');
  assert.ok(fileName('a'.repeat(40)).length <= 24);
  assert.ok(validName('slow_swell') && !validName('Slow') && !validName('../x') && !validName('_a'));
});

test('command files: meta at the top, comments and blanks dropped, round trip', () => {
  const text = '# name: Slow swell\n# chain: flinch\n\nset flinch.duty   50\n# a note\nroute knob1 flinch.duty 1 abs\n# late: not meta\n';
  const { meta, lines } = parseCommands(text);
  assert.deepEqual(meta, { name: 'Slow swell', chain: 'flinch' });
  assert.deepEqual(lines, ['set flinch.duty 50', 'route knob1 flinch.duty 1 abs']);
  const back = writeCommands(meta, lines);
  assert.deepEqual(parseCommands(back), { meta, lines });
  assert.equal(writeCommands({ name: 'a\nset x 1' }, []), '# name: a set x 1\n');
  assert.deepEqual(parseCommands('set a 1\r\nset b 2\r\n').lines, ['set a 1', 'set b 2']);
});

test('a dump splits into preset and triggers, nothing lost or doubled', () => {
  const { preset, trigger } = splitDump(dump);
  assert.equal(preset.length + trigger.length, dump.length);
  assert.ok(trigger.includes('set env1.floor -80'));
  assert.ok(trigger.includes('set env2.drearm -1'));
  assert.ok(trigger.includes('set env1.measure 0'));
  assert.ok(trigger.includes('set env1.level -40'));
  assert.ok(trigger.includes('set env2.rearm 6'));
  assert.ok(preset.includes('set env1.attack 5'));
  assert.ok(preset.includes('set env1.on 1'));
  // What fires it is the preset's: the instrument or the expression pedal
  assert.ok(preset.includes('set env1.source 0'));
  assert.ok(preset.includes('set env2.explevel 0.5'));
  assert.ok(!preset.some(isTriggerLine));
  assert.deepEqual(presetLines(['chain flinch', ...dump]), preset.filter((l) => !l.startsWith('set chain.on ')));
  assert.deepEqual(presetLines(['set chain.on 0', 'set clip.on 0']), ['set clip.on 0']);
});

test('envelope shapes: taken from one envelope, applied to another', () => {
  const shape = shapeOf(dump, 1);
  assert.ok(shape.includes('set env.attack 5'));
  assert.ok(shape.includes('set env.holdby 0'));
  // Only what it draws: not whether it's on, what fires it or the trigger
  assert.ok(!shape.some((l) => /\.(on|source|explevel|measure|level|rearm|dlevel|drearm|window|floor|reset) /.test(l)));
  assert.ok(shape.every((l) => l.startsWith('set env.')));
  const on2 = applyShape(shape, 2);
  assert.equal(on2.length, shape.length);
  assert.ok(on2.includes('set env2.attack 5'));
  assert.deepEqual(applyShape(['set env.level -10', 'set env.on 0', 'set env1.attack 3', 'route x y'], 3), ['set env3.attack 3']);
});

test("today's envelope files split into a trigger file and a shape per envelope", () => {
  const lines = ['set detect.window 5', 'set env1.level -15', 'set env1.attack 5', 'set env1.rearm 6',
    'set env2.level -20', 'set env2.release 300'];
  const { trigger, shapes } = splitEnvelopeFile(lines);
  assert.deepEqual(trigger, ['set env1.level -15', 'set env1.rearm 6', 'set env2.level -20', 'set env1.window 5', 'set env2.window 5']);
  assert.deepEqual(shapes, { 1: ['set env.attack 5'], 2: ['set env.release 300'] });
});

test('old lines: the shared detector goes to each envelope, mode becomes holdby', () => {
  assert.deepEqual(migrateLines(['set detect.window 5', 'set detect.reset off', 'set env1.mode gate', 'set env3.window 9']),
    ['set env1.holdby trigger', 'set env3.window 9', 'set env1.window 5', 'set env1.reset off', 'set env3.reset off']);
  assert.deepEqual(migrateLines(['set detect.floor -70']), ['set env1.floor -70', 'set env2.floor -70']);
  assert.deepEqual(migrateLines(['set env.mode shot', 'set a.mode 1']), ['set env.holdby time', 'set a.mode 1']);
  assert.deepEqual(migrateLines(['set env1.rise 8', 'set env1.risetime 10', 'set env2.source rise', 'set env1.source exp', 'set env3.source 1']),
    ['set env1.dlevel 8', 'set env2.source rise', 'set env1.source exp', 'set env3.source 1']);
  // Reading a file migrates it
  assert.deepEqual(parseCommands('# name: Old\nset detect.window 7\nset env1.level -20\n').lines,
    ['set env1.level -20', 'set env1.window 7']);
});

test('chain files: round trip, start-up choices, and refusing what is not one', () => {
  const graph = { nodes: [{ id: 'in', type: 'input', x: 1, y: 2 }, { id: 'out', type: 'output', x: 3, y: 4 }],
    wires: [{ from: 'in', to: 'out', port: 0 }], lfos: 2, envelopes: 1, pitch: 'mode=mono' };
  const text = writeChain({ name: 'mine', graph, startup: { preset: 'warm', trigger: 'tele' } });
  const back = parseChain(text);
  assert.equal(back.name, 'mine');
  assert.deepEqual(back.graph, graph);
  assert.deepEqual(back.startup, { preset: 'warm', trigger: 'tele' });
  assert.ok(!('startup' in JSON.parse(writeChain({ name: 'x', graph }))));
  assert.deepEqual(parseChain(writeChain({ name: 'x', graph })).startup, { preset: '', trigger: '' });
  assert.throws(() => parseChain('int main() {}', 'bad'), /not JSON/);
  assert.throws(() => parseChain('{"graph": {}}', 'bad'), /no graph/);
});

test('chain keys: moving a node or the start-up preset is no change; wiring and counts are', () => {
  const g = { nodes: [{ id: 'in', type: 'input', x: 0, y: 0 }, { id: 'a', type: 'effect', cls: 'Flinch', name: 'a', x: 5, y: 5 },
    { id: 'out', type: 'output', x: 0, y: 0 }], wires: [{ from: 'in', to: 'a', port: 0 }, { from: 'a', to: 'out', port: 0 }] };
  const k = chainKey(g);
  assert.equal(chainKey({ ...g, nodes: g.nodes.map((n) => ({ ...n, x: n.x + 100 })) }), k);
  assert.equal(chainKey({ ...g, wires: [...g.wires].reverse() }), k);
  assert.equal(chainKey({ ...g, lfos: 4, envelopes: 2 }), k);
  assert.notEqual(chainKey({ ...g, lfos: 3 }), k);
  assert.notEqual(chainKey({ ...g, pitch: 'mode=mono' }), k);
  assert.notEqual(chainKey({ ...g, nodes: g.nodes.map((n) => (n.id === 'a' ? { ...n, cls: 'Tremolo' } : n)) }), k);
});

test('start-up lines: the preset without triggers, then the trigger file', () => {
  const out = startupLines(['chain flinch', 'set a.b 1', 'set env1.level -3', 'set env1.attack 2'],
    ['set env1.level -20', 'set env1.floor -70', 'set flinch.duty 1']);
  assert.deepEqual(out, ['set a.b 1', 'set env1.attack 2', 'set env1.level -20', 'set env1.floor -70']);
});
