"""Listening demos: short excerpts of the dataset through each effect, one file per effect, into
samples/renders/bass_synth/. Needs the renders from render_all.py (out/<effect>/) and eval_poly.py (out/poly/).

    python make_demos.py
"""
import os

import numpy as np

import bassdata as b

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'samples', 'renders', 'bass_synth'))

# (track, start s, length s): fingers, pick, slap, low register
CLIPS = [('008', 0.0, 8.0), ('006', 0.0, 7.0), ('013', 0.0, 7.0), ('004', 0.0, 7.0)]
GAP = 0.6

# out/<name> -> file name in DEST: the order is a listening order
EFFECTS = [
    ('ref-dry', '00_dry'),
    ('ref-saw', '01_ideal_saw_reference'),
    ('ref-saw-late40', '02_saw_40ms_late_reference'),
    ('synth-fast', '10_existing_Synth_fast'),
    ('polyoct-down', '11_existing_BkPolyOctave_down'),
    ('rect-down', '12_existing_Rectifier_down'),
    ('mi-pitch-down', '13_existing_MiPitchShifter_down'),
    ('bs-saw-none', '20_BassSynth_saw_no_start'),
    ('bs-saw-ramp', '21_BassSynth_saw_start_ramp'),
    ('bs-saw-square', '22_BassSynth_saw_start_square'),
    ('bs-saw-fuzz', '23_BassSynth_saw_start_fuzz'),
    ('bs-saw-dry', '24_BassSynth_saw_start_dry'),
    ('bs-saw-ramp-oct-1', '25_BassSynth_saw_octave_down'),
    ('bs-saw-ramp-sub', '26_BassSynth_saw_with_sub'),
    ('bs-square-ramp', '27_BassSynth_square_wave'),
    ('poly-saw', '30_BassPolySaw'),
]
POLY = [('pairs', '40_double_stops_dry'), ('bs-saw-ramp', '41_double_stops_BassSynth'),
        ('poly-saw', '42_double_stops_BassPolySaw'), ('poly-saw-none', '43_double_stops_BassPolySaw_no_start')]


def excerpt(name):
    parts, rate = [], None
    for track, start, length in CLIPS:
        x, rate = b.read_wav(os.path.join(b.OUT, name, track + '.wav'))
        a = int(start * rate)
        parts += [x[a:a + int(length * rate)], np.zeros(int(GAP * rate), np.float32)]
    return np.concatenate(parts), rate


def save(path, x, rate):
    peak = np.max(np.abs(x))
    if peak > 0:
        x = x * (0.5 / peak)  # the same peak for all, so they compare at a similar loudness
    b.write_wav(path, x, rate)


def main():
    os.makedirs(DEST, exist_ok=True)
    for name, out in EFFECTS:
        if not os.path.exists(os.path.join(b.OUT, name)):
            print('missing', name)
            continue
        x, rate = excerpt(name)
        save(os.path.join(DEST, out + '.wav'), x, rate)
    for name, out in POLY:
        src = os.path.join(b.OUT, 'poly', 'pairs.wav' if name == 'pairs' else os.path.join(name, 'pairs.wav'))
        if not os.path.exists(src):
            print('missing', src)
            continue
        x, rate = b.read_wav(src)
        save(os.path.join(DEST, out + '.wav'), x[:int(20 * rate)], rate)
    print(DEST)
    for f in sorted(os.listdir(DEST)):
        print(' ', f)


if __name__ == '__main__':
    main()
