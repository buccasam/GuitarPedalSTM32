"""Tests every effect on a real pedal: flashes each in turn, in a chain of its own, and sees how it runs.

For each effect: build a firmware with just it (one that doesn't fit is reported with how much it needs, and skipped),
flash it through the ST-LINK, then over the ST-LINK's serial port:
  - the pedal answers after starting up
  - it's switched on at its defaults, and the pedal still answers, with the CPU load it then has
  - `bench fx`: what it costs at its worst settings, exactly, kept in cpu.json's figures with --store

    python tools/bench/hwtest.py COM5 [--only REGEX] [--out results.json] [--store] [--audio NAME [--channel 2]]

With --audio NAME (part of the audio interface's name), and the interface's output wired to the pedal's input and the
pedal's output to the interface's input --channel, it also plays a few plucked notes through each effect, and compares what
comes back with the same effect run on the PC: how loud each octave is, within 3 dB, allowing for the levels the cables and
knobs make (measured first, with Rectifier). Build loopback.c once for it (the command is at its top).

The pedal is left with the last effect tested: flash your own chain again after. Windows only (its serial port).
"""
import argparse
import array
import ctypes
import json
import math
import os
import random
import re
import subprocess
import sys
import time
from ctypes import wintypes

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'web'))
import bench  # noqa: E402
import serve  # noqa: E402  (puts Git's Unix tools on PATH too)

BUILD = os.path.join(HERE, 'build', 'hwtest')
LOOPBACK = os.path.join(HERE, 'build', 'loopback' + bench.EXE)
FLASH_BYTES, RAM_BYTES = bench.FLASH_BYTES, bench.RAM_BYTES
CHAIN = '''// Written by tools/bench/hwtest.py
#include "app/Chain.h"
#include "%(header)s"

const char *const kChainName = "hwtest";
CHAIN_ENVELOPE(default);
const char *const kChainSetup[] = {%(setup)snullptr};

static %(cls)s fx("fx");
static Module *const kModules[] = {&fx};

Module *const *Chain_Modules(size_t &count)
{
    count = 1;
    return kModules;
}

void Chain_Process(float *buf, size_t frames) { fx.%(run)s(buf, frames); }
'''


class Serial:
    """The little of a serial port this needs, so there's nothing to install"""

    class Timeouts(ctypes.Structure):
        _fields_ = [(n, wintypes.DWORD) for n in ('interval', 'readMult', 'readConst', 'writeMult', 'writeConst')]

    def __init__(self, port):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k.CreateFileW.restype = wintypes.HANDLE
        for f in ('ReadFile', 'WriteFile'):
            getattr(self.k, f).argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD, ctypes.c_void_p, ctypes.c_void_p]
        self.h = wintypes.HANDLE(self.k.CreateFileW('\\\\.\\' + port, 0xC0000000, 0, None, 3, 0, None))
        if self.h.value in (None, wintypes.HANDLE(-1).value):
            raise OSError('%s is missing or in use (the web app connected to the pedal?)' % port)
        dcb = ctypes.create_string_buffer(64)
        dcb[0] = 28  # sizeof(DCB)
        self.k.BuildCommDCBA(b'115200,n,8,1', dcb)
        self.k.SetCommState(self.h, dcb)
        self.k.SetCommTimeouts(self.h, ctypes.byref(self.Timeouts(0xFFFFFFFF, 0, 0, 0, 1000)))  # Reads don't wait

    def read(self):
        buf, n = ctypes.create_string_buffer(4096), wintypes.DWORD()
        self.k.ReadFile(self.h, buf, 4096, ctypes.byref(n), None)
        return buf.raw[:n.value].decode('latin-1')

    def command(self, line, timeout=3.0, end=r'^ok\s*$'):
        """Sends a line, returns what comes back up to `end`, or None when that doesn't come in time"""
        self.read()
        data, n = (line + '\n').encode(), wintypes.DWORD()
        self.k.WriteFile(self.h, data, len(data), ctypes.byref(n), None)
        text, start = '', time.time()
        while time.time() - start < timeout:
            text += self.read()
            if re.search(end, text, re.M) or re.search(r'^err', text, re.M):
                return text
            time.sleep(0.01)
        return None


def build(module):
    """{'flash', 'ram', 'fits', 'elf'}, or {'error'}"""
    os.makedirs(BUILD, exist_ok=True)
    for old in ('chain/hwtest.cpp.o', 'pedal.elf'):  # Built within the same second as the last, make thinks it's up to date
        if os.path.exists(os.path.join(BUILD, old)):
            os.remove(os.path.join(BUILD, old))
    effect = module['kind'] == 'effect'
    with open(os.path.join(BUILD, 'hwtest.cpp'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(CHAIN % {'header': module['header'], 'cls': module['cls'], 'run': 'Run' if effect else 'Process',
                         'setup': '"set fx.on 0", ' if effect else ''})
    rel = os.path.relpath(BUILD, bench.FIRMWARE).replace('\\', '/')
    r = subprocess.run(['make', '-j16', 'CHAIN=hwtest', 'CHAIN_DIR=' + rel, 'OUT=' + rel], cwd=bench.FIRMWARE,
                       capture_output=True, text=True, encoding='utf-8', errors='replace')
    log = r.stdout + r.stderr
    over = {k: int(n) for k, n in re.findall(r"region `(\w+)' overflowed by (\d+) bytes", log)}
    if r.returncode and not over:
        return {'error': '\n'.join([l for l in log.splitlines() if 'error' in l][:5] or log.splitlines()[-5:])}
    if over:
        return {'fits': False, 'flash': FLASH_BYTES + over['FLASH'] if 'FLASH' in over else None,
                'ram': RAM_BYTES + over['RAM'] if 'RAM' in over else None}
    size = re.findall(r'^\s*(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+\w+\s+\S*pedal\.elf', log, re.M)[-1]
    return {'fits': True, 'flash': int(size[0]) + int(size[1]), 'ram': int(size[1]) + int(size[2]),
            'elf': os.path.join(BUILD, 'pedal.elf').replace('\\', '/')}


class Failed(Exception):
    pass


def start(elf, port):
    """Flashes it and waits until it answers"""
    r = subprocess.run(['openocd', '-f', 'interface/stlink.cfg', '-f', 'target/stm32h7x.cfg', '-c',
                        'program {%s} verify reset exit' % elf], capture_output=True, text=True, errors='replace', timeout=120)
    if 'Verified OK' not in r.stderr + r.stdout:
        raise Failed('flash failed: ' + (r.stderr + r.stdout)[-800:])
    for _ in range(10):
        time.sleep(0.3)
        if port.command('cpu', 0.5):
            return
    raise Failed('no answer after starting')


def percent(cycles):
    return round(100.0 * cycles / bench.PEDAL_HZ, 2)


CALIBRATE = 'Rectifier'  # The effect that finds the levels


class NotQuiet(Exception):
    pass


class Audio:
    """Plays notes through the pedal and compares what comes back with the PC's version of the same effect"""

    def __init__(self, device, channel, patience, mods):
        os.makedirs(BUILD, exist_ok=True)
        self.device, self.channel, self.patience = device, str(channel), patience
        self.index = {m['cls']: 'm%d' % i for i, m in enumerate(mods)}
        bench.list_modules(mods)  # Builds the PC's version of them all
        self.notes = self.pluck()
        self.save('notes', self.notes)
        self.into = self.through = None  # Gains: interface to the pedal's converter, and all the way round

    def path(self, name):
        return os.path.join(BUILD, name + '.f32')

    def save(self, name, samples):
        with open(self.path(name), 'wb') as f:
            array.array('f', samples).tofile(f)

    @staticmethod
    def pluck(peak=0.2, rate=48000, seconds=4.5):
        """Three notes, then a chord (Karplus-Strong strings)"""
        rnd, out = random.Random(1), [0.0] * int(seconds * rate)
        for start, hz, level, length in ((.1, 110, 1, .9), (1, 196, 1, .6), (1.6, 330, .8, .6), (2.2, 110, .45, 1.6),
                                         (2.2, 164.8, .45, 1.6), (2.2, 220, .45, 1.6), (2.2, 277.2, .45, 1.6)):
            line = [rnd.uniform(-1, 1) for _ in range(int(rate / hz))]
            for _ in range(3):
                line = [(v + line[i - 1]) / 2 for i, v in enumerate(line)]
            top, n = max(map(abs, line)), int(length * rate)
            for i in range(n):
                k = i % len(line)
                v = line[k]
                line[k] = 0.498 * (v + line[(k + 1) % len(line)])
                out[int(start * rate) + i] += level * v / top * min(1.0, (n - i) / 480)
        top = max(map(abs, out))
        return [0.0] * rate + [v * peak / top for v in out]  # The streams settle in the first second

    def record(self):
        """Plays the notes when the PC is quiet: what else it plays goes to the pedal too"""
        for _ in range(5):
            if subprocess.run([LOOPBACK, 'quiet', self.device, str(self.patience)]).returncode:
                break
            subprocess.run([LOOPBACK, self.device, self.path('notes'), self.path('back')], check=True, timeout=30)
            if not subprocess.run([LOOPBACK, 'quiet', self.device, '0.2']).returncode:
                return
        raise NotQuiet('the PC is playing something else')

    def compare(self, reference):
        r = subprocess.run([LOOPBACK, 'compare', self.path('back'), self.channel, self.path(reference)], capture_output=True,
                           text=True, check=True, timeout=60).stdout
        corr, rec, ref = map(float, re.search(r'corr (\S+) rec (\S+) ref (\S+)', r).groups())
        return corr, rec, ref, {int(h): float(d) for h, d in re.findall(r' (\d+):([+-][\d.]+)', r)}

    def on_pc(self, cls, gain):
        self.save('in', [gain * v for v in self.notes])
        exe = os.path.join(bench.BUILD, 'bench-all' + bench.EXE)
        subprocess.run([exe, '--play', self.index[cls], self.path('in'), self.path('pc')], check=True, timeout=60)

    def calibrate(self, port):
        """With Rectifier in the pedal: off, for the gain all the way round, and on, as how much it takes away says how
        loud the notes reach it (its gain changes with the level, about 1 dB for each dB)"""
        port.command('set fx.on 0', 1.0)
        time.sleep(0.2)
        self.record()
        corr, rec, ref, _ = self.compare('notes')
        if abs(corr) < 0.8:
            raise RuntimeError('what comes back from the pedal is not what was played (correlation %.2f)' % corr)
        self.through = 10 ** ((rec - ref) / 20)
        port.command('set fx.on 1', 1.0)
        time.sleep(0.2)
        self.record()

        def off(db):  # How much louder the pedal's is than the PC's, if the notes reach it at this gain
            self.on_pc(CALIBRATE, 10 ** (db / 20))
            _, rec, ref, _ = self.compare('pc')
            return rec - ref - 20 * math.log10(self.through) + db

        low, high = -45.0, 15.0
        if not off(low) * off(high) < 0:
            raise RuntimeError('no level explains what the pedal did to the notes')
        rising = off(high) > off(low)
        for _ in range(9):
            middle = (low + high) / 2
            low, high = (low, middle) if (off(middle) > 0) == rising else (middle, high)
        self.into = 10 ** ((low + high) / 40)
        return 'all the way round %.1f dB, into the pedal %.1f dB' % (
            20 * math.log10(self.through), 20 * math.log10(self.into))

    def check(self, cls):
        self.record()
        self.on_pc(cls, self.into)
        corr, rec, ref, bands = self.compare('pc')
        expect = 20 * math.log10(self.through / self.into)
        bands = {h: round(d - expect, 1) for h, d in bands.items()}
        return {'corr': corr, 'level': round(rec - ref - expect, 1), 'bands': bands,
                'same': bool(bands) and all(abs(d) <= 3.0 for d in bands.values())}


def test(module, port, audio=None):
    out = build(module)
    if not out.get('fits'):
        out['result'] = 'build failed' if 'error' in out else 'does not fit'
        return out
    elf = out.pop('elf')
    start(elf, port)
    if module['kind'] == 'effect':
        # First at its defaults, as new: the timing after leaves it at settings a slow compressor takes a while to forget
        port.command('set fx.on 1', 1.0)
        time.sleep(0.5)
        port.command('cpu', 1.0)  # Counts from here
        time.sleep(1.0)
        m = re.search(r'average ([\d.]+)% peak ([\d.]+)%', port.command('cpu', 2.0) or '')
        if m:
            out['cpu'], out['peak'] = float(m.group(1)), float(m.group(2))
        if not m:
            out['result'] = 'too slow: stops answering when on'
            start(elf, port)
        elif out['peak'] >= 100:
            out['result'] = 'too slow at its defaults'
        elif audio:
            try:
                if module['cls'] == CALIBRATE:
                    out['calibrated'] = audio.calibrate(port)
                if audio.into:
                    out['audio'] = audio.check(module['cls'])
            except NotQuiet as e:
                out['error'] = str(e)
    text = port.command('bench fx', 60.0)
    if text is None:
        return dict(out, result='stopped answering in bench fx')
    measured = bench.parse(text)
    if 'fx' in measured['fx']:
        out['cycles'], out['worst'] = measured['fx']['fx']
        out['cpuWorst'] = percent(out['cycles'])
    out['base'] = measured.get('base')
    return dict({'result': 'ok'}, **out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port', help="the ST-LINK's serial port, e.g. COM5")
    ap.add_argument('--only', default='.', help='test the classes this regular expression finds')
    ap.add_argument('--out', default=os.path.join(HERE, 'build', 'hwtest.json'), help='results, added to')
    ap.add_argument('--store', action='store_true', help='keep the CPU figures in cpu.json')
    ap.add_argument('--audio', help="play notes through each effect too: part of the audio interface's name")
    ap.add_argument('--channel', type=int, default=2, help="the interface's input the pedal's output is on")
    ap.add_argument('--patience', type=float, default=60, help='seconds to wait for the PC to be quiet, each time')
    a = ap.parse_args()
    results = json.load(open(a.out, encoding='utf-8')) if os.path.exists(a.out) else {}
    port = Serial(a.port)
    mods = serve.modules()
    audio = Audio(a.audio, a.channel, a.patience, mods) if a.audio else None
    chosen = [m for m in mods if m['kind'] != 'mixer' and re.search(a.only, m['cls'])]
    if audio:  # It's what finds the levels, so it goes first
        chosen = [m for m in mods if m['cls'] == CALIBRATE] + [m for m in chosen if m['cls'] != CALIBRATE]
    for m in chosen:
        try:
            r = test(m, port, audio)
        except subprocess.TimeoutExpired as e:
            r = {'result': 'failed', 'error': 'took too long: ' + str(e.cmd[0])}
        except Failed as e:
            r = {'result': 'failed', 'error': str(e)}
        results[m['cls']] = r
        print('%-22s %-34s cpu %s%% (worst %s%%)  flash %s  ram %s %s' % (
            m['cls'], r['result'], r.get('cpu', '-'), r.get('cpuWorst', '-'), r.get('flash') or '-', r.get('ram') or '-',
            r.get('error', '')), flush=True)
        if r.get('calibrated'):
            print('    levels: ' + r['calibrated'], flush=True)
        if 'audio' in r:
            print('    sound: %(level)+.1f dB, correlation %(corr).2f, by octave %(bands)s' % r['audio'] +
                  ('' if r['audio']['same'] else '  DIFFERENT' if r['audio']['bands'] else '  too quiet to compare'), flush=True)
        with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(results, f, indent=1, sort_keys=True)
        if a.store and 'cycles' in r:
            bench.store_pedal('hwtest', r.get('base'), {m['cls']: (r['cycles'], r['worst'])})


if __name__ == '__main__':
    main()
