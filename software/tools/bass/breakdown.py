#!/usr/bin/env python3
"""eval_sound.py's scores split by playing style and register, to see where an effect loses.

    python software/tools/bass/breakdown.py out/bs-saw-square [--shift -12]
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import eval_sound  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('path')
    ap.add_argument('--shift', type=int, default=0)
    args = ap.parse_args()
    _, rows = eval_sound.evaluate(args.path, args.shift)
    groups = {}
    for r in rows:
        n = r['note']
        reg = 'E1-B1' if n.pitch <= 35 else 'C2-F#2' if n.pitch <= 42 else 'G2+'
        for key in ('style ' + n.excitation, 'register ' + reg):
            groups.setdefault(key, []).append(r)
    for key in sorted(groups):
        print(eval_sound.table('%s (%d)' % (key, len(groups[key])), eval_sound.summarise(groups[key])))


if __name__ == '__main__':
    main()
