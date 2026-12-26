#!/usr/bin/env python3
"""Scores BassTracker (pedal/lib/pitch/BassTracker.h) on the bass tracks, the same way eval_pitch.py scores the
pedal's block detector, so the two compare directly.

    python software/tools/bass/eval_track.py                              # a few settings
    python software/tools/bass/eval_track.py -c "half:span=0.5" -c "whole:span=1" --by-string
"""
import argparse
import concurrent.futures as cf
import hashlib
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import HERE, OUT, SOFTWARE, scored, tracks  # noqa: E402
from eval_pitch import fmt, score, summary  # noqa: E402

CONFIGS = {
    'no plucks': 'onset=0',
    'plucks': '',
    'plucks, steady 4': 'steady=4',
}

SOURCES = [os.path.join(HERE, 'track.cpp'), os.path.join(SOFTWARE, 'tools', 'render', 'Wav.cpp'),
           os.path.join(SOFTWARE, 'pedal', 'lib', 'dsp', 'Biquad.cpp')]
HEADERS = [os.path.join(SOFTWARE, 'pedal', 'lib', 'pitch', 'BassTracker.h')]


def build():
    exe = os.path.join(OUT, 'track.exe' if os.name == 'nt' else 'track')
    newest = max(os.path.getmtime(p) for p in SOURCES + HEADERS)
    if not os.path.exists(exe) or os.path.getmtime(exe) < newest:
        os.makedirs(OUT, exist_ok=True)
        subprocess.run(['g++', '-std=gnu++20', '-O2', '-I' + os.path.join(SOFTWARE, 'pedal'), *SOURCES, '-o', exe],
                       check=True)
    return exe


def run(exe, wav, settings, raw=False):
    cache = os.path.join(OUT, 'trackcache')
    os.makedirs(cache, exist_ok=True)
    key = hashlib.sha1(('%s|%s|%s' % (os.path.getmtime(exe), wav, settings)).encode()).hexdigest()[:16]
    out = os.path.join(cache, key + '.txt')
    if not os.path.exists(out):
        subprocess.run([exe, wav, out, *settings.split()], check=True)
    frames, onsets = [], []
    with open(out) as f:
        for line in f:
            t, held, r, c, on = map(float, line.split())
            m = r if raw else held
            frames.append([t, 0, 0 if m >= 0 else -1, [], [[m, c]] if m >= 0 else []])
            if on:
                onsets.append(t)
    return {'delay': 0.0, 'frames': frames, 'onsets': onsets}


def evaluate(settings, only='', by_string=False, name='', raw=False):
    exe = build()
    ts = tracks(only)
    with cf.ThreadPoolExecutor(8) as ex:
        datas = list(ex.map(lambda t: run(exe, t.wav, settings, raw), ts))
    rows = []
    for t, d in zip(ts, datas):
        rows += score(d, scored(t.notes))
    s = summary(rows)
    print(fmt(name, s), flush=True)
    if by_string:
        for lo, hi, label in ((28, 35, 'E1-B1'), (36, 42, 'C2-F#2'), (43, 49, 'G2-C#3'), (50, 80, 'D3+')):
            sub = [r for r in rows if lo <= r['note'].pitch <= hi]
            if sub:
                print('   ' + fmt(label + ' (%d)' % len(sub), summary(sub)))
    return s, rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-c', '--config', action='append', default=[], help='name:settings (repeatable)')
    ap.add_argument('--set', default='', help='added to every configuration')
    ap.add_argument('--only', default='')
    ap.add_argument('--by-string', action='store_true')
    ap.add_argument('--raw', action='store_true', help='score the raw readings, before the held filter')
    args = ap.parse_args()
    configs = dict(c.split(':', 1) for c in args.config) if args.config else CONFIGS
    for name, settings in configs.items():
        evaluate((settings + ' ' + args.set).strip(), args.only, args.by_string, name, args.raw)


if __name__ == '__main__':
    main()
