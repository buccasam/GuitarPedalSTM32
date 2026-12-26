#!/usr/bin/env python3
"""Scores the pedal's pitch detector (pedal/lib/pitch) on bass: the IDMT-SMT-BASS single tracks.

    python software/tools/bass/eval_pitch.py                          # the standard bass configurations
    python software/tools/bass/eval_pitch.py -c "fast:mode=mono algo=peak low=28 high=70 hop=2 steady=1"

Per note (dead notes and harmonics left out): latency = from the annotated onset until the held note is first the
right semitone, as the pedal would see it (frame time + the detector's delay). Then, over the note's frames from
the onset to its end: right, octave error, other wrong note, nothing. 'Wrong first' = notes where something wrong
(not the last note still
held), held 5 ms or more, came before the right note: what a synth following the detector would play as a glitch.
"""
import argparse
import hashlib
import json
import os
import statistics
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import OUT, RENDER_DIR, scored, tracks  # noqa: E402

CHAIN = 'rectifier'  # Any chain: only the input is analysed
BASS = 'low=28 high=70'
CONFIGS = {
    'yin': 'mode=mono algo=yin ' + BASS,
    'acf': 'mode=mono algo=acf ' + BASS,
    'peak-lowest': 'mode=mono algo=peak pick=lowest steady=2 hop=5 ' + BASS,
    'fast(preset)': 'mode=mono algo=peak pick=strongest steady=1 hop=2 skew=0.85 ' + BASS,
    'fast-lowest': 'mode=mono algo=peak pick=lowest steady=1 hop=2 skew=0.85 ' + BASS,
    'poly': 'mode=poly ' + BASS,
}


def render_binary():
    exe = os.path.join(RENDER_DIR, 'build', 'render-' + CHAIN + ('.exe' if os.name == 'nt' else ''))
    subprocess.run(['make', '-s', '-C', RENDER_DIR, 'CHAIN=' + CHAIN], check=True)
    return exe


def detect(exe, wav, settings):
    cache = os.path.join(OUT, 'pitchcache')
    os.makedirs(cache, exist_ok=True)
    key = hashlib.sha1(('%s|%s|%s' % (os.path.getmtime(exe), wav, settings)).encode()).hexdigest()[:16]
    out = os.path.join(cache, key + '.json')
    if not os.path.exists(out):
        r = subprocess.run([exe, '--pitch', settings, '--pitch-out', out, wav, os.path.join(cache, 'discard.wav')],
                           capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit('render failed on %s: %s' % (wav, r.stderr or r.stdout))
    with open(out) as f:
        return json.load(f)


def score(data, notes):
    delay = data['delay']
    frames = [(t + delay, held[main][0] if held and main >= 0 else None) for t, _l, main, _raw, held in data['frames']]
    res = []
    fi = 0
    prev = None
    for n in notes:
        lat, wrong_first, c = None, False, {'right': 0, 'octave': 0, 'wrong': 0, 'none': 0}
        cents = []
        run_note, run_start = None, None  # A wrong note held since run_start (a glitch if it lasts 5 ms)
        while fi < len(frames) and frames[fi][0] < n.on:
            fi += 1
        j = fi
        while j < len(frames) and frames[j][0] < n.off:
            avail, m = frames[j]
            j += 1
            if m is None:
                c['none'] += 1
                run_note = None
                continue
            r = round(m)
            if r == n.pitch:
                c['right'] += 1
                cents.append(100 * (m - n.pitch))
                if lat is None:
                    lat = avail - n.on
                run_note = None
                continue
            c['octave' if (r - n.pitch) % 12 == 0 else 'wrong'] += 1
            if lat is None and (prev is None or r != prev):  # The last note still held is late, not a glitch
                if r != run_note:
                    run_note, run_start = r, avail
                elif avail - run_start >= 0.005:
                    wrong_first = True
            else:
                run_note = None
        prev = n.pitch
        res.append({'lat': lat, 'wrong_first': wrong_first, 'counts': c, 'cents': cents, 'note': n})
    return res


def summary(rows):
    tot = {'right': 0, 'octave': 0, 'wrong': 0, 'none': 0}
    for r in rows:
        for k in tot:
            tot[k] += r['counts'][k]
    n = max(1, sum(tot.values()))
    lats = [r['lat'] for r in rows if r['lat'] is not None]
    found = len(lats) / max(1, len(rows))
    q = lambda p: 1000 * sorted(lats)[int(p * (len(lats) - 1))] if lats else float('nan')
    by = lambda ms: sum(1 for r in rows if r['lat'] is not None and r['lat'] <= ms / 1000) / max(1, len(rows))
    cents = [abs(c) for r in rows for c in r['cents']]
    return {
        'right': tot['right'] / n, 'octave': tot['octave'] / n, 'wrong': tot['wrong'] / n, 'none': tot['none'] / n,
        'found': found, 'lat_med': q(0.5), 'lat_p90': q(0.9),
        'by30': by(30), 'by50': by(50), 'by80': by(80),
        'wrong_first': sum(1 for r in rows if r['wrong_first']) / max(1, len(rows)),
        'cents_med': statistics.median(cents) if cents else float('nan'),
    }


def fmt(name, s, ops=None):
    return ('%-18s right %3.0f%% oct %2.0f%% wrong %2.0f%% none %2.0f%% | found %3.0f%%  by 30/50/80 ms %3.0f/%3.0f/%3.0f%%  '
            'latency med %3.0f p90 %3.0f ms | wrong first %2.0f%% | %4.1f cents%s') % (
        name, 100 * s['right'], 100 * s['octave'], 100 * s['wrong'], 100 * s['none'], 100 * s['found'],
        100 * s['by30'], 100 * s['by50'], 100 * s['by80'], s['lat_med'], s['lat_p90'], 100 * s['wrong_first'],
        s['cents_med'], '' if ops is None else '  ~%.0f M ops/s' % (ops / 1e6))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-c', '--config', action='append', default=[], help='name:settings (repeatable)')
    ap.add_argument('--only', default='')
    ap.add_argument('--by-string', action='store_true', help='also split the scores by pitch range')
    ap.add_argument('--json', default='')
    args = ap.parse_args()
    configs = dict(c.split(':', 1) for c in args.config) if args.config else CONFIGS
    exe = render_binary()
    ts = tracks(args.only)
    results = {}
    for name, settings in configs.items():
        rows, ops = [], 0
        for t in ts:
            d = detect(exe, t.wav, settings)
            ops = d['ops']
            rows += score(d, scored(t.notes))
        s = summary(rows)
        results[name] = dict(s, settings=settings, ops=ops)
        print(fmt(name, s, ops))
        if args.by_string:
            for lo, hi, label in ((28, 35, 'E1-B1'), (36, 42, 'C2-F#2'), (43, 49, 'G2-C#3'), (50, 80, 'D3+')):
                sub = [r for r in rows if lo <= r['note'].pitch <= hi]
                if sub:
                    print('   ' + fmt(label + ' (%d)' % len(sub), summary(sub)))
    if args.json:
        with open(args.json, 'w') as f:
            json.dump(results, f, indent=1)


if __name__ == '__main__':
    main()
