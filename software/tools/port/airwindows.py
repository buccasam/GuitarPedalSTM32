"""Ports Airwindows plugins: copies their sources (unchanged) into deps/airwindows and writes the pedal's wrappers.

    git clone --depth 1 https://github.com/airwindows/airwindows.git <somewhere>
    python software/tools/port/airwindows.py <somewhere>

To add a plugin: a line in PLUGINS below, then run this again. Each wrapper (pedal/effects/airwindows/Aw<Plugin>.h and
.cpp) takes its parameters' names, defaults and choices from the plugin's own source. See effects/airwindows/Begin.h for how the
sources run on the pedal. Don't edit the wrappers: the next run replaces them.
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(SOFTWARE, 'pedal', 'effects', 'airwindows')
DEPS = os.path.join(SOFTWARE, 'deps', 'airwindows')

# plugin: (groups, what it does)
PLUGINS = {
    # Drive
    'Density2': ('Drive', 'smooth analogue-style saturation that thickens, or thins out when turned down'),
    'Drive': ('Drive', 'a plain, punchy overdrive with a highpass before it'),
    'Distortion': ('Drive', 'five clipping shapes, from soft to savage, in one box'),
    'HardVacuum': ('Drive', 'tube-like distortion in stages, with warmth and aura controls'),
    'Fracture2': ('Drive', 'a wave-folding distortion that breaks up instead of flattening'),
    'Tube2': ('Drive, Tape & Lo-Fi', 'tube warmth: gentle, asymmetric saturation'),
    'Mojo': ('Drive', 'a saturation that adds bulk before it clips'),
    'Dirt': ('Drive', 'a raw, gritty distortion with voicing controls'),
    'BassDrive': ('Drive', 'a bass preamp drive: presence, highs, mids, lows and drive'),
    'Edge': ('Drive', 'an extreme, bright distortion for harsh leads'),
    'PurestDrive': ('Drive', 'a very clean saturation that only works on the peaks'),
    'Spiral2': ('Drive', 'smooth sine-based saturation with a highpass and presence'),
    # Amps and cabs
    'FireAmp': ('Amp & Cab', 'a high-gain amp and cab, tight and modern'),
    'GrindAmp': ('Amp & Cab', 'a metal rhythm amp and cab'),
    'BigAmp': ('Amp & Cab', 'a big, open classic-rock amp and cab'),
    'MidAmp': ('Amp & Cab', 'a mid-forward crunch amp and cab'),
    'LilAmp': ('Amp & Cab', 'a small combo amp, breaking up'),
    'LeadAmp': ('Amp & Cab', 'a singing lead amp and cab'),
    'BassAmp': ('Amp & Cab', 'a bass amp with a subharmonic'),
    'Cabs2': ('Amp & Cab', 'a speaker cabinet, several types, without impulse responses'),
    'PowerSag2': ('Amp & Cab, Dynamics', "a power supply's sag: the sound collapses under load"),
    'GuitarConditioner': ('EQ & Filters, Drive', 'tightens and brightens a guitar ahead of a distortion'),
    # Tape and lo-fi
    'ToTape8': ('Tape & Lo-Fi', 'a full tape machine: saturation, head bump, flutter, Dubly'),
    'IronOxide5': ('Tape & Lo-Fi, Drive', 'mid-focused tape saturation with tape speed and flutter'),
    'ChromeOxide': ('Tape & Lo-Fi', 'bright, hissy chrome cassette tape'),
    'TapeHack': ('Tape & Lo-Fi, Drive', "just the sound of tape's saturation, cheaply"),
    'ToVinyl4': ('Tape & Lo-Fi', "a record-cutting lathe's limits: side highs and groove wear"),
    'GrooveWear': ('Tape & Lo-Fi', 'the dulled highs of a worn record'),
    'DeRez3': ('Tape & Lo-Fi', 'sample rate and bit depth reduction that glides smoothly'),
    'BitGlitter': ('Tape & Lo-Fi', 'an old sampler: grainy, glittering bit reduction'),
    'CrunchyGrooveWear': ('Tape & Lo-Fi', 'groove wear with the crunch left in'),
    'DustBunny': ('Tape & Lo-Fi', 'a lint-clogged, broken digital distortion'),
    'Texturize': ('Tape & Lo-Fi', 'adds a noise texture that follows the sound'),
    'Flutter2': ('Modulation, Tape & Lo-Fi', "tape flutter: the pitch wobble of a worn transport"),
    # Dynamics
    'Pressure5': ('Dynamics', 'a punchy compressor with a clipper after it'),
    'ButterComp2': ('Dynamics', 'a very soft, rich compressor'),
    'Pop2': ('Dynamics', 'an over-the-top compressor that makes notes pop'),
    'Logical4': ('Dynamics', 'a classic bus compressor'),
    'VariMu': ('Dynamics', 'a tube-style compressor that squeezes harder as it gets louder'),
    'Surge': ('Dynamics', 'a compressor with a surging, breathing release'),
    'Compresaturator': ('Dynamics, Drive', 'compression and saturation made of the same thing'),
    'SoftGate': ('Dynamics', 'a noise gate that fades to dark instead of switching'),
    'Gatelope': ('Dynamics', 'a gate that closes as a filter, highs and lows at their own speeds'),
    'Swell': ('Dynamics, Ambient', 'removes the pick: every note swells in'),
    # EQ and filters
    'Capacitor2': ('EQ & Filters', 'capacitor-style low and high cut that react to the sound'),
    'ToneSlant': ('EQ & Filters', 'tilts the whole tone, darker or brighter'),
    'Baxandall2': ('EQ & Filters', 'wide, gentle bass and treble'),
    'Holt2': ('EQ & Filters', 'a resonant lowpass with a huge low end'),
    'ZLowpass2': ('EQ & Filters', "a sampler's gritty analogue lowpass"),
    'ZBandpass2': ('EQ & Filters', "a sampler's gritty analogue bandpass"),
    'ZNotch2': ('EQ & Filters', "a sampler's gritty analogue notch"),
    'ResEQ2': ('EQ & Filters', 'a resonant mid boost, for a cocked-wah tone'),
    'Weight': ('EQ & Filters', 'a focused boost of the very lowest notes'),
    'Air3': ('EQ & Filters', 'adds an airy top end'),
    # Modulation
    'Chorus': ('Modulation', 'a clean, simple chorus'),
    'ChorusEnsemble': ('Modulation', 'a chorus with several voices'),
    'Ensemble': ('Modulation', 'a string-machine ensemble of many voices'),
    'Vibrato': ('Modulation', 'pitch vibrato, with FM of its own speed'),
    'Tremolo': ('Modulation', "a tremolo that gates the sound's density, not only its level"),
    'TremoSquare': ('Modulation, Rhythm & Loop', 'a square tremolo that switches at zero crossings: no clicks'),
    'RingModulator': ('Modulation', 'a ring modulator, with a soar control for quiet sounds'),
    'GalacticVibe': ('Modulation', 'the slow, deep vibrato inside Galactic, on its own'),
    'StarChild2': ('Ambient, Delay, Reverb', 'a strange, digital echo-reverb from early hardware'),
    # Pitch
    'GlitchShifter': ('Pitch', 'a pitch shifter that glitches on purpose'),
    'PitchNasty': ('Pitch, Tape & Lo-Fi', 'a crude, dirty pitch shifter'),
    'Gringer': ('Pitch, Drive', 'a Green Ringer-style octave-up fuzz'),
    # Delay
    'TapeDelay2': ('Delay, Tape & Lo-Fi', 'a tape echo with a resonant filter in its repeats'),
    'PitchDelay': ('Delay, Pitch', 'a tape delay whose repeats shift in pitch'),
    'PurestEcho': ('Delay', 'four clean echo taps, nothing added'),
    'Doublelay': ('Delay', 'two detuned delays: doubling and slapback'),
    'ADT': ('Delay, Modulation', 'artificial double tracking, as on tape'),
    'Melt': ('Delay, Ambient', 'a smear of delays that melts the sound'),
    # Reverb
    'Galactic3': ('Reverb, Ambient', 'a vast, shimmering pad reverb for endless sustain'),
    'Infinity2': ('Reverb, Ambient', 'a reverb that can sustain for ever'),
    'Verbity2': ('Reverb', 'a deep, natural hall'),
    'MatrixVerb': ('Reverb', 'a flexible reverb, from rooms to huge spaces'),
    'Chamber2': ('Reverb', "an echo chamber tuned by the golden ratio"),
    'PocketVerbs': ('Reverb', 'six small reverbs, from a chamber to a gate'),
    'NonlinearSpace': ('Reverb', 'a reverb whose decay depends on how loud it is'),
    'Reverb': ('Reverb', 'a simple, good all-round reverb'),
    'MV2': ('Reverb', 'a dense, bright early-digital reverb'),
    'VerbTiny': ('Reverb', 'a tiny, efficient room'),
    'ClearCoat': ('Reverb', 'a bright, short ambience with sixteen spaces'),
    'BrightAmbience3': ('Reverb, Ambient', 'a bright wash of prime-number echoes'),
    'kPlateA': ('Reverb', 'a classic plate, the A of four'),
    'kPlate140': ('Reverb', 'an EMT 140 style plate'),
    'kGuitarHall2': ('Reverb', 'a hall made for electric guitar'),
    'kCathedral5': ('Reverb, Ambient', 'an enormous cathedral'),
    'kCosmos': ('Reverb, Ambient', 'an endless space reverb'),
}

# The name when the plugin's own isn't clear enough
NAMES = {'kPlateA': 'Plate A', 'kPlate140': 'Plate 140', 'kGuitarHall2': 'Guitar Hall', 'kCathedral5': 'Cathedral', 'kCosmos': 'Cosmos'}

# Defaults that suit a guitar where the plugin's own don't: {plugin: {parameter id: value}}
DEFAULTS = {
    'ADT': {'alevel': 0.8, 'output': 0.4},
    'BitGlitter': {'glitter': 0.4},
    'ButterComp2': {'compress': 1, 'output': 0.4},
    'Cabs2': {'lowpass': 0.6, 'hipass': 0.3},
    'Capacitor2': {'lowpass': 0.7, 'highpass': 0.1, 'nonlin': 0.5},
    'ChromeOxide': {'intense': 1, 'bias': 0.3},
    'Compresaturator': {'drive': 1, 'output': 0.5},
    'CrunchyGrooveWear': {'freq': 0.6},
    'DeRez3': {'rate': 0.5, 'rez': 0.3},
    'Density2': {'density': 0.65, 'output': 0.2},
    'Distortion': {'input': 1, 'mode': 4, 'output': 0.2},
    'Drive': {'drive': 0.9, 'outlevel': 0.15},
    'DustBunny': {'bunny': 0.7},
    'Edge': {'gain': 0.4, 'output': 0.1},
    'Fracture2': {'drive': 0.3, 'fractre': 0.3, 'output': 0.2},
    'GalacticVibe': {'drift': 0.15},
    'GrooveWear': {'wear': 0.7},
    'HardVacuum': {'drive': 1, 'warmth': 0.5, 'aura': 0.5, 'output': 0.3},
    'Holt2': {'freq': 0.5},
    'Logical4': {'threshold': 0.3, 'ratio': 0.5, 'makeupgn': 0.6},
    'Mojo': {'input': 0.8},
    'PowerSag2': {'range': 0.4, 'invwet': 1},
    'Pressure5': {'pressre': 0.65, 'output': 0.4},
    'PurestDrive': {'drive': 1},
    'ResEQ2': {'mboost': 0.6},
    'RingModulator': {'drywet': 0.5},
    'SoftGate': {'thresh': 0.3},  # Its own dulls a guitar's quieter notes
    'Spiral2': {'input': 1, 'output': 0.3},
    'Surge': {'surge': 1},
    'Swell': {'thresh': 0.05},  # Its own only opens for notes over -8 dBFS, and stays shut for most of each cycle
    'TapeHack': {'input': 0.8, 'output': 0.2},
    'ToneSlant': {'voicing': 0.4},
    'Tube2': {'input': 0.8, 'tube': 1},
    'VariMu': {'intensty': 0.7},
    'Vibrato': {'depth': 0.5},
    'Weight': {'weight': 0.5},
    'ZLowpass2': {'freq': 0.35, 'output': 0.5},
}


def read(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


def write(path, text):
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def spaced(name):
    """HardVacuum -> Hard Vacuum, ToTape8 -> To Tape 8"""
    return re.sub(r'(?<=[a-z])(?=[A-Z0-9])|(?<=[A-Z])(?=[A-Z][a-z])', ' ', name)


def body(text, signature):
    """The text between a function's braces"""
    i = text.index('{', re.search(signature, text).end() - 1)
    depth, j = 0, i
    while True:
        depth += {'{': 1, '}': -1}.get(text[j], 0)
        j += 1
        if depth == 0:
            return text[i + 1:j - 1]


def cases(text):
    """A switch on kParamA.. -> {letter: that case's text}"""
    parts = re.split(r'case\s+kParam([A-Z])\s*:', text)
    return dict(zip(parts[1::2], parts[2::2]))


def parameters(plugin, cpp):
    """[(id, name, default, labels or None)] in order"""
    cpp = re.sub(r'/\*.*?\*/', '', cpp, flags=re.S)  # The plugins' template has an example choice, commented out
    ctor = body(cpp, r'%s::%s\s*\([^)]*\)\s*:[^{]*\{' % (plugin, plugin))
    names = cases(body(cpp, r'void\s+%s::getParameterName\s*\([^)]*\)\s*\{' % plugin))
    shown = cases(body(cpp, r'void\s+%s::getParameterDisplay\s*\([^)]*\)\s*\{' % plugin))
    out, used = [], set()
    for letter in sorted(names):
        name = re.search(r'"([^"]*)"', names[letter]).group(1).strip() or letter
        m = re.search(r'(?<![\w.])%s\s*=\s*([-\d.]+)' % letter, ctor)
        default = float(m.group(1)) if m else 0.5
        labels = None
        sw = re.search(r'switch\s*\(\s*\(VstInt32\)\s*\(\s*%s\s*\*\s*([\d.]+)' % letter, shown.get(letter, ''))
        if sw:
            n = int(float(sw.group(1)) + 0.01)
            found = dict((int(a), b.strip()) for a, b in re.findall(r'case\s+(\d+)\s*:[^"]*"([^"]*)"', shown[letter]))
            if n >= 2 and all(i in found for i in range(n)):
                labels = [found[i] for i in range(n)]
                default = min(n - 1, int(default * float(sw.group(1))))
        ident = re.sub(r'[^a-z0-9]', '', name.lower()) or letter.lower()
        if ident in ('on', 'mix') or ident in used or not ident[0].isalpha():  # Every effect has an on and a mix
            ident = 'p' + letter.lower()
        used.add(ident)
        default = DEFAULTS.get(plugin, {}).get(ident, default)
        out.append((ident, name, default, labels))
    return out


def wrapper(plugin, groups, about, params):
    cls = 'Aw' + plugin[:1].upper() + plugin[1:]
    name = NAMES.get(plugin) or spaced(plugin)
    listed = '\n'.join('//   %-9s %s' % (i, n if not l else '%s: %s' % (n, ', '.join(l))) for i, n, _, l in params)
    h = f'''// {name}: {about}.
//
// Name: {name} (Airwindows)
// Groups: {groups}
// Source: Airwindows
// Upstream: https://github.com/airwindows/airwindows ({plugin})
// License: MIT
//
// Parameters (0..1 unless listed), as the plugin names them:
{listed}
//
// Written by tools/port/airwindows.py: change that, not this. How it runs: effects/airwindows/Adapter.h
#pragma once

#include <cstddef>

#include "lib/Module.h"

class {cls} : public Effect {{
public:
    explicit {cls}(const char *name);

    const ParamDesc *Params(size_t &count) const override;
    void Init(float sampleRate) override;
    void Update(const float *params, const Context &ctx) override;

protected:
    void Process(float *buf, size_t frames) override;

private:
    alignas(8) unsigned char plugin_[@SIZE@];  // The plugin itself, made by Init()
}};
'''
    labels = ''.join('const char *const k%sLabels[] = {%s};\n' % (i.capitalize(), ', '.join('"%s"' % x for x in l))
                     for i, _, _, l in params if l)
    rows = ''
    for i, n, d, l in params:
        if l:
            rows += '    {"%s", "%s", 0.0f, %d.0f, %d.0f, "", Curve::Stepped, k%sLabels},\n' % (i, n, len(l) - 1, d, i.capitalize())
        else:
            rows += '    {"%s", "%s", 0.0f, 1.0f, %sf, "", Curve::Linear},\n' % (i, n, repr(float(d)))
    cpp = f'''// Written by tools/port/airwindows.py: change that, not this.
#include "effects/airwindows/{cls}.h"

#include "effects/airwindows/Begin.h"
namespace airwindows::{plugin}_ {{
#include "airwindows/src/{plugin}/{plugin}.h"
#include "airwindows/src/{plugin}/{plugin}.cpp"
#include "airwindows/src/{plugin}/{plugin}Proc.cpp"
}}
#include "effects/airwindows/End.h"

#include "effects/airwindows/Adapter.h"

namespace {{

using Plugin = airwindows::{plugin}_::{plugin};

{labels}const ParamDesc kParams[] = {{
{rows}}};
const unsigned char kSteps[] = {{{', '.join(str(len(l)) if l else '0' for _, _, _, l in params)}}};
constexpr size_t kCount = sizeof(kParams) / sizeof(kParams[0]);

}}  // namespace

{cls}::{cls}(const char *name) : Effect(name)
{{
    static_assert(sizeof(Plugin) <= sizeof(plugin_), "run tools/port/airwindows.py again");
}}

const ParamDesc *{cls}::Params(size_t &count) const
{{
    count = kCount;
    return kParams;
}}

void {cls}::Init(float sampleRate) {{ AirwindowsInit<Plugin>(plugin_, sampleRate); }}

void {cls}::Update(const float *p, const Context &) {{ AirwindowsUpdate<Plugin>(plugin_, p, kSteps, kCount); }}

void {cls}::Process(float *buf, size_t frames) {{ AirwindowsProcess<Plugin>(plugin_, buf, frames); }}
'''
    return cls, h, cpp


def sizes(plugins):
    """Each plugin's size in bytes, asked of the PC's compiler: the bigger of PC and pedal (pointers, longs)"""
    src = '#include <cstdio>\n'
    for p in plugins:
        # Some plugins share an include guard: fine in their own wrappers, not here
        guard = re.search(r'#ifndef\s+(\w+)', read(os.path.join(DEPS, 'src', p, p + '.h'))).group(1)
        src += '#undef %s\n' % guard
        src += ('#include "effects/airwindows/Begin.h"\nnamespace airwindows::%s_ {\n#include "airwindows/src/%s/%s.h"\n}\n'
                '#include "effects/airwindows/End.h"\n') % (p, p, p)
    src += 'int main() {\n' + ''.join('printf("%%s %%zu\\n", "%s", sizeof(airwindows::%s_::%s));\n' % (p, p, p) for p in plugins) + '}\n'
    tmp = os.path.join(HERE, 'build')
    os.makedirs(tmp, exist_ok=True)
    cpp, exe = os.path.join(tmp, 'sizes.cpp'), os.path.join(tmp, 'sizes.exe')
    write(cpp, src)
    subprocess.run(['g++', '-std=gnu++20', '-w', '-I' + os.path.join(SOFTWARE, 'pedal'), '-I' + os.path.join(SOFTWARE, 'deps'),
                    cpp, '-o', exe], check=True)
    out = subprocess.run([exe], check=True, capture_output=True, text=True).stdout
    return {a: int(b) for a, b in (l.split() for l in out.splitlines())}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    up = sys.argv[1]
    src = os.path.join(up, 'plugins', 'LinuxVST', 'src')
    shutil.rmtree(os.path.join(DEPS, 'src'), ignore_errors=True)
    for p in PLUGINS:
        os.makedirs(os.path.join(DEPS, 'src', p), exist_ok=True)
        for f in (p + '.h', p + '.cpp', p + 'Proc.cpp'):
            shutil.copyfile(os.path.join(src, p, f), os.path.join(DEPS, 'src', p, f))
    shutil.copyfile(os.path.join(up, 'LICENSE'), os.path.join(DEPS, 'LICENSE'))
    rev = subprocess.run(['git', '-C', up, 'rev-parse', 'HEAD'], capture_output=True, text=True).stdout.strip()
    write(os.path.join(DEPS, 'README.md'), f'''# Airwindows

The sources of {len(PLUGINS)} [Airwindows](https://github.com/airwindows/airwindows) plugins by Chris Johnson (MIT license, see
LICENSE), unchanged, from `plugins/LinuxVST/src` at commit `{rev}`.

Copied here, not a submodule, as the whole repository is gigabytes. `tools/port/airwindows.py` copies them and writes
their wrappers in `pedal/effects/airwindows`; add a plugin there.
''')
    for f in os.listdir(OUT):
        if f.startswith('Aw'):
            os.remove(os.path.join(OUT, f))
    size = sizes(PLUGINS)
    for p, (groups, about) in PLUGINS.items():
        params = parameters(p, read(os.path.join(DEPS, 'src', p, p + '.cpp')))
        cls, h, cpp = wrapper(p, groups, about, params)
        write(os.path.join(OUT, cls + '.h'), h.replace('@SIZE@', str(size[p])))
        write(os.path.join(OUT, cls + '.cpp'), cpp)
        print('%-22s %8d bytes  %s' % (cls, size[p], ', '.join(i + ('*' if l else '') for i, _, _, l in params)))


if __name__ == '__main__':
    main()
