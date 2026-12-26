#!/usr/bin/env python3
"""How well BassTracker's pluck detector finds the notes: hits within 20 ms of each onset, misses by playing style,
and plucks found where no note starts.

    python software/tools/bass/diag_onsets.py "onset=9"
"""
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import eval_track  # noqa: E402
from bassdata import tracks  # noqa: E402


def main():
    settings = sys.argv[1] if len(sys.argv) > 1 else ''
    exe = eval_track.build()
    hit, miss, false, lags = collections.Counter(), collections.Counter(), 0, []
    total_on = 0
    for t in tracks():
        ons = eval_track.run(exe, t.wav, settings)['onsets']
        total_on += len(ons)
        used = set()
        for n in t.notes:
            near = [o for o in ons if -0.01 <= o - n.on <= 0.02]
            key = n.excitation + '/' + n.expression
            if near:
                hit[key] += 1
                lags.append(1000 * (near[0] - n.on))
                used.add(near[0])
            else:
                miss[key] += 1
        false += sum(1 for o in ons if o not in used and not any(-0.01 <= o - n.on <= 0.06 for n in t.notes))
    tot = sum(hit.values()) + sum(miss.values())
    print('plucks found at %d of %d notes (%.0f%%), %d found where no note starts (of %d)' % (
        sum(hit.values()), tot, 100 * sum(hit.values()) / tot, false, total_on))
    lags.sort()
    print('found this long after the onset (ms), 10/50/90%%: %.0f %.0f %.0f' % (
        lags[len(lags) // 10], lags[len(lags) // 2], lags[9 * len(lags) // 10]))
    print('missed, by style:', ', '.join('%s %d/%d' % (k, miss[k], miss[k] + hit[k]) for k in sorted(miss, key=lambda k: -miss[k])))


if __name__ == '__main__':
    main()
