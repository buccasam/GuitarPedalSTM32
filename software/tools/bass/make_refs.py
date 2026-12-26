#!/usr/bin/env python3
"""Reference outputs, to check eval_sound.py and to compare effects against: what a perfect tracker would play.

    python software/tools/bass/make_refs.py      # writes out/ref-<kind>/<track>.wav

Kinds: saw, square, sine (at the annotated pitch, from the onset, with the input's envelope), saw-late40 (the saw,
starting 40 ms after each onset: a typical tracker's delay), dry (the input itself).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bassdata import OUT, read_wav, tracks, write_wav  # noqa: E402


def follow(x, rate, ms=25):
    """The input's envelope: the peak over the last ms (a bass's longest period), smoothed over 5 ms"""
    from scipy.ndimage import maximum_filter1d, uniform_filter1d
    k = int(rate * ms / 1000)
    peak = maximum_filter1d(np.abs(x), k, origin=(k - 1) // 2)
    return uniform_filter1d(peak, int(rate * 0.005))


def synth(track, x, rate, kind, late=0.0):
    y = np.zeros_like(x)
    notes = track.notes
    for i, n in enumerate(notes):
        end = min(n.off, notes[i + 1].on if i + 1 < len(notes) else n.off)
        a, b = int((n.on + late) * rate), min(len(x), int(end * rate))
        if b <= a:
            continue
        f = 440 * 2 ** ((n.pitch - 69) / 12)
        ph = (f * np.arange(b - a) / rate) % 1.0
        if kind == 'saw':
            w = 2 * ph - 1
        elif kind == 'square':
            w = np.where(ph < 0.5, 1.0, -1.0)
        else:
            w = np.sin(2 * np.pi * ph)
        y[a:b] = w
    return y * follow(x, rate) * 0.8


def main():
    for t in tracks():
        x, rate = read_wav(t.wav)
        for kind, late in (('saw', 0), ('square', 0), ('sine', 0), ('saw-late40', 0.04), ('dry', None)):
            d = os.path.join(OUT, 'ref-' + kind)
            os.makedirs(d, exist_ok=True)
            y = x if late is None else synth(t, x, rate, kind.split('-')[0], late)
            write_wav(os.path.join(d, t.name + '.wav'), y, rate)
        print(t.name, end=' ', flush=True)
    print()


if __name__ == '__main__':
    main()
