#!/usr/bin/env python3
"""Scores the pitch detector (pedal/lib/pitch) on labelled recordings.

    python3 software/tools/pitch/eval.py                       # the standard configurations, a summary table
    python3 software/tools/pitch/eval.py -c "yin:mode=mono algo=yin" -c "poly:mode=poly" --detail
    python3 software/tools/pitch/eval.py --set "steady=3"      # add settings to every configuration

Runs the render tool's --pitch over each recording in labels.json (samples/recordings: the user's own, git-ignored)
and compares what it held, frame by frame, with what was played. Only the part of each segment from its onset to
'end' is scored; latency counts from the onset to when a reading is available (its frame time plus the detector's
delay, as the pedal would see it).

One note (mode=mono): 'lowest' = the frame's main note is the lowest note played (octave right); 'played' = it's
one of the notes played; 'octave' = it's a played note's pitch class in another octave; 'none' = nothing held.
Latency: until the lowest note is first held for 3 frames in a row.

Chords (mode=poly): precision / recall / F1 over the frames' held notes against the notes played (octave right),
the same ignoring octaves (pitch classes), and 'exact' = frames holding exactly the notes played. Latency: until
every note is first held. Notes marked optional in labels.json are neither credit nor error.

Cost: the detector's own estimate (multiply-adds a second), and from it a rough share of each processor, assuming
~1.75 cycles per multiply-add (plain C on a Cortex-M7: loads, FPU latency, no SIMD). Measure the real figure on the
pedal with the "bench pitch <settings>" console command (firmware built with make BENCH=1).
"""
import argparse
import hashlib
import json
import os
import statistics
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.dirname(os.path.dirname(HERE))
REPO = os.path.dirname(SOFTWARE)
RECORDINGS = os.path.join(REPO, 'samples', 'recordings')
SAMPLES = os.path.join(REPO, 'samples')


def sample_path(key):
    """labels.json's keys: a name in samples/recordings, or a path in samples/ (imported/x.wav)"""
    return os.path.join(SAMPLES, key) if '/' in key else os.path.join(RECORDINGS, key)
RENDER_DIR = os.path.join(SOFTWARE, 'tools', 'render')
CHAIN = 'rectifier'  # Any chain: only the input is analysed
CACHE = os.path.join(HERE, 'cache')

CYCLES_PER_OP = 1.75
CPUS = (('STM32H7B0', 280e6), ('GD32H7', 600e6))


def cpu_text(ops):
    return ' / '.join('%s ~%.0f%%' % (name, 100 * ops * CYCLES_PER_OP / hz) for name, hz in CPUS)


NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']

# The configurations compared by default: name -> settings (PitchConfig::Set words)
# Scored when no -c is given: the built-in presets (presets.json, what the web app offers), then the older
# algorithms for comparison
COMPARE = {
    'mono-yin': 'mode=mono algo=yin',
    'mono-acf': 'mode=mono algo=acf',
    'poly-before': 'mode=poly autotune=0 inharm=0 octaves=0 fund=0',
}


def standard():
    with open(os.path.join(HERE, 'presets.json'), encoding='utf-8') as f:
        presets = json.load(f)['presets']
    out = {p['name'].replace(' ', '-').replace(',', '').lower(): p['settings'] for p in presets if p.get('builtin')}
    out.update(COMPARE)
    return out


def midi(name):
    n = name[:-1]
    octave = int(name[-1])
    return NAMES.index(n) + 12 * (octave + 1)


def note_name(m):
    return NAMES[m % 12] + str(m // 12 - 1)


def render_binary():
    exe = os.path.join(RENDER_DIR, 'build', 'render-' + CHAIN + ('.exe' if os.name == 'nt' else ''))
    subprocess.run(['make', '-s', '-C', RENDER_DIR, 'CHAIN=' + CHAIN], check=True)
    return exe


def detect(exe, wav, settings):
    """The detector's JSON for a recording, cached on the binary, the file and the settings."""
    os.makedirs(CACHE, exist_ok=True)
    key = hashlib.sha1(('%s|%s|%s|%s' % (os.path.getmtime(exe), wav, os.path.getmtime(wav), settings)).encode()).hexdigest()[:16]
    out = os.path.join(CACHE, key + '.json')
    if not os.path.exists(out):
        r = subprocess.run([exe, '--pitch', settings, '--pitch-out', out, wav, os.path.join(CACHE, 'discard.wav')],
                           capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit('render failed on %s: %s' % (wav, r.stderr or r.stdout))
    with open(out) as f:
        return json.load(f)


def score_mono(data, segments):
    counts = {'lowest': 0, 'played': 0, 'octave': 0, 'wrong': 0, 'none': 0}
    latencies = []
    delay = data['delay']
    for seg in segments:
        notes = [midi(n) for n in seg['notes']]
        optional = [midi(n) for n in seg.get('optional', [])]
        low = min(notes)
        run, found = 0, None
        for t, _level, main, _raw, held in data['frames']:
            avail = t + delay
            if avail < seg['on'] or t > seg['end']:
                continue
            m = round(held[main][0]) if held and main >= 0 else None
            if found is None:
                run = run + 1 if m == low else 0
                if run == 3:
                    found = avail - seg['on']
            if t < seg['on']:
                continue
            if m is None:
                counts['none'] += 1
            elif m == low:
                counts['lowest'] += 1
            elif m in notes or m in optional:
                counts['played'] += 1
            elif any(m % 12 == n % 12 for n in notes):
                counts['octave'] += 1
            else:
                counts['wrong'] += 1
        latencies.append(found)
    return counts, latencies


def score_poly(data, segments):
    s = {'tp': 0, 'fp': 0, 'fn': 0, 'pc_tp': 0, 'pc_fp': 0, 'pc_fn': 0, 'exact': 0, 'frames': 0, 'fp_octave': 0,
         'missed': {}, 'extra': {}}
    latencies = []
    delay = data['delay']
    for seg in segments:
        notes = set(midi(n) for n in seg['notes'])
        optional = set(midi(n) for n in seg.get('optional', []))
        pcs = set(n % 12 for n in notes)
        found = None
        for t, _level, _main, _raw, held in data['frames']:
            avail = t + delay
            if avail < seg['on'] or t > seg['end']:
                continue
            h = set(round(n[0]) for n in held)
            if found is None and notes <= h:
                found = avail - seg['on']
            if t < seg['on']:
                continue
            extra = h - notes - optional
            s['frames'] += 1
            s['tp'] += len(h & notes)
            s['fp'] += len(extra)
            s['fp_octave'] += sum(1 for m in extra if m % 12 in pcs)
            s['fn'] += len(notes - h)
            for m in notes - h:
                s['missed'][m] = s['missed'].get(m, 0) + 1
            for m in extra:
                s['extra'][m] = s['extra'].get(m, 0) + 1
            hp = set(m % 12 for m in h - optional)
            s['pc_tp'] += len(hp & pcs)
            s['pc_fp'] += len(hp - pcs)
            s['pc_fn'] += len(pcs - hp)
            s['exact'] += 1 if not extra and notes <= h else 0
        latencies.append(found)
    return s, latencies


def f1(tp, fp, fn):
    p = tp / (tp + fp) if tp + fp else 0.0
    r = tp / (tp + fn) if tp + fn else 0.0
    return p, r, (2 * p * r / (p + r) if p + r else 0.0)


def latency_text(latencies):
    got = [x for x in latencies if x is not None]
    if not got:
        return 'never'
    return '%3.0f ms%s' % (1000 * statistics.median(got), '' if len(got) == len(latencies) else ' (%d/%d)' % (len(got), len(latencies)))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('-c', '--config', action='append', default=[], help='name:settings (repeatable)')
    ap.add_argument('--set', default='', help='settings added to every configuration')
    ap.add_argument('--detail', action='store_true', help='a line per recording')
    ap.add_argument('--why', action='store_true', help='with --detail: the notes most often missed and added (poly)')
    ap.add_argument('--only', default='', help='only recordings whose name contains this')
    ap.add_argument('--json', default='', help='write the scores here')
    args = ap.parse_args()

    configs = dict(c.split(':', 1) for c in args.config) if args.config else standard()
    with open(os.path.join(HERE, 'labels.json')) as f:
        labels = json.load(f)['recordings']
    labels = {k: v for k, v in labels.items() if args.only in k and os.path.exists(sample_path(k))}
    if not labels:
        sys.exit('no labelled recordings found in ' + RECORDINGS)
    exe = render_binary()
    results = {}
    for name, settings in configs.items():
        settings = (settings + ' ' + args.set).strip()
        poly = 'mode=poly' in settings
        total, lat, ops = None, [], 0.0
        rows = []
        for wav, segments in labels.items():
            data = detect(exe, sample_path(wav), settings)
            ops = data['ops']
            sc, ls = (score_poly if poly else score_mono)(data, segments)
            lat += ls
            add = lambda a, b: a + b if not isinstance(a, dict) else {**a, **{k: a.get(k, 0) + v for k, v in b.items()}}
            total = dict(sc) if total is None else {k: add(total[k], sc[k]) for k in total}
            rows.append((wav, sc, ls))
        print('\n== %s  [%s]  ~%.1f M multiply-adds/s (%s, est.)' % (name, settings, ops / 1e6, cpu_text(ops)))
        if poly:
            p, r, f = f1(total['tp'], total['fp'], total['fn'])
            pp, pr, pf = f1(total['pc_tp'], total['pc_fp'], total['pc_fn'])
            print('   notes  P %.2f  R %.2f  F1 %.2f | pitch classes F1 %.2f | exact %3.0f%% | extras an octave of a played note %d/%d | latency %s'
                  % (p, r, f, pf, 100 * total['exact'] / max(1, total['frames']), total['fp_octave'], total['fp'], latency_text(lat)))
            results[name] = {'settings': settings, 'P': p, 'R': r, 'F1': f, 'pcF1': pf, 'exact': total['exact'] / max(1, total['frames']),
                             'latency': [x for x in lat], 'ops': ops}
            if args.detail:
                for wav, sc, ls in rows:
                    p, r, f = f1(sc['tp'], sc['fp'], sc['fn'])
                    print('   %-44s P %.2f R %.2f F1 %.2f exact %3.0f%%  latency %s' % (wav, p, r, f, 100 * sc['exact'] / max(1, sc['frames']), latency_text(ls)))
                    if args.why:
                        fr = max(1, sc['frames'])
                        tops = lambda d: ' '.join('%s %d%%' % (note_name(m), 100 * c / fr) for m, c in sorted(d.items(), key=lambda x: -x[1])[:6] if 100 * c / fr >= 5)
                        print('       missed: %-40s extra: %s' % (tops(sc['missed']), tops(sc['extra'])))
        else:
            n = sum(total.values())
            pct = {k: 100 * v / max(1, n) for k, v in total.items()}
            print('   lowest %3.0f%% | another played note %3.0f%% | octave error %3.0f%% | wrong %3.0f%% | none %3.0f%% | latency %s'
                  % (pct['lowest'], pct['played'], pct['octave'], pct['wrong'], pct['none'], latency_text(lat)))
            results[name] = {'settings': settings, **pct, 'latency': lat, 'ops': ops}
            if args.detail:
                for wav, sc, ls in rows:
                    m = sum(sc.values())
                    print('   %-44s lowest %3.0f%% played %3.0f%% octave %3.0f%% wrong %3.0f%% none %3.0f%%  latency %s'
                          % (wav, 100 * sc['lowest'] / m, 100 * sc['played'] / m, 100 * sc['octave'] / m, 100 * sc['wrong'] / m,
                             100 * sc['none'] / m, latency_text(ls)))
    if args.json:
        with open(args.json, 'w') as f:
            json.dump(results, f, indent=1)


if __name__ == '__main__':
    main()
