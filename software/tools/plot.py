#!/usr/bin/env python3
"""Plots rendered audio, to see what an effect did.

  plot.py in.wav out.wav [-o plot.png]          waveform and spectrogram, before and after
  plot.py --response a.wav [b.wav ...] [-o ..]  frequency response of impulse renders (gen:impulse input)

Needs numpy and matplotlib. Without -o the plot opens in a window.
"""
import argparse
import wave

import matplotlib
import numpy as np


def load(path):
    with wave.open(path) as w:
        rate, width, ch = w.getframerate(), w.getsampwidth(), w.getnchannels()
        raw = np.frombuffer(w.readframes(w.getnframes()), dtype=np.uint8)
    if width == 3:
        b = raw.reshape(-1, 3).astype(np.int32)
        x = ((b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)) << 8 >> 8) / 8388608.0
    elif width == 2:
        x = raw.view(np.int16) / 32768.0
    else:
        x = raw.view(np.int32) / 2147483648.0
    return x[::ch], rate


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--response", action="store_true", help="plot frequency responses of impulse renders")
    ap.add_argument("-o", "--output", help="save to this PNG instead of opening a window")
    args = ap.parse_args()
    if args.output:
        matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    if args.response:
        fig, ax = plt.subplots(figsize=(10, 5))
        for path in args.files:
            x, rate = load(path)
            n = 1 << int(np.ceil(np.log2(max(len(x), 2))))
            spectrum = np.abs(np.fft.rfft(x, n))
            freqs = np.fft.rfftfreq(n, 1 / rate)
            ax.semilogx(freqs[1:], 20 * np.log10(spectrum[1:] + 1e-12), label=path.rsplit("/", 1)[-1])
        ax.set(xlim=(20, 20000), ylim=(-80, 24), xlabel="Hz", ylabel="dB", title="Frequency response")
        ax.grid(True, which="both", alpha=0.3)
        ax.legend()
    else:
        fig, axes = plt.subplots(2, len(args.files), figsize=(6 * len(args.files), 6), squeeze=False)
        for col, path in enumerate(args.files):
            x, rate = load(path)
            t = np.arange(len(x)) / rate
            axes[0][col].plot(t, x, linewidth=0.5)
            axes[0][col].set(title=path.rsplit("/", 1)[-1], xlabel="s", ylim=(-1, 1))
            axes[1][col].specgram(x, NFFT=2048, Fs=rate, noverlap=1536, cmap="magma", vmin=-120)
            axes[1][col].set(yscale="symlog", ylim=(20, rate / 2), xlabel="s", ylabel="Hz")
    fig.tight_layout()
    if args.output:
        fig.savefig(args.output, dpi=110)
        print("saved", args.output)
    else:
        plt.show()


if __name__ == "__main__":
    main()
