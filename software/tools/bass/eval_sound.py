#!/usr/bin/env python3
"""Scores what an effect makes of the bass tracks: how soon it sounds, whether it's at the note's pitch (or the octave
it should be at), and how close to a saw it is.

    python software/tools/bass/eval_sound.py <rendered dir or wav> [--shift -12] [--only 001]

A rendered dir holds <track>.wav for the tracks (render_all.py writes them). Per note (dead notes, harmonics, slides
and bends left out), in windows after the annotated onset (0-15, 15-30, 30-50, 50-80, 80-150, 150-300 ms, cut at the
next note):

  pitch   share of the window's energy a harmonic series at the target pitch explains (least squares over harmonics
          up to 4.5 kHz, the target +-30 cents). 1 = all of it. A note an octave up still scores high here (its
          harmonics are the target's even ones): 'saw' catches that
  saw     how far the harmonics 1-8 are from a saw's 1/h, in dB (mean, both scaled to the same energy; floor -40 dB).
          0 = a saw, a square ~15, a sine ~25
  8va     share of windows that are really an octave above the target (a series at 2 x target explains 90% of
          what the target's does): an octave-down effect that leaves the note where it was. Counts against the score.
          Only checked in windows 1.5 target periods long or more (an octave below E1 has a 49 ms period)
  level   the window's level against the note's loudest window, dB: silence early on is latency
  delay   onset delay: when the output first reaches -10 dB of its peak in the note, less when the input does (ms)
"""
import argparse
import os
import statistics
import sys

import numpy as np
from scipy.signal import resample_poly

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import read_wav, tracks  # noqa: E402

WINDOWS = [(0, 15), (15, 30), (30, 50), (50, 80), (80, 150), (150, 300)]
RATE = 11025
SKIP = ('DN', 'HA', 'SL', 'BE')


def fit(x, f0, rate, cents=range(-30, 31, 10)):
    """Best harmonic fit near f0: (explained share, harmonic amplitudes 1..8)"""
    n = len(x)
    if n < 16 or not np.any(x):
        return 0.0, np.zeros(8)
    x = x - x.mean()
    tot = float(np.dot(x, x)) + 1e-20
    t = np.arange(n) / rate
    best = (-1.0, None)
    for c in cents:
        f = f0 * 2 ** (c / 1200)
        H = max(1, min(24, int(4500 / f)))
        ph = 2 * np.pi * f * np.outer(t, np.arange(1, H + 1))
        A = np.hstack([np.cos(ph), np.sin(ph), np.ones((n, 1))])
        coef, *_ = np.linalg.lstsq(A, x, rcond=1e-6)
        r = x - A @ coef
        share = 1 - float(np.dot(r, r)) / tot
        if share > best[0]:
            amps = np.hypot(coef[:H], coef[H:2 * H])
            best = (share, amps)
    share, amps = best
    a = np.zeros(8)
    a[:min(8, len(amps))] = amps[:8]
    return max(0.0, share), a


def saw_distance(a):
    """Harmonics 1..len(a) against a saw's, both scaled to the same energy, in dB (floor -40 dB)"""
    if a.max() <= 0:
        return 40.0
    s = 1.0 / np.arange(1, len(a) + 1)
    x = 20 * np.log10(np.maximum(a / np.linalg.norm(a), 1e-2))
    y = 20 * np.log10(s / np.linalg.norm(s))
    return float(np.mean(np.abs(x - y)))


def envelope(x, rate, ms=3):
    k = max(1, int(rate * ms / 1000))
    return np.sqrt(np.convolve(x * x, np.ones(k) / k, mode='same'))


def onset_time(env, rate, start, stop):
    seg = env[start:stop]
    if len(seg) == 0 or seg.max() <= 1e-6:
        return None
    return int(np.argmax(seg >= 10 ** (-10 / 20) * seg.max())) / rate


def score_track(track, out_wav, shift):
    y, r = read_wav(out_wav)
    x, rx = read_wav(track.wav)
    y = resample_poly(y, RATE, r) if r != RATE else y
    x = resample_poly(x, RATE, rx) if rx != RATE else x
    ey, ex = envelope(y, RATE), envelope(x, RATE)
    notes = track.notes
    rows = []
    for i, n in enumerate(notes):
        if n.expression in SKIP:
            continue
        end = min(n.off, notes[i + 1].on if i + 1 < len(notes) else n.off)
        f0 = 440 * 2 ** ((n.pitch + shift - 69) / 12)
        wins = []
        for a, b in WINDOWS:
            t0, t1 = n.on + a / 1000, min(n.on + b / 1000, end)
            if t1 - t0 < 0.005:
                wins.append(None)
                continue
            seg = y[int(t0 * RATE):int(t1 * RATE)]
            share, amps = fit(seg, f0, RATE)
            # An octave up can only be told from the note in a window holding 1.5 of the note's periods
            up = fit(seg, 2 * f0, RATE, (-20, 0, 20))[0] if t1 - t0 >= 1.5 / f0 else 0.0
            wins.append({'pitch': share, 'saw': saw_distance(amps), 'rms': float(np.sqrt(np.mean(seg ** 2)) + 1e-9),
                         'up': share > 0.3 and up >= 0.9 * share})
        peak = max((w['rms'] for w in wins if w), default=1e-9)
        for w in wins:
            if w:
                w['level'] = 20 * np.log10(w['rms'] / peak)
        s0, s1 = int(n.on * RATE) - int(0.01 * RATE), int(min(n.on + 0.3, end) * RATE)
        s0 = max(0, s0)
        to, ti = onset_time(ey, RATE, s0, s1), onset_time(ex, RATE, s0, s1)
        delay = None if to is None or ti is None else 1000 * (to - ti)
        rows.append({'note': n, 'wins': wins, 'delay': delay})
    return rows


def summarise(rows):
    out = {'windows': []}
    for k in range(len(WINDOWS)):
        ws = [r['wins'][k] for r in rows if r['wins'][k]]
        if not ws:
            out['windows'].append(None)
            continue
        out['windows'].append({
            'pitch': statistics.mean(w['pitch'] for w in ws),
            'saw': statistics.mean(w['saw'] for w in ws),
            'level': statistics.median(w['level'] for w in ws),
            'up': sum(1 for w in ws if w['up']) / len(ws),
            'n': len(ws),
        })
    d = sorted(r['delay'] for r in rows if r['delay'] is not None)
    out['delay_med'] = d[len(d) // 2] if d else float('nan')
    out['delay_p90'] = d[int(0.9 * (len(d) - 1))] if d else float('nan')
    # One number to compare by: pitch share x (1 - saw distance / 30), weighted towards the start, level-gated
    tot, wt = 0.0, 0.0
    for k, w in enumerate(out['windows']):
        if not w:
            continue
        weight = (3, 3, 2, 2, 1, 1)[k]
        audible = min(1.0, 10 ** (w['level'] / 20) / 10 ** (-10 / 20))
        tot += weight * audible * w['pitch'] * (1 - w['up']) * max(0.0, 1 - w['saw'] / 30)
        wt += weight
    out['score'] = tot / wt if wt else 0.0
    return out


def table(name, s):
    head = '%-26s score %.2f  delay med %4.0f p90 %4.0f ms |' % (name, s['score'], s['delay_med'], s['delay_p90'])
    cells = []
    for (a, b), w in zip(WINDOWS, s['windows']):
        cells.append('%d-%d: %s' % (a, b, '-' if not w else 'p%.2f s%2.0f %+3.0fdB%s' % (
            w['pitch'], w['saw'], w['level'], ' 8va%2.0f%%' % (100 * w['up']) if w['up'] >= 0.05 else '')))
    return head + ' ' + ' | '.join(cells)


def _score(args):
    return score_track(*args)


def evaluate(path, shift=0, only=''):
    import concurrent.futures as cf
    jobs = []
    for t in tracks(only):
        wav = path if path.endswith('.wav') else os.path.join(path, t.name + '.wav')
        if os.path.exists(wav):
            jobs.append((t, wav, shift))
    with cf.ProcessPoolExecutor(min(8, os.cpu_count() or 1)) as ex:
        rows = [r for rs in ex.map(_score, jobs) for r in rs]
    return summarise(rows), rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('path')
    ap.add_argument('--shift', type=int, default=0, help='semitones the output should be from the note played')
    ap.add_argument('--only', default='')
    ap.add_argument('--name', default='')
    args = ap.parse_args()
    s, _ = evaluate(args.path, args.shift, args.only)
    print(table(args.name or os.path.basename(args.path.rstrip('/\\')), s))


if __name__ == '__main__':
    main()
