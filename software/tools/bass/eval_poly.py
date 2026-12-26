#!/usr/bin/env python3
"""Double stops for the polyphonic effects: pairs of real notes from the bass tracks, mixed with their plucks lined up,
and how well an effect makes a saw of each note.

    python software/tools/bass/eval_poly.py poly-saw bs-saw-ramp     # effects from render_all.py's EFFECTS

The pairs (out/poly/pairs.wav, .json) are made once: 160 of them, 0.7 s apart, each two clean notes (finger, pick or
muted, no slides, bends or dead notes) at least 400 ms long, at intervals bass players use (3rds to 10ths, octaves),
each scaled to the same peak. Per pair, in windows after the onset:

  both    the share of the window's energy that the two notes' harmonic series explain together (fit jointly)
  weaker  the quieter note's fundamental against the louder one's, dB (from the joint fit; octaves left out, their
          fundamentals being the same as a harmonic): 0 = both there, -20 = one gone. (%) = pairs within 12 dB
  saw     each note's harmonics 1-6 against a saw's (eval_sound.py's distance), averaged over the two
Windows start at 30 ms and are 50 ms or longer: shorter ones let two notes' series explain anything.
"""
import argparse
import json
import os
import random
import statistics
import sys

import numpy as np
from scipy.signal import resample_poly

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import OUT, read_wav, tracks, write_wav  # noqa: E402
import eval_sound  # noqa: E402
import render_all  # noqa: E402

POLY = os.path.join(OUT, 'poly')
RATE = 44100
GAP = 0.7
INTERVALS = (3, 4, 5, 7, 8, 9, 12, 15, 16)
WINDOWS = [(30, 80), (80, 150), (150, 300)]  # Long enough for two notes' series not to fit anything


def make_pairs(count=160, seed=1):
    os.makedirs(POLY, exist_ok=True)
    wav, js = os.path.join(POLY, 'pairs.wav'), os.path.join(POLY, 'pairs.json')
    if os.path.exists(wav) and os.path.exists(js):
        with open(js) as f:
            return wav, json.load(f)
    rng = random.Random(seed)
    clips = []
    for t in tracks():
        x, r = read_wav(t.wav)
        assert r == RATE
        for i, n in enumerate(t.notes):
            end = min(n.off, t.notes[i + 1].on if i + 1 < len(t.notes) else n.off)
            if n.expression != 'NO' or n.excitation not in ('FS', 'PK', 'MU') or end - n.on < 0.4:
                continue
            a = int(n.on * r) - int(0.005 * r)
            seg = x[a:a + int(0.6 * r)].copy()
            if len(seg) < int(0.6 * r):
                continue
            fade = np.ones(len(seg))
            k = int((end - n.on) * r)
            if k < len(seg):
                fade[k:] = np.exp(-np.arange(len(seg) - k) / (0.01 * r))
            seg *= fade
            clips.append((n.pitch, seg / (np.abs(seg).max() + 1e-9)))
    by_pitch = {}
    for p, s in clips:
        by_pitch.setdefault(p, []).append(s)
    out = np.zeros(int((count * GAP + 1) * RATE))
    pairs = []
    while len(pairs) < count:
        lo = rng.choice(list(by_pitch))
        iv = rng.choice(INTERVALS)
        if lo + iv not in by_pitch:
            continue
        a, b = rng.choice(by_pitch[lo]), rng.choice(by_pitch[lo + iv])
        on = 0.3 + len(pairs) * GAP
        s = int(on * RATE) - int(0.005 * RATE)
        out[s:s + len(a)] += 0.35 * a
        out[s:s + len(b)] += 0.35 * b
        pairs.append({'on': on, 'notes': [lo, lo + iv]})
    write_wav(wav, out, RATE)
    with open(js, 'w') as f:
        json.dump(pairs, f)
    return wav, pairs


def joint_fit(x, f0s, rate):
    """Least squares on both notes' harmonic series together: (explained share, [amplitudes 1..6 per note])"""
    n = len(x)
    x = x - x.mean()
    tot = float(np.dot(x, x)) + 1e-20
    t = np.arange(n) / rate
    cols, idx = [], []
    for k, f in enumerate(f0s):
        H = max(1, min(6, int(4500 / f)))
        ph = 2 * np.pi * f * np.outer(t, np.arange(1, H + 1))
        cols += [np.cos(ph), np.sin(ph)]
        idx.append(H)
    A = np.hstack(cols + [np.ones((n, 1))])
    coef, *_ = np.linalg.lstsq(A, x, rcond=1e-6)
    r = x - A @ coef
    share = max(0.0, 1 - float(np.dot(r, r)) / tot)
    amps, o = [], 0
    for H in idx:
        a = np.hypot(coef[o:o + H], coef[o + H:o + 2 * H])
        o += 2 * H
        v = np.zeros(6)
        v[:min(6, H)] = a[:6]
        amps.append(v)
    return share, amps


def score(path, pairs, shift=0):
    y, r = read_wav(path)
    y = resample_poly(y, 11025, r) if r != 11025 else y
    rate = 11025
    rows = []
    for p in pairs:
        f0s = [440 * 2 ** ((m + shift - 69) / 12) for m in p['notes']]
        wins = []
        for a, b in WINDOWS:
            seg = y[int((p['on'] + a / 1000) * rate):int((p['on'] + b / 1000) * rate)]
            share, amps = joint_fit(seg, f0s, rate)
            e = [float(v[0]) + 1e-9 for v in amps]
            wins.append({'both': share, 'weaker': max(-40.0, 20 * np.log10(min(e) / max(e))),
                         'saw': statistics.mean(eval_sound.saw_distance(v) for v in amps),
                         'octave': p['notes'][1] - p['notes'][0] == 12, 'iv': p['notes'][1] - p['notes'][0]})
        rows.append(wins)
    return summarise(rows), rows


def summarise(rows):
    out = []
    for k in range(len(WINDOWS)):
        ws = [w[k] for w in rows]
        no8 = [w for w in ws if not w['octave']]
        out.append({'both': statistics.mean(w['both'] for w in ws), 'saw': statistics.mean(w['saw'] for w in ws),
                    'weaker': statistics.mean(w['weaker'] for w in no8) if no8 else 0.0,
                    'present': sum(1 for w in no8 if w['weaker'] > -12) / max(1, len(no8))})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('names', nargs='*')
    ap.add_argument('--by-interval', action='store_true')
    args = ap.parse_args()
    wav, pairs = make_pairs()
    ref, _ = score(wav, pairs)
    print('%-22s %s' % ('(the pairs themselves)', ' | '.join('%d-%d: both %.2f weaker %+3.0fdB (%3.0f%%) saw %2.0f' % (
        a, b, w['both'], w['weaker'], 100 * w['present'], w['saw']) for (a, b), w in zip(WINDOWS, ref))))
    for name in args.names:
        spec = render_all.EFFECTS[name]
        exe = render_all.build(name, spec)
        d = os.path.join(POLY, name)
        os.makedirs(d, exist_ok=True)
        out = os.path.join(d, 'pairs.wav')
        render_all.render(exe, wav, out)
        s, rows = score(out, pairs, spec[5])
        if args.by_interval:
            for iv in sorted(set(w[0]['iv'] for w in rows)):
                sub = summarise([w for w in rows if w[0]['iv'] == iv])
                print('   %2d st %s' % (iv, ' | '.join('%d-%d: both %.2f weaker %+3.0fdB saw %2.0f' % (
                    a, b, w['both'], w['weaker'], w['saw']) for (a, b), w in zip(WINDOWS, sub))))
        print('%-22s %s' % (name, ' | '.join('%d-%d: both %.2f weaker %+3.0fdB (%3.0f%%) saw %2.0f' % (
            a, b, w['both'], w['weaker'], 100 * w['present'], w['saw']) for (a, b), w in zip(WINDOWS, s))), flush=True)


if __name__ == '__main__':
    main()
