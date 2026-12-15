"""Puts Neural Amp Modeler captures in the pedal: writes pedal/effects/nam/Nam*Captures.cpp from the captures folder.

    1. Put A2 captures (.nam or .namb, e.g. from tone3000.com) in software/pedal/effects/nam/captures
    2. python software/tools/port/nam_captures.py
    3. Build. They're the choices of the NAM Lite and NAM Full effects' `capture` parameter, by file name

Only the A2 models: A2-Lite (1,871 weights, 7 KB of flash each) and A2-Full (12,146 weights, 48 KB each). Older NAM
captures (standard, lite, feather, nano) have another shape and are refused. Check a capture's own terms before you
share firmware with it inside.
"""
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NAM = os.path.join(os.path.dirname(os.path.dirname(HERE)), 'pedal', 'effects', 'nam')
MODELS = {1871: 'Lite', 12146: 'Full'}


HEADER = '''// Written by tools/port/nam_captures.py from the captures folder: change that, not this.
// The NAM %s captures built into the pedal: their weights and names.
#pragma once
'''


def find_weights(node):
    """Every "weights" list in a .nam file's JSON: a file can hold several sizes of the same capture"""
    if isinstance(node, dict):
        if isinstance(node.get('weights'), list):
            yield node['weights']
        for v in node.values():
            yield from find_weights(v)
    elif isinstance(node, list) and node and isinstance(node[0], (dict, list)):
        for v in node:
            yield from find_weights(v)


def read_capture(path):
    """[weights], each a model's"""
    if path.endswith('.namb'):
        with open(path, 'rb') as f:
            data = f.read()
        magic, version, _, total, at, count = struct.unpack_from('<IHHIII', data)
        if magic != 0x4E414D42 or version != 1 or total > len(data) or at + 4 * count > len(data):
            raise ValueError('not a .namb file')
        return [list(struct.unpack_from('<%df' % count, data, at))]
    with open(path, encoding='utf-8') as f:
        return list(find_weights(json.load(f)))


def label(name):
    return re.sub(r'[^A-Za-z0-9 ._-]+', '', name).replace('_', ' ')[:24] or 'capture'


def generate(folder):
    models = {'Lite': [], 'Full': []}
    for f in sorted(os.listdir(folder)):
        name, ext = os.path.splitext(f)
        if ext.lower() not in ('.nam', '.namb'):
            continue
        found = [w for w in read_capture(os.path.join(folder, f)) if len(w) in MODELS]
        if not found:
            raise SystemExit('%s: not an A2 capture (an older NAM model?)' % f)
        for w in found:
            models[MODELS[len(w)]].append((label(name), w))
    files = {}
    for model, captures in models.items():  # A file each, so a chain has only the model it uses
        if not captures:
            raise SystemExit('no A2-%s capture: keep at least the example' % model)
        out = ['// Written by tools/port/nam_captures.py from the captures folder: change that, not this.',
               '#include "effects/nam/Nam%sCaptures.h"' % model, '']
        for i, (_, w) in enumerate(captures):
            out.append('static const float k%s%d[] = {' % (model, i))
            for k in range(0, len(w), 10):
                out.append('    ' + ' '.join('%.9gf,' % v if '.' in '%.9g' % v or 'e' in '%.9g' % v else '%.9g.0f,' % v for v in w[k:k + 10]))
            out.append('};')
        out.append('const float *const kNam%s[] = {%s};' % (model, ', '.join('k%s%d' % (model, i) for i in range(len(captures)))))
        out.append('const char *const kNam%sLabels[] = {%s};' % (model, ', '.join('"%s"' % n for n, _ in captures)))
        files['Nam%sCaptures.cpp' % model] = '\n'.join(out) + '\n'
        files['Nam%sCaptures.h' % model] = '\n'.join((
            HEADER % model,
            'constexpr int kNam%sCount = %d;' % (model, len(captures)),
            'extern const float *const kNam%s[];' % model,
            'extern const char *const  kNam%sLabels[];' % model)) + '\n'
    return files, {m: [n for n, _ in c] for m, c in models.items()}


if __name__ == '__main__':
    if len(sys.argv) > 1:
        sys.exit(__doc__)
    files, names = generate(os.path.join(NAM, 'captures'))
    for name, content in files.items():
        with open(os.path.join(NAM, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(content)
    print(names)
