#!/usr/bin/env python3
"""Where a tracker goes wrong: its readings by time since the onset, and the wrong ones by interval from the note.

    python software/tools/bass/diag_track.py "span=0.5"
    python software/tools/bass/diag_track.py --pitch "mode=mono algo=peak ..."   # the pedal's block detector
"""
import argparse
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import scored, tracks  # noqa: E402

BINS = [0, 10, 20, 30, 40, 60, 80, 120, 200, 400, 10000]


def frames_of(settings, block, t):
    if block:
        import eval_pitch
        d = eval_pitch.detect(eval_pitch.render_binary(), t.wav, settings)
        return [(ft + d['delay'], held[main][0] if held and main >= 0 else None) for ft, _l, main, _r, held in d['frames']]
    import eval_track
    d = eval_track.run(eval_track.build(), t.wav, settings)
    return [(ft, held[0][0] if held else None) for ft, _l, _m, _r, held in d['frames']]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('settings')
    ap.add_argument('--pitch', action='store_true', help='settings are the block detector\'s')
    ap.add_argument('--only', default='')
    args = ap.parse_args()
    bins = collections.defaultdict(collections.Counter)
    intervals = collections.Counter()
    late = collections.Counter()
    for t in tracks(args.only):
        fr = frames_of(args.settings, args.pitch, t)
        notes = scored(t.notes)
        j = 0
        for i, n in enumerate(notes):
            end = min(n.off, notes[i + 1].on if i + 1 < len(notes) else n.off)
            prev = notes[i - 1].pitch if i else None
            while j < len(fr) and fr[j][0] < n.on:
                j += 1
            k = j
            while k < len(fr) and fr[k][0] < end:
                tt, m = fr[k]
                k += 1
                ms = 1000 * (tt - n.on)
                b = next(x for x in BINS[1:] if ms < x)
                if m is None:
                    cat = 'none'
                elif round(m) == n.pitch:
                    cat = 'right'
                elif prev is not None and round(m) == prev:
                    cat = 'last note'
                else:
                    cat = 'wrong'
                    iv = round(m) - n.pitch
                    intervals[iv] += 1
                    late[(b, iv)] += 1
                bins[b][cat] += 1
    print('ms after onset   right  last-note  wrong   none   (frames)')
    lo = 0
    for b in BINS[1:]:
        c = bins[b]
        n = sum(c.values()) or 1
        print('%5d-%-6d    %4.0f%%     %4.0f%%  %4.0f%%  %4.0f%%   %d' % (lo, b, 100 * c['right'] / n, 100 * c['last note'] / n,
                                                               100 * c['wrong'] / n, 100 * c['none'] / n, n))
        lo = b
    tot = sum(intervals.values())
    print('wrong readings by interval (semitones from the note):',
          ', '.join('%+d: %.0f%%' % (k, 100 * v / tot) for k, v in intervals.most_common(12)))


if __name__ == '__main__':
    main()
