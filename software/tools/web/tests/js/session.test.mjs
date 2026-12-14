// The session: mode, hardware, steps, gating and unsaved work (js/session.js)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Session } from '../../js/session.js';

function ready(mode = 'samples', opts) {
  const s = new Session(opts);
  s.setMode(mode);
  s.setHardware('v3');
  return s;
}

test('nothing works before a mode and hardware are chosen', () => {
  const s = new Session();
  assert.equal(s.ready, false);
  assert.match(s.blocked('chain'), /mode and the hardware/);
  s.setMode('samples');
  assert.match(s.blocked('chain'), /hardware/);
  s.setHardware('v4');
  assert.equal(s.blocked('chain'), null);
  assert.throws(() => s.setHardware('v9'));
});

test('the virtual pedal is refused on the hosted site', () => {
  assert.match(new Session({ hosted: true }).modeProblem('virtual'), /serve.py/);
  assert.throws(() => new Session({ hosted: true }).setMode('virtual'));
  assert.equal(new Session().modeProblem('virtual'), null);
});

test('the preset step waits for a chain; Build + flash for Live mode and a pedal', () => {
  const s = ready('samples');
  assert.match(s.blocked('preset'), /chain first/);
  assert.match(s.blocked('build'), /chain first/);
  s.openChain({ name: 'flinch', builtin: true, key: 'k1' });
  assert.equal(s.blocked('preset'), null);
  assert.match(s.blocked('flash'), /Live pedal mode/);
  s.setMode('live');
  assert.equal(s.blocked('flash'), null);  // No pedal connected: flashed by the ST-LINK, or downloaded
  assert.match(s.blocked('save-folder'), /folder/);
});

test('Samples mode: needs build until this graph is built', () => {
  const s = ready('samples');
  s.openChain({ name: 'mine', key: 'k1' });
  assert.equal(s.chainState, 'needs-build');
  s.chainBuilt();
  assert.equal(s.chainState, 'built');
  s.editChain('k2');
  assert.equal(s.chainState, 'needs-build');
  assert.equal(s.chainDirty, true);
  s.editChain('k1');  // Undone back to what was built and saved
  assert.equal(s.chainState, 'built');
  assert.equal(s.chainDirty, false);
  s.editChain('k1', true);  // A module moved: saved, not rebuilt
  assert.equal(s.chainState, 'built');
  assert.equal(s.chainDirty, true);
  s.chainSaved('mine');
  assert.equal(s.chainDirty, false);
});

test('changing a setting with no preset open starts a new one, unsaved', () => {
  const s = ready();
  s.openChain({ name: 'mine', key: 'k' });
  s.editPreset();
  assert.deepEqual(s.preset, { name: '', builtin: false, madeFor: 'mine', dirty: true });
  assert.deepEqual(s.unsaved(), [{ kind: 'preset', name: 'the new preset' }]);
  assert.equal(s.presetWarning, null);
  s.editTrigger();
  assert.equal(s.unsaved()[1].name, 'the new triggers');
  s.closePreset();
  assert.equal(s.preset, null);
});

test('Live mode: the pedal\'s chain, what was flashed, and what the preset step works on', () => {
  const s = ready('live');
  s.openChain({ name: 'mine', key: 'k1' });
  assert.equal(s.chainState, 'needs-flash');
  s.pedalConnected('flinch');
  assert.equal(s.chainState, 'needs-flash');
  assert.equal(s.playingChain, 'flinch');  // Not 'mine': the pedal doesn't have its parameters
  s.chainFlashed();
  assert.equal(s.chainState, 'on-pedal');
  assert.equal(s.playingChain, 'mine');
  s.editChain('k2');
  assert.equal(s.chainState, 'needs-flash');
  // Connecting to a pedal already running the chain as opened
  const t = ready('live');
  t.openChain({ name: 'flinch', builtin: true, key: 'f' });
  t.pedalConnected('flinch');
  assert.equal(t.chainState, 'on-pedal');
});

test('unsaved work, and what each switch would lose', () => {
  const s = ready();
  s.openChain({ name: 'mine', key: 'k1' });
  s.openPreset({ name: 'warm', madeFor: 'mine' });
  s.openTrigger({ name: 'tele' });
  assert.deepEqual(s.unsaved(), []);
  s.editChain('k2');
  s.editPreset();
  s.editTrigger();
  assert.deepEqual(s.unsaved().map((u) => u.kind), ['chain', 'preset', 'trigger']);
  assert.deepEqual(s.wouldLose('preset').map((u) => u.kind), ['preset']);
  assert.deepEqual(s.wouldLose('chain').map((u) => u.kind), ['chain', 'preset']);
  assert.deepEqual(s.wouldLose('trigger').map((u) => u.kind), ['trigger']);
  assert.equal(s.wouldLose('leave').length, 3);
  s.presetSaved('warm2');
  s.triggerSaved('tele');
  s.chainSaved('mine');
  assert.deepEqual(s.unsaved(), []);
  assert.equal(s.preset.madeFor, 'mine');
});

test('a preset on another chain warns until saved for this one', () => {
  const s = ready();
  s.openChain({ name: 'mine', key: 'k' });
  s.openPreset({ name: 'warm', madeFor: 'flinch' });
  assert.match(s.presetWarning, /warm was made for flinch/);
  s.presetSaved('warm');
  assert.equal(s.presetWarning, null);
});

test('Live mode: live changes the pedal won\'t start with', () => {
  const s = ready('live');
  s.openChain({ name: 'mine', key: 'k', startup: { preset: 'warm', trigger: 'tele' } });
  s.openPreset({ name: 'warm', madeFor: 'mine' });
  s.openTrigger({ name: 'tele' });
  assert.deepEqual(s.lostAtPowerOff(), []);  // Not connected: nothing at stake
  s.pedalConnected('mine');
  assert.deepEqual(s.lostAtPowerOff(), []);
  s.editPreset();
  s.openTrigger({ name: 'other' });
  const lost = s.lostAtPowerOff();
  assert.equal(lost.length, 2);
  assert.match(lost[0], /warm as changed/);
  assert.match(lost[1], /not other/);
});

test('kept between visits', () => {
  const s = ready('live');
  s.folderName = 'My pedals';
  s.openChain({ name: 'mine', key: 'k' });
  s.chainFlashed();
  s.openPreset({ name: 'warm' });
  const again = new Session();
  again.restore(JSON.parse(JSON.stringify(s)));
  assert.equal(again.mode, 'live');
  assert.equal(again.hardware, 'v3');
  assert.equal(again.folderName, 'My pedals');
  assert.equal(again.last.chainName, 'mine');
  assert.equal(again.last.presetName, 'warm');
  assert.equal(again.flashed.get('mine'), 'k');
  // A hosted visit doesn't restore the virtual pedal
  const v = ready('virtual');
  const h = new Session({ hosted: true });
  h.restore(JSON.parse(JSON.stringify(v)));
  assert.equal(h.mode, null);
  new Session().restore('junk');
});

test('listeners hear every change', () => {
  const s = new Session();
  let n = 0;
  const off = s.onChange(() => n++);
  s.setMode('samples');
  s.setHardware('v3');
  off();
  s.setMode('live');
  assert.equal(n, 2);
});

test('undoing preset changes: back to the preset, or to no preset', () => {
  const s = ready();
  s.openChain({ name: 'mine', key: 'k' });
  s.openPreset({ name: 'warm', madeFor: 'mine' });
  s.editPreset();
  s.presetReverted();
  assert.deepEqual(s.unsaved(), []);
  assert.equal(s.preset.name, 'warm');
  s.closePreset();
  s.editPreset();
  s.presetReverted();
  assert.equal(s.preset, null);
});

test('moving a block is no change: the key is the same', () => {
  const s = ready();
  s.openChain({ name: 'mine', key: 'k' });
  s.editChain('k');
  assert.equal(s.chainDirty, false);
});
