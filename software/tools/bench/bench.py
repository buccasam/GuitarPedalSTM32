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
every module (linked with more memory than the pedal has, as it wouldn't fit). A chain's estimate: the base plus its
modules' code, each file once.

RAM, in cpu.json's "ram": what one of each module takes (its object's size, in that same firmware of every module), and
the base. A chain's estimate: the base plus each of its modules.

    python bench.py                 measure every module on this PC, update cpu.json
    python bench.py --sizes         only the flash and RAM (needs the ARM compiler)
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


def all_modules():
    """The chain editor's module list"""
    sys.path.insert(0, os.path.join(SOFTWARE, 'tools', 'web'))
    import serve
    return serve.modules()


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


def write_all_modules(mods):
    os.makedirs(BUILD, exist_ok=True)
    src = os.path.join(BUILD, 'all_modules.cpp')
    text = all_modules_source(mods)
    old = open(src, encoding='utf-8').read() if os.path.exists(src) else None
    if old != text:
        with open(src, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def list_modules(mods):
    """Every module's parameters, as the pedal's `list` prints them (the modules are m0, m1... in mods' order)"""
    write_all_modules(mods)
    return build_and_run('all', 'build/all_modules.cpp', ['--list'])


def measure_pc(mods=None, log=print):
    """Every module on this PC, plus the calibration chain: updates and returns cpu.json's data. mods: the
    chain editor's module list (serve.modules()), found here when not given"""
    mods = mods or all_modules()
    write_all_modules(mods)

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
FLASH_BYTES, RAM_BYTES = 128 * 1024, 1024 * 1024  # The STM32H7B0's
# The pitch detector: in a firmware when its chain has pitch detection (CHAIN_PITCH), whatever the modules
PITCH_OBJECTS = ['pedal/lib/pitch/PitchDetector.cpp', 'pedal/lib/dsp/Fft.cpp']
DAISYSP_DIRS = ('Control', 'Drums', 'Dynamics', 'Effects', 'Filters', 'Noise', 'PhysicalModeling', 'Sampling',
                'Synthesis', 'Utility')


def object_key(path):
    """A linker map's object file, as a key: 'pedal/effects/filters/Filters.cpp', 'DaisySP/Source/Effects/chorus.cpp'
    and the maths library's: 'libm/e_pow' (None for the rest: the engine, HAL, the C library)"""
    path = path.replace('\\', '/')
    maths = re.search(r'/libm\w*\.a\((?:lib\w*_a-)?(.+)\.o\)$', path)
    if maths:
        return 'libm/' + maths.group(1)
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
    effects/, DaisySP), followed through their includes. A source no header stands for is named in the module's:
    "// Also built from: effects/nam/NamEngineLite.c". Other third-party code is compiled inside the module's source"""
    daisy = os.path.join(SOFTWARE, 'deps', 'DaisySP', 'Source')

    def read(root, rel):
        text = ''
        for path in (os.path.join(root, rel + ext) for ext in ('.h', '.cpp', '.c')):
            if os.path.exists(path):
                with open(path, encoding='utf-8', errors='replace') as f:
                    text += f.read() + '\n'
        return text

    def daisysp(rel, keys):
        """A DaisySP file and those it uses"""
        key = 'DaisySP/Source/' + rel + '.cpp'
        if key in keys:
            return
        keys.add(key)
        for inc in re.findall(r'#include\s+"([^"]+)\.h"', read(daisy, rel)):
            for at in (inc, rel.rsplit('/', 1)[0] + '/' + inc):
                at = os.path.normpath(at).replace('\\', '/')
                if os.path.exists(os.path.join(daisy, at + '.cpp')):
                    daisysp(at, keys)
                    break

    result = {}
    for m in mods:
        keys, todo, seen = set(), [m['header'][:-2]], set()
        while todo:
            rel = todo.pop()
            if rel in seen:
                continue
            seen.add(rel)
            text = read(PEDAL, rel)
            keys |= {'pedal/' + rel + ext for ext in ('.cpp', '.c') if os.path.exists(os.path.join(PEDAL, rel + ext))}
            for also in re.findall(r'^// Also built from: (.*)$', text, re.M):
                keys |= {'pedal/' + f.strip() for f in also.split(',')}
            for inc in re.findall(r'#include\s+"([^"]+)\.h"', text):
                if inc.split('/')[0] in DAISYSP_DIRS:
                    daisysp(inc, keys)
                elif re.match(r'(lib/dsp|effects)/', inc):  # Not lib/pitch: a chain's pitch detection (PITCH_OBJECTS)
                    todo.append(inc)
        result[m['cls']] = sorted(keys)
    return result


def maths_objects(map_path, owned):
    """{class: [keys]}: what each module takes of the maths library that the engine doesn't have anyway. Double maths
    is big (pow() and sin() alone are 10 KB), and a chain has it once, whichever modules use it. owned: module_objects()"""
    built = os.path.join(FIRMWARE, 'build')
    with open(map_path, encoding='utf-8', errors='replace') as f:
        library = re.search(r'^LOAD (.*libm\w*\.a)\s*$', f.read(), re.M)
    if not library:
        return {}

    def symbols(paths):
        """{object: (names it has, names it needs)}"""
        out = {}
        for i in range(0, len(paths), 100):  # A command line has a limit
            text = subprocess.run(['arm-none-eabi-nm', '-A', *paths[i:i + 100]], cwd=built, capture_output=True, text=True).stdout
            for where, kind, name in re.findall(r'^(.+?):\s*(?:[0-9a-f]+)?\s+(\w) (\S+)$', text, re.M):
                has, needs = out.setdefault(where.replace('\\', '/'), (set(), set()))
                (needs if kind in 'Uw' else has).add(name)
        return out

    library = symbols([library.group(1).strip()])
    holder = {name: where for where, (has, _) in library.items() for name in has}

    def closure(names):
        found, todo = set(), list(names)
        while todo:
            where = holder.get(todo.pop())
            if where and where not in found:
                found.add(where)
                todo += library[where][1]
        return found

    paths = [os.path.relpath(os.path.join(at, f), built).replace('\\', '/') for top in ('_up', 'Core')
             for at, _, files in os.walk(os.path.join(built, top)) for f in files if f.endswith('.o')]
    needs = {object_key(path) or path: n for path, (_, n) in symbols(paths).items()}
    modules = {k for keys in owned.values() for k in keys} | set(PITCH_OBJECTS)
    engine = closure(set().union(*[n for k, n in needs.items() if k not in modules and not k.startswith('DaisySP/')]))
    key = lambda where: 'libm/' + re.sub(r'^lib\w*_a-|\.o$', '', where.split('.a:')[-1])
    return {cls: sorted(map(key, closure(set().union(*[needs.get(k, set()) for k in keys])) - engine))
            for cls, keys in owned.items()}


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
    maths = maths_objects(map_path, owned)
    owned = {cls: keys + maths.get(cls, []) for cls, keys in owned.items()}
    module_keys = {k for keys in owned.values() for k in keys} | set(PITCH_OBJECTS)
    flash = data.setdefault('flash', {})
    flash.setdefault('objects', {}).update({k: v for k, v in sizes.items() if k in module_keys})
    flash['modules'] = owned
    flash['pitch'] = PITCH_OBJECTS
    flash['bytes'] = FLASH_BYTES
    # The base: what isn't any module's code
    base = total - sum(v for k, v in sizes.items() if k in module_keys)
    # A firmware of every module links more of the C library than any chain does: only until a chain is built
    if chain or flash.get('base', {}).get('chain') in (None, 'every module'):
        flash['base'] = {'bytes': base, 'chain': chain or 'every module', 'date': datetime.date.today().isoformat()}
    if chain:
        flash.setdefault('builds', {})[chain] = {'bytes': int(total), 'date': datetime.date.today().isoformat()}
    save(data)
    return data


def store_ram(elf, mods):
    """What one of each module takes in RAM, from the firmware of every module: its object's size (m0, m1...), and
    the base, all the rest. Into cpu.json; returns its data"""
    text = subprocess.run(['arm-none-eabi-nm', '-S', elf], capture_output=True, text=True, check=True).stdout
    sizes = {int(i): int(size, 16) for size, i in re.findall(r'^\w+ (\w+) [bBdD] _ZL\d+m(\d+)$', text, re.M)}
    total = sum(map(int, re.findall(r'^\s*\d+\s+(\d+)\s+(\d+)\s', subprocess.run(
        ['arm-none-eabi-size', elf], capture_output=True, text=True, check=True).stdout, re.M)[0]))
    data = load()
    data['ram'] = {'bytes': RAM_BYTES, 'base': total - sum(sizes.values()), 'date': datetime.date.today().isoformat(),
                   'modules': {m['cls']: sizes[i] for i, m in enumerate(mods) if i in sizes}}
    save(data)
    return data


def measure_flash(mods, log=print):
    """A firmware of every module, linked with more memory than the pedal has, for every module's size"""
    os.makedirs(BUILD, exist_ok=True)
    out = os.path.join(BUILD, 'fw')
    os.makedirs(out, exist_ok=True)
    ld = open(os.path.join(FIRMWARE, 'STM32H7B0VBTX_FLASH.ld'), encoding='utf-8').read()
    big = os.path.join(BUILD, 'flash_sizing.ld')
    with open(big, 'w', encoding='utf-8', newline='\n') as f:
        ld = re.sub(r'(FLASH \(rx\)\s*: ORIGIN = 0x08000000, LENGTH =) 128K', r'\1 15M', ld)
        f.write(re.sub(r'(RAM \(xrw\)\s*: ORIGIN = 0x24000000, LENGTH =) 1024K', r'\1 180M', ld))
    rel = lambda p: os.path.relpath(p, FIRMWARE).replace('\\', '/')
    log('building a firmware of every module, to size each...')
    r = subprocess.run(['make', '-j8', 'CHAIN=all_modules', 'CHAIN_DIR=' + rel(BUILD), 'OUT=' + rel(out),
                        'LDSCRIPT=' + rel(big)], cwd=FIRMWARE, capture_output=True, text=True, encoding='utf-8',
                       errors='replace')
    if r.returncode:
        raise RuntimeError('flash sizing build failed:\n' + (r.stdout + r.stderr)[-3000:])
    store_flash(os.path.join(out, 'pedal.map'), mods)
    return store_ram(os.path.join(out, 'pedal.elf'), mods)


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
    ap.add_argument('--sizes', action='store_true', help='only size the modules, in flash and RAM')
    a = ap.parse_args()
    if a.sizes:
        mods = all_modules()
        write_all_modules(mods)
        measure_flash(mods)
        return
    show(load() if a.show else measure_pc())


if __name__ == '__main__':
    main()
