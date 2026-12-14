// Note names, chord naming and frame lookup (js/pitch.js), with the same tonal build the page loads
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { runInThisContext } from 'node:vm';
import { noteName, noteHz, chordName, frameAt } from '../../js/pitch.js';
import { shape } from '../../js/envelope.js';

runInThisContext(readFileSync(new URL('../../vendor/tonal/tonal.min.js', import.meta.url), 'utf8'));
assert.ok(globalThis.Tonal?.Chord, 'tonal loaded');

test('note names and frequencies', () => {
  assert.equal(noteName(60), 'C4');
  assert.equal(noteName(69.4), 'A4');
  assert.equal(noteName(40), 'E2');
  assert.equal(noteHz(69), 440);
  assert.ok(Math.abs(noteHz(81) - 880) < 1e-9);
});

test('chords: triads, inversions, power chords and intervals', () => {
  assert.equal(chordName([]).name, '');
  assert.equal(chordName([[60], [64], [67]]).name, 'C');
  assert.equal(chordName([[57], [60], [64]]).name, 'Am');
  assert.equal(chordName([[64], [67], [72]]).name, 'C/E');
  assert.equal(chordName([[40], [47], [52]]).name, 'E5');
  assert.match(chordName([[60], [64]]).detail, /major 3rd apart/);
  assert.equal(chordName([[62], [74]]).name, 'D');
});

test('chords: a weak stray note is left out', () => {
  const c = chordName([[60, 1], [64, 1], [67, 1], [66, 0.1]]);
  assert.equal(c.name, 'C');
  assert.match(c.detail, /leaving out F#4/);
});

test('frameAt: the last frame at or before the time', () => {
  const frames = [[0.0, 'a'], [0.5, 'b'], [1.0, 'c']];
  assert.equal(frameAt([], 1), null);
  assert.equal(frameAt(frames, -0.1), null);
  assert.equal(frameAt(frames, 0)[1], 'a');
  assert.equal(frameAt(frames, 0.7)[1], 'b');
  assert.equal(frameAt(frames, 5)[1], 'c');
});

test('envelope curves start at 0, end at 1, and bend the right way', () => {
  for (const c of [0, 1, 2, 3]) {
    assert.equal(shape(c, 0), 0);
    assert.equal(shape(c, 1), 1);
    let last = 0;
    for (let t = 0.05; t < 1; t += 0.05) { const v = shape(c, t); assert.ok(v >= last); last = v; }
  }
  assert.equal(shape(0, 0.3), 0.3);
  assert.ok(shape(1, 0.3) > 0.3);   // fast: rises early
  assert.ok(shape(2, 0.3) < 0.3);   // slow: rises late
  assert.equal(shape(3, 0.5), 0.5); // s-curve: through the middle
});
