// The page's model of the pedal (js/state.js), fed real `list` and `dump` output from the render tool
// (tests/fixtures/<chain>.txt: render-<chain> --cmd list --cmd dump)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { PedalState, toPos, fromPos, fmt, display, routeCommand, controlPos, controlFor } from '../../js/state.js';

function load(chain) {
  const lines = readFileSync(new URL(`../fixtures/${chain}.txt`, import.meta.url), 'utf8').split('\n');
  const split = lines.findIndex((l) => l.startsWith('bpm '));  // dump starts with chain, then bpm
  const s = new PedalState();
  s.loadList(lines.slice(0, split - 1));
  s.loadDump(lines.slice(split - 1));
  return { s, dump: lines.slice(split - 1).filter(Boolean) };
}

test('list: the chain, its counts and its parameters', () => {
  const { s } = load('flinch');
  assert.equal(s.chain, 'flinch');
  assert.equal(s.envelope, 'default');
  assert.equal(s.lfoCount, 4);
  assert.equal(s.envCount, 2);
  const div = s.byId.get('flinch.div');
  assert.deepEqual(div.labels, ['1/4', '1/8', '1/8T', '1/16', '1/16T', '1/32']);
  assert.equal(s.byId.get('flinch.edge').curve, 'log');
  assert.ok(s.hasSource('lfoD') && !s.hasSource('lfoE') && s.hasSource('env2') && !s.hasSource('env3'));
});

test('LEDs with no pedal: effects on, the beat, or their own value', () => {
  const { s } = load('flinch');
  s.apply('unroute all');
  s.apply('route engaged led.1 range 0 1');
  s.apply('route beat led.2 range 0 1');
  s.apply('bpm 120');
  s.taps = [1000];
  assert.equal(s.ledOn(1), true);
  s.apply('set chain.on 0');
  assert.equal(s.ledOn(1), false);
  assert.deepEqual([1010, 1090, 1110, 1490, 1510].map((t) => s.ledOn(2, t)), [true, true, false, false, true]);
  s.apply('unroute all');
  assert.equal(s.ledOn(2, 1010), false);
  s.apply('set led.2 1');
  assert.equal(s.ledOn(2), true);
});

test('dump: values and routes, and the model dumps them back', () => {
  const { s, dump } = load('flinch');
  assert.equal(s.byId.get('flinch.duty').value, 100);
  assert.equal(s.routes.length, 8);
  const knob1 = s.routes.find((r) => r.src === 'knob1');
  assert.deepEqual([knob1.dest, knob1.mode, knob1.lo, knob1.hi], ['flinch.duty', 'abs', 10, 200]);
  const back = s.dump();
  for (const line of ['bpm 120', 'set flinch.duty 100', 'route knob1 flinch.duty 1 abs', 'exprange 0 1'])
    assert.ok(back.includes(line), line);
  // Every set line the firmware printed comes back unchanged
  for (const line of dump.filter((l) => l.startsWith('set '))) assert.ok(back.includes(line), line);
});

test('a dump replayed on a fresh model gives the same dump', () => {
  const { s } = load('playground');
  const again = new PedalState();
  again.params = s.params.map((p) => ({ ...p, value: p.def }));
  again.byId = new Map(again.params.map((p) => [p.id, p]));
  again.lfoCount = s.lfoCount;
  again.envCount = s.envCount;
  again.chain = s.chain;
  again.loadDump(s.dump());
  assert.deepEqual(again.dump(), s.dump());
});

test('apply: set, labels, clamping and errors', () => {
  const { s } = load('flinch');
  assert.equal(s.apply('set flinch.div 1/16'), null);
  assert.equal(s.byId.get('flinch.div').value, 3);
  assert.equal(s.apply('set flinch.duty 999'), null);
  assert.equal(s.byId.get('flinch.duty').value, 200);
  assert.equal(s.apply('flinch.duty 50'), null);  // "set" can be left out
  assert.equal(s.byId.get('flinch.duty').value, 50);
  assert.match(s.apply('set nope.x 1'), /unknown parameter/);
  assert.match(s.apply('set flinch.duty abc'), /bad value/);
  assert.match(s.apply('chain other'), /preset is for chain 'other'/);
  assert.equal(s.apply('# a comment'), null);
});

test('routes: ranges, one sweep per parameter, and sources the chain lacks', () => {
  const { s } = load('flinch');
  assert.equal(s.apply('route lfoA flinch.edge range 1 6'), null);
  const r = s.routes.at(-1);
  assert.deepEqual([r.mode, r.lo, r.hi], ['range', 1, 6]);
  assert.match(s.apply('route lfoB flinch.edge range 2 3'), /already swept/);
  assert.match(s.apply('route lfoE flinch.duty range 10 20'), /no lfoE/);
  assert.match(s.apply('route nope flinch.duty'), /unknown source/);
  const n = s.routes.length - 1;
  assert.equal(s.apply(`range ${n} 2 4`), null);
  assert.deepEqual([s.routes[n].lo, s.routes[n].hi], [2, 4]);
  assert.equal(s.apply('unroute all'), null);
  assert.equal(s.routes.length, 0);
});

test('routeCommand: the short form for a whole-range control, ends otherwise', () => {
  const { s } = load('flinch');
  const p = s.byId.get('flinch.duty');
  assert.equal(routeCommand({ src: 'knob1', dest: p.id, mode: 'abs', amount: 1, lo: 10, hi: 200 }, p),
    'route knob1 flinch.duty 1 abs');
  assert.equal(routeCommand({ src: 'knob1', dest: p.id, mode: 'abs', amount: 1, lo: 50, hi: 150 }, p),
    'route knob1 flinch.duty abs 50 150');
  assert.equal(routeCommand({ src: 'lfoA', dest: p.id, mode: 'range', amount: 1, lo: 10, hi: 200 }, p),
    'route lfoA flinch.duty range 10 200');
});

test('offline switches: a footswitch held sets its abs routes, toggles flip triggers', () => {
  const { s } = load('flinch');
  const done = s.switchSource('fs1', 1);
  assert.ok(done.includes('set flinch.hold 1'));
  assert.equal(s.byId.get('flinch.hold').value, 1);
  s.switchSource('fs1', 0);
  assert.equal(s.byId.get('flinch.hold').value, 0);
  for (const t of Object.values(s.press ?? {})) clearTimeout(t.timer);
});

test('curves: positions and values, both ways', () => {
  const lin = { min: 10, max: 200, curve: 'lin' };
  const log = { min: 0.5, max: 10, curve: 'log' };
  const step = { min: 0, max: 5, curve: 'step' };
  assert.equal(toPos(lin, 105), 0.5);
  assert.equal(fromPos(lin, 0.5), 105);
  assert.ok(Math.abs(fromPos(log, toPos(log, 3)) - 3) < 1e-9);
  assert.ok(Math.abs(fromPos(log, 0.5) - Math.sqrt(5)) < 1e-9);
  assert.equal(fromPos(step, 0.55), 3);
  assert.equal(toPos(lin, 1000), 1);
  const r = { lo: 50, hi: 150 };
  assert.ok(Math.abs(controlFor(lin, r, controlPos(lin, r, 0.25)) - 0.25) < 1e-9);
});

test('fmt and display: as the firmware prints values', () => {
  assert.equal(fmt(3), '3');
  assert.equal(fmt(0.12345), '0.123');
  assert.equal(fmt(12.3456), '12.35');
  assert.equal(fmt(1234.5), '1235');
  assert.equal(display({ labels: ['off', 'on'], min: 0 }, 1), 'on');
  assert.equal(display({ unit: 'ms' }, 3), '3 ms');
});

test('sweeps with driven ends: routes to them, where they are now, and back out again', () => {
  const { s } = load('flinch');
  s.apply('unroute all');
  const near = (a, b) => assert.ok(Math.abs(a - b) < 1e-6, `${a} is not ${b}`);
  const p = s.byId.get('flinch.duty');  // 10..200, linear
  assert.equal(s.apply('route env1 flinch.duty range 50 100'), null);
  assert.equal(s.apply('route knob5 flinch.duty.lo range 10 48'), null);
  assert.match(s.apply('route knob6 flinch.duty.lo range 10 48'), /already swept/);
  assert.match(s.apply('route knob6 flinch.duty.hi abs 10 48'), /range/);
  assert.equal(s.routesTo('flinch.duty').length, 1);
  s.sources.knob5 = 0.5;
  near(s.valueNow('flinch.duty'), 29);
  s.sources.env1 = 1;
  near(s.valueNow('flinch.duty'), 100);
  assert.ok(s.dump().includes('route knob5 flinch.duty.lo range 10 48'));
  assert.deepEqual(s.controlLines(), ['source knob5 0.5']);

  s.apply('unroute 1');
  assert.equal(s.apply('route 1 lfoA flinch.duty.center range 48 162'), null);  // Either spelling
  assert.equal(s.apply('route knob6 flinch.duty.width range 0 0.2'), null);
  s.sources.lfoA = 0;  // Halfway
  s.sources.knob6 = 1;
  const [lo, hi] = s.endsNow(s.routes[0]);
  near(fromPos(p, (lo + hi) / 2), 105);
  near(hi - lo, 0.2);
  assert.equal(s.apply('range 2 0.1 0.4'), null);
  assert.ok(s.dump().includes('route knob6 flinch.duty.width range 0.1 0.4'));
  assert.ok(s.dump().includes('route lfoA flinch.duty.centre range 48 162'));
});

test('one knob on two parameters', () => {
  const { s } = load('flinch');
  s.apply('unroute all');
  s.apply('route knob4 flinch.duty abs 10 100');
  s.apply('route knob4 flinch.edge abs 6 1');
  assert.deepEqual(s.absRoutes('knob4').map((r) => r.dest), ['flinch.duty', 'flinch.edge']);
});
