"""What each module costs on the pedal's CPU: the chain editor adds these up to show what fits.

Two sources, kept in cpu.json next to this file:

  pedal  measured on the pedal itself with the console command `bench fx` (the chain editor's "Measure on pedal"
         button stores them): exact, but only for the modules of the chain flashed at the time.
  pc     measured here, on this PC, by building every module into one test chain and running the same `bench fx`
         (python bench.py): every module at once, but a PC isn't the pedal. They're scaled by a factor calibrated
         against what the pedal measured for a whole chain: the playground chain fully on, less all off. (The
         engine's own work, the base every chain has, is the pedal's all-off measurement.) The PC runs float maths
         relatively much faster than the pedal's Cortex-M7 (about 15x, against 3x for the engine's bookkeeping),
         so one factor for both would be wrong.

Each module is measured at its worst: its defaults, each parameter at its min and max, all at min, all at max.

Flash, in cpu.json's "flash": the bytes each module's code takes (its source file, the DaisySP files and the
shared DSP code it includes: Bpf, Hpf and Lpf share theirs), and the base every firmware has, read from a
firmware's linker map. Every Build of a chain adds what it links; measuring on this PC also sizes a firmware of
every module (linked with a bigger flash, as it wouldn't fit). A chain's estimate: the base plus its modules' code,
each file once.

    python bench.py                 measure every module on this PC, update cpu.json
    python bench.py --show          print cpu.json's estimates
"""
import argparse
import datetime
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.dirname(os.path.dirname(HERE))
PEDAL = os.path.join(SOFTWARE, 'pedal')
BUILD = os.path.join(HERE, 'build')
CPU_JSON = os.path.join(HERE, 'cpu.json')
EXE = '.exe' if os.name == 'nt' else ''

PEDAL_HZ = 280e6

# What the pedal measured for whole chains (the `cpu` command's average; commit ff1c9c1), and the same set-up for
# the PC bench: the factor that maps PC nanoseconds to pedal cycles comes from these
CALIBRATION = {
    'chain': 'playground',
    'commands': ['set clip.on 1', 'set clip.hardness 5', 'set trem.on 1', 'set hpf.on 1', 'set bpf.on 1', 'set lpf.on 1',
                 'set hpf.slope 3', 'set bpf.slope 3', 'set lpf.slope 3'],
    'pedal_on': 0.184,   # 18.4 % average, everything on at 48 dB/oct
    'pedal_off': 0.022,  # 2.2 %, everything off: the engine's own work (mod matrix, LFOs, envelopes)
    'note': "the pedal's cpu command (commit ff1c9c1): playground all off 2.2 %, fully on (clip hardness 5, "
            "tremolo, HPF/BPF/LPF at 48 dB/oct) 18.4 %",
}
RUNS = 5  # Each timing is the quickest of this many: the PC's other work only ever adds time

LINE_FX = re.compile(r'^\s*fx (\S+) max [\d.]+% \((\d+) cycles/s, (.*)\)\s*$')
LINE_NOW = re.compile(r'^\s*now [\d.]+% \((\d+) cycles/s\)')
LINE_BASE = re.compile(r'^\s*base [\d.]+% \((\d+) cycles/s\)')


def parse(text):
    """bench fx's output -> {'now': cycles/s, 'base': cycles/s, 'fx': {name: (cycles/s, worst at)}}"""
    out = {'fx': {}}
    for line in text.splitlines():
        m = LINE_FX.match(line)
        if m:
            out['fx'][m.group(1)] = (int(m.group(2)), m.group(3))
        elif LINE_NOW.match(line):
            out['now'] = int(LINE_NOW.match(line).group(1))
        elif LINE_BASE.match(line):
            out['base'] = int(LINE_BASE.match(line).group(1))
    return out


def load():
    try:
        with open(CPU_JSON, encoding='utf-8') as f:
            return json.load(f)
    except (OSError, ValueError):
        return {'clockHz': PEDAL_HZ, 'modules': {}}


def save(data):
    with open(CPU_JSON, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(data, f, indent=1, sort_keys=True)
        f.write('\n')


def all_modules_source(mods):
    """A chain with one of every module, named m0, m1, ... Chain_Process isn't used by bench fx's module runs."""
    headers = sorted({m['header'] for m in mods})
    lines = ['// Written by tools/bench/bench.py: every module once, for bench fx', '#include "app/Chain.h"']
    lines += [f'#include "{h}"' for h in headers]
    lines += ['const char *const kChainName = "bench";', 'CHAIN_ENVELOPE(default);',
              'const char *const kChainSetup[] = {nullptr};']
    for i, m in enumerate(mods):
        lines.append(f'static {m["cls"]} m{i}("m{i}");')
    lines.append('static Module *const kModules[] = {' + ', '.join(f'&m{i}' for i in range(len(mods))) + '};')
    lines += ['Module *const *Chain_Modules(size_t &count)', '{',
              '    count = sizeof(kModules) / sizeof(kModules[0]);', '    return kModules;', '}',
              'void Chain_Process(float *, size_t) {}', '']
    return '\n'.join(lines)


def build_and_run(name, chain_src, commands=()):
    r = subprocess.run(['make', '-j8', f'NAME={name}', f'CHAIN_SRC={chain_src}'], cwd=HERE, capture_output=True,
                       text=True, encoding='utf-8', errors='replace')
    if r.returncode:
        raise RuntimeError('bench build failed:\n' + (r.stdout + r.stderr)[-3000:])
    exe = os.path.join(BUILD, f'bench-{name}{EXE}')
    r = subprocess.run([exe, *commands], capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=600)
    if r.returncode:
        raise RuntimeError(f'bench-{name} failed: {r.stderr[-2000:]}')
    return r.stdout


def measure_pc(mods=None, log=print):
    """Every module on this PC, plus the calibration chain: updates and returns cpu.json's data. mods: the
    chain editor's module list (serve.modules()), found here when not given"""
    if mods is None:
        sys.path.insert(0, os.path.join(SOFTWARE, 'tools', 'web'))
        import serve
        mods = serve.modules()
    os.makedirs(BUILD, exist_ok=True)
    src = os.path.join(BUILD, 'all_modules.cpp')
    text = all_modules_source(mods)
    old = open(src, encoding='utf-8').read() if os.path.exists(src) else None
    if old != text:
        with open(src, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)

    log('building and timing every module on this PC...')
    runs = [parse(build_and_run('all', 'build/all_modules.cpp')) for _ in range(RUNS)]
    log('calibrating against the ' + CALIBRATION['chain'] + ' chain...')
    cal_src = '../../pedal/app/chains/%s.cpp' % CALIBRATION['chain']
    off = min(parse(build_and_run(CALIBRATION['chain'], cal_src))['now'] for _ in range(RUNS))
    on = min(parse(build_and_run(CALIBRATION['chain'], cal_src, CALIBRATION['commands']))['now'] for _ in range(RUNS))
    # Pedal cycles per PC nanosecond, for the effects' own work
    factor = (CALIBRATION['pedal_on'] - CALIBRATION['pedal_off']) * PEDAL_HZ / max(1, on - off)
    try:
        measure_flash(mods, log)  # Into cpu.json first: loaded again below
    except (RuntimeError, OSError) as e:  # No ARM toolchain: the CPU figures still count
        log(str(e))
    data = load()
    data['clockHz'] = PEDAL_HZ
    data['pc'] = {
        'date': datetime.date.today().isoformat(),
        'factor': round(factor, 3),
        'baseFactor': round(CALIBRATION['pedal_off'] * PEDAL_HZ / max(1, off), 3),  # For comparison only
        'calibration': CALIBRATION['note'],
        'base': round(CALIBRATION['pedal_off'] * PEDAL_HZ),
    }
    modules = data.setdefault('modules', {})
    for i, m in enumerate(mods):
        times = [r['fx'][f'm{i}'] for r in runs if f'm{i}' in r['fx']]
        if not times:
            continue
        best = min(times, key=lambda t: t[0])
        entry = modules.setdefault(m['cls'], {})
        entry['pc'] = round(best[0] * factor)
        entry['pcWorst'] = best[1]
    save(data)
    return data


def store_pedal(chain, base, fx, now=None):
    """What `bench fx` measured on the pedal: base (cycles/s), fx {class: [cycles/s, worst at]}, now (cycles/s:
    the whole engine at the chain's settings then, its real load)"""
    data = load()
    today = datetime.date.today().isoformat()
    if base:
        data['pedalBase'] = {'cycles': int(base), 'chain': chain, 'date': today}
    if now:
        data.setdefault('pedalNow', {})[chain] = {'cycles': int(now), 'date': today}
    for cls, (cycles, worst) in fx.items():
        e = data.setdefault('modules', {}).setdefault(cls, {})
        # A module that appears twice in a chain: keep the worse
        if e.get('pedalDate') == today and e.get('pedalChain') == chain and e.get('pedal', 0) > cycles:
            continue
        e.update({'pedal': int(cycles), 'pedalWorst': worst, 'pedalChain': chain, 'pedalDate': today})
    save(data)
    return data


# ---- Flash ----

FIRMWARE = os.path.join(SOFTWARE, 'stm32h7b0vbt6_guitar_pedal')
FLASH_BYTES = 128 * 1024  # The STM32H7B0's
# The pitch detector: in a firmware when its chain has pitch detection (CHAIN_PITCH), whatever the modules
PITCH_OBJECTS = ['pedal/lib/pitch/PitchDetector.cpp', 'pedal/lib/dsp/Fft.cpp']
DAISYSP_DIRS = ('Control', 'Drums', 'Dynamics', 'Effects', 'Filters', 'Noise', 'PhysicalModeling', 'Sampling',
                'Synthesis', 'Utility')


def object_key(path):
    """A linker map's object file, as a key: 'pedal/effects/filters/Filters.cpp', 'DaisySP/Source/Effects/chorus.cpp'
    (None for the rest: the engine, HAL, the C library)"""
    path = path.replace('\\', '/')
    if path.endswith('.o'):
        path = path[:-2]
    for root in ('pedal/', 'DaisySP/'):
        i = path.rfind('/' + root)
        if i >= 0:
            return path[i + 1:]
        if path.startswith(root):
            return path
    return None


def module_objects(mods):
    """{class: [object keys]}: the module's own source and what it includes of the DSP code (lib/dsp, lib/pitch,
    effects/, DaisySP), followed through their includes"""
    def includes(rel):
        out = []
        for ext in ('.h', '.cpp'):
            f = os.path.join(PEDAL, rel + ext)
            if os.path.exists(f):
                out += re.findall(r'#include\s+"([^"]+)\.h"', open(f, encoding='utf-8', errors='replace').read())
        return out

    result = {}
    for m in mods:
        keys, todo, seen = [], [m['header'][:-2]], set()
        while todo:
            rel = todo.pop()
            if rel in seen:
                continue
            seen.add(rel)
            if os.path.exists(os.path.join(PEDAL, rel + '.cpp')):
                keys.append('pedal/' + rel + '.cpp')
            for inc in includes(rel):
                if inc.split('/')[0] in DAISYSP_DIRS:
                    keys.append('DaisySP/Source/' + inc + '.cpp')
                elif re.match(r'(lib/dsp|effects)/', inc):  # Not lib/pitch: a chain's pitch detection (PITCH_OBJECTS)
                    todo.append(inc)
        result[m['cls']] = sorted(set(keys))
    return result


def map_sizes(map_path):
    """From a linker map: {object key: bytes in flash} for our own code, and the firmware's whole flash use. Code
    and constants, and initialised data (its starting values are in flash too). The whole comes from the output
    sections: the objects' constant strings add up to more, as the linker merges the same ones"""
    text = open(map_path, encoding='utf-8', errors='replace').read()
    text = text[text.find('Linker script and memory map'):]
    sizes, total, pending, out = {}, 0, None, None
    for line in text.splitlines():
        # An output section: its name, address and size (.data: then its load address, in flash)
        m = re.match(r'^(\.\S+)(?:\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)(?:\s+load address.*)?)?\s*$', line)
        if m:
            out = m.group(1) if not m.group(2) else None
            if m.group(2) and (0x08000000 <= int(m.group(2), 16) < 0x09000000 or m.group(1) == '.data'):
                total += int(m.group(3), 16)
            continue
        m = re.match(r'^\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)(?:\s+load address.*)?\s*$', line)  # On their own line
        if m and out:
            if 0x08000000 <= int(m.group(1), 16) < 0x09000000 or out == '.data':
                total += int(m.group(2), 16)
            out = None
            continue
        out = None
        m = re.match(r'^ (\.\S+)\s*$', line)  # A long section name: its address and size on the next line
        if m:
            pending = m.group(1)
            continue
        m = re.match(r'^ (\.\S+)?\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)\s+(\S.*\.o\)?)\s*$', line)
        name, pending = (m.group(1) or pending) if m else None, None
        if not m or not name:
            continue
        addr, size = int(m.group(2), 16), int(m.group(3), 16)
        in_flash = 0x08000000 <= addr < 0x08000000 + 16 * 1024 * 1024
        if not (in_flash or name.startswith('.data')) or name.startswith(('.bss', '.debug', '.comment', '.ARM.attributes')):
            continue
        key = object_key(m.group(4).strip())
        if key:
            sizes[key] = sizes.get(key, 0) + size
    return sizes, total


def store_flash(map_path, mods, chain=None, data=None):
    """What a firmware's map says: the objects' sizes (kept, newest wins), the base (everything not a module's), and
    a chain's whole size (chain None: the firmware of every module). Into cpu.json; returns its data"""
    data = data or load()
    sizes, total = map_sizes(map_path)
    owned = module_objects(mods)
    module_keys = {k for keys in owned.values() for k in keys} | set(PITCH_OBJECTS)
    flash = data.setdefault('flash', {})
    flash.setdefault('objects', {}).update({k: v for k, v in sizes.items() if k in module_keys})
    flash['modules'] = owned
    flash['pitch'] = PITCH_OBJECTS
    flash['bytes'] = FLASH_BYTES
    # The base: what isn't any module's code
    base = total - sum(v for k, v in sizes.items() if k in module_keys)
    flash['base'] = {'bytes': base, 'chain': chain or 'every module', 'date': datetime.date.today().isoformat()}
    if chain:
        flash.setdefault('builds', {})[chain] = {'bytes': int(total), 'date': datetime.date.today().isoformat()}
    save(data)
    return data


def measure_flash(mods, log=print):
    """A firmware of every module, linked with more flash than the pedal has, for every module's size"""
    os.makedirs(BUILD, exist_ok=True)
    out = os.path.join(BUILD, 'fw')
    os.makedirs(out, exist_ok=True)
    ld = open(os.path.join(FIRMWARE, 'STM32H7B0VBTX_FLASH.ld'), encoding='utf-8').read()
    big = os.path.join(BUILD, 'flash_sizing.ld')
    with open(big, 'w', encoding='utf-8', newline='\n') as f:
        f.write(re.sub(r'(FLASH \(rx\)\s*: ORIGIN = 0x08000000, LENGTH =) 128K', r'\1 2048K', ld))
    rel = lambda p: os.path.relpath(p, FIRMWARE).replace('\\', '/')
    log('building a firmware of every module, to size each...')
    r = subprocess.run(['make', '-j8', 'CHAIN=all_modules', 'CHAIN_DIR=' + rel(BUILD), 'OUT=' + rel(out),
                        'LDSCRIPT=' + rel(big)], cwd=FIRMWARE, capture_output=True, text=True, encoding='utf-8',
                       errors='replace')
    if r.returncode:
        raise RuntimeError('flash sizing build failed:\n' + (r.stdout + r.stderr)[-3000:])
    return store_flash(os.path.join(out, 'pedal.map'), mods)


def show(data):
    hz = data.get('clockHz', PEDAL_HZ)
    pc = data.get('pc', {})
    print(f"PC factor {pc.get('factor')} pedal cycles per PC ns ({pc.get('date')}; {pc.get('calibration')})")
    base = data.get('pedalBase', {}).get('cycles') or pc.get('base')
    if base:
        print(f"{'base (every chain)':24} {100 * base / hz:6.2f} %")
    for cls, e in sorted(data.get('modules', {}).items()):
        if 'pedal' in e:
            print(f"{cls:24} {100 * e['pedal'] / hz:6.2f} %  measured on the pedal ({e.get('pedalWorst', '')})")
        elif 'pc' in e:
            print(f"{cls:24} {100 * e['pc'] / hz:6.2f} %  estimated from this PC ({e.get('pcWorst', '')})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--show', action='store_true', help="print cpu.json's estimates without measuring")
    a = ap.parse_args()
    show(load() if a.show else measure_pc())


if __name__ == '__main__':
    main()
