"""The IDMT-SMT-BASS-SINGLE-TRACKS recordings and their note annotations, for the bass tools in this folder.

    from bassdata import tracks
    for t in tracks():            # 17 tracks, 948 notes
        t.wav, t.notes            # notes: list of Note(pitch, on, off, excitation, expression)

The dataset (Abesser et al., Fraunhofer IDMT) is in samples/IDMT-SMT-BASS-SINGLE-TRACKS: 4-string bass (E1 A1 D2 G2),
44.1 kHz mono, one note at a time. Styles: excitation FS finger, PK pick, MU muted, ST/SP slap thumb/pluck;
expression NO normal, VI vibrato, BE bend, SL slide, DN dead note, HA harmonic.
"""
import os
import xml.etree.ElementTree as ET
from collections import namedtuple

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.dirname(os.path.dirname(HERE))
REPO = os.path.dirname(SOFTWARE)
DATASET = os.path.join(REPO, 'samples', 'IDMT-SMT-BASS-SINGLE-TRACKS')
RENDER_DIR = os.path.join(SOFTWARE, 'tools', 'render')
OUT = os.path.join(HERE, 'out')

Note = namedtuple('Note', 'pitch on off excitation expression annotated')
Track = namedtuple('Track', 'name wav notes')


def tracks(only='', refine=True):
    out = []
    ann = os.path.join(DATASET, 'annotation')
    for f in sorted(os.listdir(ann)):
        if not f.endswith('.xml') or only not in f:
            continue
        root = ET.parse(os.path.join(ann, f)).getroot()
        wav = os.path.join(DATASET, 'audio', root.find('globalParameter/audioFileName').text)
        notes = []
        for e in root.iter('event'):
            on = float(e.find('onsetSec').text)
            notes.append(Note(int(e.find('pitch').text), on, float(e.find('offsetSec').text),
                              e.find('excitationStyle').text, e.find('expressionStyle').text, on))
        notes.sort(key=lambda n: n.on)
        if refine:
            notes = refined(wav, notes)
        out.append(Track(f[:-4], wav, notes))
    return out


def refined(wav, notes):
    """The notes with their onsets moved to the attack heard in the audio, when there is one.

    The dataset's onsets are off by -15..+50 ms (median +10) against the attacks: as much as the delays being measured.
    An attack: the high-passed (>1 kHz) level, over 2 ms, rising 10 dB or more within 10 ms, between 40 ms before
    and 60 ms after the annotated onset; the onset is where it first gets halfway up (in dB). Notes with no such rise
    (slides, hammer-ons, legato) keep the annotated onset. Cached in out/onsets.json."""
    import json
    cache = os.path.join(OUT, 'onsets.json')
    data = {}
    if os.path.exists(cache):
        with open(cache) as f:
            data = json.load(f)
    key = os.path.basename(wav)
    if key not in data:
        import numpy as np
        from scipy.signal import butter, sosfilt
        x, r = read_wav(wav)
        hp = sosfilt(butter(2, 1000, 'hp', fs=r, output='sos'), x)
        k = int(0.002 * r)
        e = np.convolve(hp * hp, np.ones(k) / k, 'full')[:len(x)]  # Causal: the 2 ms up to each sample
        le = 10 * np.log10(e + 1e-12)
        lag = int(0.01 * r)
        ons = []
        for n in notes:
            a, b = int((n.on - 0.04) * r), int((n.on + 0.06) * r)
            a = max(a, lag)
            b = min(b, len(x))
            if b - a < lag:
                ons.append(n.on)
                continue
            rise = le[a:b] - le[a - lag:b - lag]
            j = int(np.argmax(rise))
            if rise[j] < 10:
                ons.append(n.on)
                continue
            lo, hi = le[a + j - lag], le[a + j]
            m = a + j - lag + int(np.argmax(le[a + j - lag:a + j + 1] >= 0.5 * (lo + hi)))
            ons.append(m / r)
        data[key] = ons
        os.makedirs(OUT, exist_ok=True)
        with open(cache, 'w') as f:
            json.dump(data, f)
    return [n._replace(on=o) for n, o in zip(notes, data[key])]


def scored(notes):
    """Notes worth scoring for pitch: not dead notes (no pitch), harmonics (sound an octave or more up), slides or
    bends (only the starting note is annotated, so a tracker following the slide would count as wrong)"""
    return [n for n in notes if n.expression not in ('DN', 'HA', 'SL', 'BE')]


def read_wav(path):
    """Mono float samples and the rate (16/24/32-bit PCM or 32-bit float)"""
    import numpy as np
    import wave
    try:
        with wave.open(path) as w:
            rate, ch, width, n = w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()
            raw = w.readframes(n)
        if width == 2:
            x = np.frombuffer(raw, '<i2').astype(np.float32) / 32768
        elif width == 3:
            b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
            x = ((b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)) << 8 >> 8)
            x = x.astype(np.float32) / 8388608
        else:
            x = np.frombuffer(raw, '<i4').astype(np.float32) / 2147483648
    except wave.Error:  # WAVE_FORMAT_IEEE_FLOAT
        from scipy.io import wavfile
        rate, x = wavfile.read(path)
        x = x.astype(np.float32)
        ch = 1 if x.ndim == 1 else x.shape[1]
        return (x if ch == 1 else x.mean(axis=1)), rate
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    return x, rate


def write_wav(path, x, rate):
    import numpy as np
    import wave
    y = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(int(rate))
        w.writeframes(y.tobytes())
