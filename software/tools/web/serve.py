#!/usr/bin/env python3
"""Local helper for the web app: serves the page and does what a browser can't.

    python3 software/tools/web/serve.py [--port 8000] [--samples DIR ...]

then open http://localhost:8000 in Chrome or Edge (Web Serial needs one of them).

The page talks to the pedal itself, over Web Serial. This helper only:
  - lists, reads and writes chain files (app/chains/<name>.cpp) and envelope files (app/envelopes/<name>.cpp)
  - lists the modules a chain can use (found in the effects' headers), and what each costs on the pedal's CPU
    (tools/bench/cpu.json: measured with bench fx on the pedal, or estimated from this PC)
  - builds and flashes the firmware (make / make flash CHAIN=<name>)
  - renders audio through a chain with the PC render tool, and lists sample files (WAV, MP3, FLAC) to render
  - runs a live render for listening while you play with the settings: the render tool keeps running, the
    page asks for the next ~40 ms of audio at a time and sends its changes along with each request
  - runs the virtual pedal (tools/vpedal): the firmware app on this PC with the audio interface as its codec,
    so a guitar can be played through it. The page talks to its console as it would to the pedal's UART:
    lines in with /api/vpedal/send, lines out as server-sent events from /api/vpedal/events

It listens on 127.0.0.1 only, and uses nothing outside the Python standard library.

Hosted (--hosted): the same app as a website, for many people at once, behind a reverse proxy that does HTTPS
and logins (Web Serial only works on https:// pages, and this helper builds and runs code: never put it on the
internet without one). Each browser gets its own workspace (a cookie names it): its own chains, envelope files,
pitch presets, labels, imported samples, builds and live render, so people don't change each other's work.
What a workspace hasn't changed comes from the repository, so updating the server's checkout reaches everyone.
Things that need this computer's own hardware are off: the virtual pedal (the server's sound card), flashing
with the server's ST-LINK (the page flashes over the pedal's own serial port instead, through ST's bootloader:
js/stm32boot.js; or downloads the firmware) and measuring CPU costs on this PC (they're measured once, by
whoever runs the server: python tools/bench/bench.py).

Saving a chain, hosted, writes the file from the editor's graph on the server (js/chaingen.js, with Node.js):
the page's own C++ isn't taken. A server needs what a local build does (make, g++, the ARM toolchain the
firmware Makefile names) plus Node.js, and a reverse proxy in front (e.g. Caddy: HTTPS, logins, no buffering of
/api/live/chunk). Run it as a user of its own that can write only its build folders, cache/ and --workspaces.

    python3 software/tools/web/serve.py --hosted [--port 8000] [--workspaces DIR] [--samples DIR ...]
"""
import argparse
import collections
import glob
import hashlib
import http.cookies
import json
import os
import queue
import re
import secrets
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
SOFTWARE = os.path.normpath(os.path.join(HERE, '..', '..'))
REPO = os.path.dirname(SOFTWARE)
PEDAL = os.path.join(SOFTWARE, 'pedal')
CHAINS = os.path.join(PEDAL, 'app', 'chains')
ENVELOPES = os.path.join(PEDAL, 'app', 'envelopes')
FIRMWARE = os.path.join(SOFTWARE, 'stm32h7b0vbt6_guitar_pedal')
RENDER_DIR = os.path.join(SOFTWARE, 'tools', 'render')  # The PC render tool: built per chain, then run
EXE = '.exe' if os.name == 'nt' else ''
if os.name == 'nt':
    # Git for Windows' usr/bin first on PATH, so the Makefiles get Unix find and sh. GIT_USR_BIN overrides where
    # Git is.
    GIT_USR_BIN = os.environ.get('GIT_USR_BIN', r'C:\Program Files\Git\usr\bin')
    os.environ['PATH'] = GIT_USR_BIN + os.pathsep + os.environ.get('PATH', '')
VPEDAL_DIR = os.path.join(SOFTWARE, 'tools', 'vpedal')  # The virtual pedal: the firmware app on this PC's sound card
PITCH_PRESETS = os.path.join(SOFTWARE, 'tools', 'pitch', 'presets.json')
LABELS = os.path.join(SOFTWARE, 'tools', 'pitch', 'labels.json')  # What's played in each sample, for eval.py
SAMPLES_HOME = os.path.join(REPO, 'samples')        # The repository's own sample folder: git-ignored
IMPORTED = os.path.join(SAMPLES_HOME, 'imported')  # Files added with the Samples tab's Import  # Pitch detector settings, built in and saved
BENCH_DIR = os.path.join(SOFTWARE, 'tools', 'bench')  # What each module costs on the pedal's CPU (bench.py, cpu.json)
CACHE = os.path.join(HERE, 'cache')  # Rendered WAVs, served as /cache/...; safe to delete

GRAPH_MARK = '// graph: '  # First line of a chain made by the chain editor
NAME_RE = re.compile(r'^[a-z][a-z0-9_]{0,23}$')
GENERATORS = ['gen:pluck', 'gen:sine', 'gen:sweep', 'gen:noise', 'gen:impulse', 'gen:chords']

sample_dirs = []  # Shared sample folders (--samples): every workspace can render them
RECORDINGS = os.path.join(REPO, 'samples', 'recordings')  # The virtual pedal's recordings (Pitch tab, Live): git-ignored
make_lock = threading.Lock()  # One firmware build or flash at a time: they share the objects in its build folder
render_lock = threading.Lock()  # The same for the render tool's

HOSTED = False  # --hosted: a website for many people, a workspace each
MAX_UPLOAD = 500 * 1024 * 1024  # Sample import, per file (--hosted: --max-upload-mb)
MAX_LIVE = 6  # Live renders running at once, all workspaces together (--hosted: --max-live)
LIVE_IDLE = 60  # A live render nobody has asked audio from for this long (s) is stopped (--hosted)


def check_name(name, what='chain'):
    if not NAME_RE.match(name or ''):
        raise ValueError('%s names are lowercase letters, digits and _, starting with a letter' % what)
    return name


# ---- Workspaces: whose files ----

class Workspace:
    """Where one user's files are. Run locally there is one: the repository itself, as the helper always worked.
    Hosted, each browser has its own folder (see --workspaces): its chains, envelope files, pitch presets,
    labels, imported samples and builds. It starts empty: what it doesn't have it takes from the repository, and
    saving a stock chain or envelope file makes its own copy, so the rest still follows the server's checkout."""

    def __init__(self, root=None):
        self.root = root
        self.lock = threading.RLock()  # Its files
        self.live = None  # Its live render (LiveSession)
        self.live_lock = threading.Lock()
        self.seen = time.time()
        self.samples_cache = None
        if root is None:
            self.chains, self.envelopes = CHAINS, ENVELOPES
            self.samples_home, self.imported = SAMPLES_HOME, IMPORTED
        else:
            self.chains, self.envelopes = os.path.join(root, 'chains'), os.path.join(root, 'envelopes')
            self.samples_home = os.path.join(root, 'samples')
            self.imported = os.path.join(self.samples_home, 'imported')
            for d in (self.chains, self.envelopes, self.imported):
                os.makedirs(d, exist_ok=True)
            os.utime(root)  # When it was last used, for --expire-days

    @property
    def own(self):
        return self.root is not None

    def sample_dirs(self):
        """Where its samples are: its own imports first, then the shared folders"""
        return ([self.samples_home] if self.own else []) + sample_dirs

    # Files: its own if it has one, else the repository's
    def _names(self, folder, shared):
        names = {f[:-4] for f in os.listdir(shared) if f.endswith('.cpp')}
        if self.own:
            names |= {f[:-4] for f in os.listdir(folder) if f.endswith('.cpp')}
        return sorted(names)

    def _file(self, folder, shared, name):
        own = os.path.join(folder, name + '.cpp')
        return own if self.own and os.path.exists(own) else os.path.join(shared, name + '.cpp')

    def chain_names(self):
        return self._names(self.chains, CHAINS)

    def chain_file(self, name):
        return self._file(self.chains, CHAINS, check_name(name))

    def chain_target(self, name):
        """Where saving a chain writes it"""
        return os.path.join(self.chains, check_name(name) + '.cpp')

    def envelope_names(self):
        return self._names(self.envelopes, ENVELOPES)

    def envelope_file(self, name):
        return self._file(self.envelopes, ENVELOPES, check_name(name, 'envelope'))

    def envelope_target(self, name):
        return os.path.join(self.envelopes, check_name(name, 'envelope') + '.cpp')

    def make_args(self, tool, chain):
        """What make needs to build a chain from this workspace (tool: 'fw' or 'render'): its own output folder,
        the chain's folder, and its envelope files gathered in one folder (every one goes in each build).
        Nothing for the repository's own: the Makefiles' defaults."""
        if not self.own:
            return []
        env_dir = os.path.join(self.root, 'build', 'envelopes')
        os.makedirs(env_dir, exist_ok=True)
        with self.lock:
            want = {n + '.cpp': self.envelope_file(n) for n in self.envelope_names()}
            for f in os.listdir(env_dir):
                if f not in want:
                    os.remove(os.path.join(env_dir, f))
            for f, src in want.items():  # Copied only when changed, so make doesn't rebuild them each time
                dst = os.path.join(env_dir, f)
                with open(src, 'rb') as a:
                    data = a.read()
                if b'"set detect.' in data or re.search(rb'"set env[1-4]\.mode ', data):  # From before: migrated
                    name = f[:-len('.cpp')]
                    data = envelope_source(name, read_envelope(self, name)['lines']).encode()
                if os.path.exists(dst):
                    with open(dst, 'rb') as b:
                        if b.read() == data:
                            continue
                with open(dst, 'wb') as b:
                    b.write(data)
        return ['OUT=' + make_path(os.path.join(self.root, 'build', tool)),
                'CHAIN_DIR=' + make_path(os.path.dirname(self.chain_file(chain))), 'ENV_DIR=' + make_path(env_dir)]

    def firmware_out(self):
        return os.path.join(self.root, 'build', 'fw') if self.own else os.path.join(FIRMWARE, 'build')

    def render_exe(self, chain):
        """Builds the render tool for a chain (quick once built), returns its path"""
        if not os.path.exists(self.chain_file(chain)):
            raise ValueError('no chain %s' % chain)
        with render_lock:
            r = run(['make', '-s', '-C', RENDER_DIR, 'CHAIN=' + chain] + self.make_args('render', chain), timeout=900)
        if not r['ok']:
            raise ValueError('render tool build failed:\n' + (r['out'] + r['err'])[-2000:])
        out = os.path.join(self.root, 'build', 'render') if self.own else os.path.join(RENDER_DIR, 'build')
        return os.path.join(out, 'render-' + chain + EXE)

    def json_file(self, name):
        return os.path.join(self.root, name)


LOCAL = Workspace()  # The repository: the only workspace when not hosted
WORKSPACES = None  # --hosted: the folder of workspaces
workspaces = {}  # Folder name -> Workspace, those used since the server started
workspaces_lock = threading.Lock()
TOKEN_RE = re.compile(r'^[A-Za-z0-9_-]{32,64}$')
COOKIE = 'pedal_ws'


def workspace_for(token):
    """A browser's workspace. The folder is named from a hash of its cookie, so the cookie itself isn't on disk."""
    key = hashlib.sha256(token.encode()).hexdigest()[:32]
    with workspaces_lock:
        ws = workspaces.get(key)
        if ws is None:
            ws = workspaces[key] = Workspace(os.path.join(WORKSPACES, key))
        ws.seen = time.time()
        return ws


# ---- Chains ----

def chain_names(ws):
    return ws.chain_names()


def chain_path(ws, name):
    return ws.chain_file(name)


CHAIN_ENVELOPE_RE = re.compile(r'^\s*CHAIN_ENVELOPE\((\w+)\)', re.M)
DEFAULT_NOTE = "Default preset '%s', set from the web app"  # Comment at the top of kChainSetup
DEFAULT_RE = re.compile(r"^\s*// Default preset '(.+?)', set from the web app", re.M)


def read_chain(ws, name):
    with open(chain_path(ws, name), encoding='utf-8') as f:
        source = f.read()
    graph = None
    first = source.split('\n', 1)[0]
    if first.startswith(GRAPH_MARK):
        graph = json.loads(first[len(GRAPH_MARK):])
    m = CHAIN_ENVELOPE_RE.search(source)
    d = DEFAULT_RE.search(source)
    return {'name': name, 'source': source, 'graph': graph, 'envelope': m.group(1) if m else None,
            'preset': d.group(1) if d else None}


def write_chain(ws, name, source, overwrite):
    path = chain_path(ws, name)
    if not source.startswith(GRAPH_MARK):
        raise ValueError('only chains made by the chain editor can be written')
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            existing = f.readline()
        if not existing.startswith(GRAPH_MARK):
            raise ValueError("'%s' is a hand-written chain: save under another name" % name)
        if not overwrite:
            raise ValueError("'%s' exists" % name)
    if HOSTED:  # Not the page's C++: the server builds and runs what it writes, so it writes it itself
        source = generate_chain(name, json.loads(source.split('\n', 1)[0][len(GRAPH_MARK):]))
    with ws.lock, open(ws.chain_target(name), 'w', encoding='utf-8', newline='\n') as f:  # Keep LF on Windows too
        f.write(source)


# ---- The page's own chains: kept in the user's folder, sent to be built ----
#
# The page keeps the user's chains as files on their computer (WORKFLOW.md) and sends one here to build, render
# or play it: cache_chain makes its C++ and keeps it where builds find it. Hosted, that's the browser's
# workspace; run locally, a folder under cache/ (not the repository's chains). Names of the repository's chains
# are refused, so a user's chain never stands in for a stock one.

_user_ws = None


def user_ws():
    """Run locally: where the page's own chains are built"""
    global _user_ws
    if _user_ws is None:
        _user_ws = Workspace(os.path.join(CACHE, 'user'))
    return _user_ws


def chain_ws(ws, chain):
    """The workspace that has a chain: run locally, the page's own chains are in user_ws()"""
    if ws.own or not isinstance(chain, str) or not NAME_RE.match(chain):
        return ws
    u = user_ws()
    return u if os.path.exists(os.path.join(u.chains, chain + '.cpp')) else ws


def cache_chain(ws, name, graph, source=''):
    check_name(name)
    if os.path.exists(os.path.join(CHAINS, name + '.cpp')):
        raise ValueError("'%s' is a built-in chain's name: save yours under another" % name)
    target = ws if ws.own else user_ws()
    if HOSTED or shutil.which('node'):
        text = generate_chain(name, graph)
    elif isinstance(source, str) and source.startswith(GRAPH_MARK):  # Run locally without Node: the page's C++
        text = source
    else:
        raise ValueError('the helper needs Node.js to build your chains')
    path = target.chain_target(name)
    with target.lock:
        old = None
        if os.path.exists(path):
            with open(path, encoding='utf-8') as f:
                old = f.read()
        if old != text:  # Unchanged: left alone, so make doesn't rebuild it
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
    return {'ok': True, 'changed': old != text}


# ---- Chain files from a graph, on the server (hosted) ----
#
# Saving from the chain editor sends a whole chain file, C++ made by the page. Run locally that's your own code
# on your own PC; hosted, anyone could send any C++ to be built and run on the server. So hosted, only the
# graph is taken from what the page sends: every field checked here, the rest dropped, and the file made from
# it by the editor's own generator (js/chaingen.js, run with Node), with this server's module catalogue.

NODE_TYPES = {'input', 'output', 'effect', 'source', 'mixer', 'multiply'}
NODE_ID_RE = re.compile(r'^[A-Za-z0-9_-]{1,32}$')
MODULE_NAME_RE = re.compile(r'^[a-z][a-z0-9_]{0,11}$')  # Instance names: chaingen.js check() says the same
PITCH_RE = re.compile(r'^[a-z]+=[A-Za-z0-9.\-]+( [a-z]+=[A-Za-z0-9.\-]+)*$')
CHAINGEN_CLI = os.path.join(HERE, 'js', 'chaingen_cli.mjs')


def clean_graph(graph, catalogue):
    """The graph with only the fields the generator reads, each checked; ValueError on anything else"""
    if not isinstance(graph, dict):
        raise ValueError('no graph')
    classes = {m['cls']: m['kind'] for m in catalogue}
    num = lambda v: float(v) if isinstance(v, (int, float)) and not isinstance(v, bool) and abs(v) < 1e6 else 0
    nodes, ids = [], set()
    raw_nodes, raw_wires = graph.get('nodes'), graph.get('wires')
    if not isinstance(raw_nodes, list) or not isinstance(raw_wires, list) or len(raw_nodes) > 64 or len(raw_wires) > 256:
        raise ValueError('a graph has nodes and wires (up to 64 and 256)')
    for n in raw_nodes:
        if not isinstance(n, dict) or n.get('type') not in NODE_TYPES:
            raise ValueError('a node of no known type')
        if not isinstance(n.get('id'), str) or not NODE_ID_RE.match(n['id']) or n['id'] in ids:
            raise ValueError('node ids are up to 32 letters, digits, _ and -, each its own')
        ids.add(n['id'])
        node = {'id': n['id'], 'type': n['type'], 'x': num(n.get('x')), 'y': num(n.get('y'))}
        if n['type'] in ('effect', 'source', 'mixer'):
            name, cls = n.get('name'), n.get('cls')
            if not isinstance(name, str) or not MODULE_NAME_RE.match(name):
                raise ValueError("module names are lowercase letters, digits and _ (up to 12)")
            if classes.get(cls) != n['type']:
                raise ValueError('unknown %s class %r' % (n['type'], cls))
            node.update(name=name, cls=cls)
        nodes.append(node)
    wires = []
    for w in raw_wires:
        port = w.get('port') if isinstance(w, dict) else None
        if (not isinstance(port, int) or isinstance(port, bool) or not 0 <= port < 8
                or w.get('from') not in ids or w.get('to') not in ids):
            raise ValueError('a wire ends nowhere')
        wires.append({'from': w['from'], 'to': w['to'], 'port': port})
    setup = graph.get('setup', [])
    if not isinstance(setup, list) or not all(isinstance(l, str) and SETUP_LINE_RE.match(l.strip() or 'x') for l in setup):
        raise ValueError('setup lines are printable, up to 95 characters')
    envelope = graph.get('envelope', 'default')
    if not isinstance(envelope, str) or not NAME_RE.match(envelope):
        raise ValueError('envelope names are lowercase letters, digits and _')
    out = {'nodes': nodes, 'wires': wires, 'setup': [l.strip() for l in setup], 'envelope': envelope}
    for key, top in (('lfos', 8), ('envelopes', 4)):
        v = graph.get(key)
        if isinstance(v, int) and not isinstance(v, bool) and 0 <= v <= top:
            out[key] = v
    pitch = graph.get('pitch')
    if isinstance(pitch, str) and PITCH_RE.match(pitch.strip()):
        out['pitch'] = pitch.strip()
    return out


def generate_chain(name, graph):
    """A chain file from a graph, made by chaingen.js under Node"""
    catalogue = modules()
    request = json.dumps({'name': check_name(name), 'graph': clean_graph(graph, catalogue), 'modules': catalogue})
    try:
        p = subprocess.run(['node', CHAINGEN_CLI], input=request, capture_output=True, text=True, encoding='utf-8',
                           timeout=30)
    except FileNotFoundError:
        raise ValueError('the server needs Node.js to save chains (hosted)')
    if p.returncode != 0:
        raise ValueError('chain generator failed: ' + p.stderr[-500:])
    result = json.loads(p.stdout)
    if result.get('problems'):
        raise ValueError(result['problems'][0])
    return result['source']


SETUP_RE = re.compile(r'(const char \*const kChainSetup\[\] = \{\n)(.*?)(\};)', re.S)
SETUP_LINE_RE = re.compile(r'^[ -~]{1,95}$')  # Printable, and short enough for the pedal's command buffer


def c_string(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def set_chain_setup(ws, name, lines, preset):
    """Makes lines the chain's setup commands (what it starts with): kChainSetup, and the graph line of a chain
    made with the chain editor. Hand-written chains too: only the array is replaced."""
    path = chain_path(ws, name)
    lines = [l.strip() for l in lines if l.strip() and not l.strip().startswith('#')]
    bad = [l for l in lines if not SETUP_LINE_RE.match(l)]
    if bad:
        raise ValueError('not a setup line: %r' % bad[0])
    with open(path, encoding='utf-8') as f:
        source = f.read()
    m = SETUP_RE.search(source)
    if not m:
        raise ValueError("no kChainSetup array found in app/chains/%s.cpp" % name)
    body = ''.join('    %s,\n' % c_string(l) for l in lines) + '    nullptr,\n'
    if preset:
        body = '    // %s\n' % (DEFAULT_NOTE % preset.replace('\n', ' ')) + body
    source = source[:m.start(2)] + body + source[m.end(2):]
    first, rest = source.split('\n', 1)
    if first.startswith(GRAPH_MARK):
        graph = json.loads(first[len(GRAPH_MARK):])
        graph['setup'] = lines
        source = GRAPH_MARK + json.dumps(graph, separators=(',', ':'), ensure_ascii=False) + '\n' + rest
    with ws.lock, open(ws.chain_target(name), 'w', encoding='utf-8', newline='\n') as f:
        f.write(source)


# ---- Envelope files (app/envelopes/<name>.cpp: the input envelopes' calibration and shape) ----

ENV_MARK = '// envelope: '  # First line of an envelope file
ENV_LINE_RE = re.compile(r'^set env[1-4]\.[a-z]+ [A-Za-z0-9./\-]+$')
OLD_DETECT_RE = re.compile(r'^set detect\.([a-z]+) (\S+)$')
OLD_MODE_RE = re.compile(r'^set (env[1-4])\.mode (shot|gate)$')
OLD_RISE_RE = re.compile(r'^set (env[1-4])\.rise (\S+)$')
OLD_RISETIME_RE = re.compile(r'^set env[1-4]\.risetime ')


def migrate_env_lines(lines):
    """Envelope lines from before each envelope had its own trigger (lib/mod/Envelope.h): the shared detector's
    settings (set detect.window 5) become each envelope's own, and env1.mode shot/gate is env1.holdby time/trigger.
    From before the delta: env1.rise is env1.dlevel and env1.risetime goes (env1.source rise stays: the firmware
    reads it as the level with measure level-and-delta). Same as js/files.js migrateLines."""
    detect = [m.groups() for m in map(OLD_DETECT_RE.match, lines) if m]
    out = []
    for l in lines:
        if OLD_DETECT_RE.match(l):
            continue
        m = OLD_MODE_RE.match(l)
        r = OLD_RISE_RE.match(l)
        if m:
            out.append('set %s.holdby %s' % (m.group(1), 'time' if m.group(2) == 'shot' else 'trigger'))
        elif OLD_RISETIME_RE.match(l):
            pass
        elif r:
            out.append('set %s.dlevel %s' % r.groups())
        else:
            out.append(l)
    if detect:
        envs = sorted({m.group(1) for m in map(re.compile(r'^set (env[1-4])\.').match, out) if m}) or ['env1', 'env2']
        for env in envs:
            own = {l.split()[1] for l in out}
            out += ['set %s.%s %s' % (env, k, v) for k, v in detect if '%s.%s' % (env, k) not in own]
    return out


def envelope_names(ws):
    return ws.envelope_names()


def envelope_path(ws, name):
    return ws.envelope_file(name)


def read_envelope(ws, name):
    with open(envelope_path(ws, name), encoding='utf-8') as f:
        source = f.read()
    m = re.search(r'ENVELOPE\(\w+\)\s*=\s*\{([\s\S]*?)\};', source)
    lines = [s.replace('\\"', '"').replace('\\\\', '\\') for s in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))] if m else []
    return {'name': name, 'lines': migrate_env_lines(lines), 'chains': [c for c in chain_names(ws) if read_chain(ws, c)['envelope'] == name]}


def write_envelope(ws, name, lines, overwrite):
    path = envelope_path(ws, name)
    lines = migrate_env_lines([l.strip() for l in lines if l.strip()])
    bad = [l for l in lines if not ENV_LINE_RE.match(l)]
    if bad:
        raise ValueError('an envelope file only holds "set env1.* ... env4.*" lines: %s' % bad[0])
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            if not f.readline().startswith(ENV_MARK):
                raise ValueError("'%s' isn't an envelope file" % name)
        if not overwrite:
            raise ValueError("'%s' exists" % name)
        # Chains share envelope files and have from 0 to 4 envelopes: keep the settings of envelopes the saving
        # chain doesn't have (a chain with env1 only doesn't wipe env2 for the others)
        module = lambda l: l.split()[1].split('.')[0]
        saved = {module(l) for l in lines}
        lines += [l for l in read_envelope(ws, name)['lines'] if ENV_LINE_RE.match(l) and module(l) not in saved]
    with ws.lock, open(ws.envelope_target(name), 'w', encoding='utf-8', newline='\n') as f:
        f.write(envelope_source(name, lines))


def envelope_source(name, lines):
    return '\n'.join([
        ENV_MARK + name,
        "// The input envelopes' calibration and shape, made with the web app's Envelope tab (software/tools/web).",
        '// Saving from there replaces this file. A chain starts with it if it has CHAIN_ENVELOPE(%s).' % name,
        '',
        '#include "app/Envelopes.h"',
        '',
        'ENVELOPE(%s) = {' % name,
        *['    "%s",' % l for l in lines],
        '    nullptr,',
        '};',
        '',
    ])


# ---- Modules a chain can use ----

CLASS_RE = re.compile(r'^class\s+(\w+)\s*:\s*public\s+(\w+)', re.M)
# What a module's header says about it, in its first comment, for the page's list of effects:
#   // Name: Tape Delay                      (several classes in one file: Lpf = Low-pass, Hpf = High-pass)
#   // Groups: Delay, Tape & Lo-Fi           what it does: as many as fit
#   // Source: DaisySP                       whose code it is, if not this project's; Upstream and License go with it
TAG_RE = re.compile(r'^// (Name|Groups|Source|Upstream|License): (.*)$', re.M)
OWN_SOURCE = 'Built in'


def module_tags(text, cls):
    tags = {k.lower(): v.strip() for k, v in TAG_RE.findall(text.split('#pragma once')[0])}
    name = tags.get('name', cls)
    if ' = ' in name:
        name = dict(part.split(' = ', 1) for part in name.split(', ')).get(cls, cls)
    return {'name': name, 'groups': [g.strip() for g in tags.get('groups', '').split(',') if g.strip()],
            'source': tags.get('source', OWN_SOURCE), 'upstream': tags.get('upstream', ''), 'license': tags.get('license', '')}


def modules():
    """Every concrete Effect or Source whose constructor takes just a name, plus Mixer."""
    found = {}  # class -> (base, header, description, extra-arg constructor?)
    tags = {}
    for root in (os.path.join(PEDAL, 'effects'), os.path.join(PEDAL, 'lib', 'dsp')):
        for dirpath, _, files in os.walk(root):
            for f in sorted(files):
                if not f.endswith('.h'):
                    continue
                path = os.path.join(dirpath, f)
                with open(path, encoding='utf-8', errors='replace') as fh:
                    text = fh.read()
                header = os.path.relpath(path, PEDAL).replace(os.sep, '/')  # An #include path, on Windows too
                first = text.split('\n', 1)[0]
                desc = first[3:].strip() if first.startswith('// ') else ''
                for m in CLASS_RE.finditer(text):
                    cls, base = m.group(1), m.group(2)
                    needs_more = re.search(r'\b%s\s*\(\s*const char\s*\*\s*\w+\s*,' % cls, text) is not None
                    found[cls] = (base, header, desc, needs_more)
                    tags[cls] = module_tags(text, cls)

    def kind(cls):
        seen = set()
        while cls in found and cls not in seen:
            seen.add(cls)
            cls = found[cls][0]
        return {'Effect': 'effect', 'Source': 'source'}.get(cls)

    out = []
    for cls, (base, header, desc, needs_more) in sorted(found.items()):
        k = 'mixer' if cls == 'Mixer' else kind(cls)
        if k and (not needs_more or cls == 'Mixer'):  # Mixer's channel count has a default
            out.append({'cls': cls, 'kind': k, 'header': header, 'desc': desc, **tags[cls]})
    return out


# ---- Every module's parameters, for the chain editor ----
#
# What a module's parameters are (names, ranges, defaults, labels) is in its C++ and only the pedal's code knows
# it exactly: so the bench tool, which has one of every module (tools/bench), is built and asked. Rebuilt only
# when the module list changes; make rebuilds what changed in the modules' code.

catalog_lock = threading.Lock()
_catalog = {}  # The chain's source -> {'modules': {instance: class}, 'lines': `list` output}


def module_params():
    mods = modules()
    bench = bench_module()
    source = bench.all_modules_source(mods)
    with catalog_lock:
        if source not in _catalog:
            try:
                with bench_lock:
                    out = bench.list_modules(mods)
            except RuntimeError as e:
                raise ValueError('could not read the modules\' parameters: ' + str(e)[-500:])
            _catalog.clear()
            _catalog[source] = {'modules': {'m%d' % i: m['cls'] for i, m in enumerate(mods)},
                                'lines': [l for l in out.split('\n') if l.startswith('param m')]}
        return _catalog[source]


# ---- Sample labels (tools/pitch/labels.json): the notes played, for scoring the pitch detector ----

labels_lock = threading.Lock()
NOTE_RE = re.compile(r'^[A-G]#?-?\d$')
AUDIO_TYPES = {'.wav': 'audio/wav', '.mp3': 'audio/mpeg', '.flac': 'audio/flac'}


def label_key(ws, rel):
    """A sample's key in labels.json: its path in samples/, or just the name for one in samples/recordings.
    Hosted, its path in whichever sample folder has it."""
    path = resolve_sample(ws, rel)
    homes = [os.path.realpath(d) for d in ws.sample_dirs()] if ws.own else [os.path.realpath(SAMPLES_HOME)]
    home = next((h for h in homes if path.startswith(h + os.sep)), None)
    if not home:
        raise ValueError('labels are kept for files in the samples folder only')
    key = os.path.relpath(path, home).replace(os.sep, '/')
    return key[len('recordings/'):] if key.startswith('recordings/') and key.count('/') == 1 else key


def read_labels(ws=LOCAL):
    """The repository's labels, and a workspace's own over them (an empty list: one it removed)"""
    with open(LABELS, encoding='utf-8') as f:
        data = json.load(f)
    if ws.own:
        mine = read_json(ws.json_file('labels.json'), {'recordings': {}})['recordings']
        data['recordings'].update(mine)
        data['recordings'] = {k: v for k, v in data['recordings'].items() if v}
    return data


def write_labels(data, path=LABELS):
    """One line per segment, as the file was written by hand"""
    seg = lambda s: json.dumps(s, separators=(', ', ': '), ensure_ascii=False)
    lines = ['{', '  "_about": ' + json.dumps(data.get('_about', ''), ensure_ascii=False) + ',', '  "recordings": {']
    items = list(data['recordings'].items())
    for i, (name, segs) in enumerate(items):
        comma = ',' if i < len(items) - 1 else ''
        if len(segs) == 1:
            lines.append('    %s: [%s]%s' % (json.dumps(name), seg(segs[0]), comma))
        else:
            lines.append('    %s: [' % json.dumps(name))
            lines += ['      ' + seg(s) + (',' if j < len(segs) - 1 else '') for j, s in enumerate(segs)]
            lines.append('    ]' + comma)
    lines += ['  }', '}', '']
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))
    os.replace(tmp, path)


def clean_segment(s):
    on, end = float(s['on']), float(s['end'])
    if not 0 <= on < end:
        raise ValueError('a segment ends after it starts')
    notes = [n for n in s.get('notes', []) if NOTE_RE.match(n)]
    optional = [n for n in s.get('optional', []) if NOTE_RE.match(n)]
    if not notes or len(notes) != len(s.get('notes', [])) or len(optional) != len(s.get('optional', [])):
        raise ValueError('notes are names like E2, C#4 (at least one)')
    out = {'on': round(on, 3), 'end': round(end, 3), 'notes': notes}
    if optional:
        out['optional'] = optional
    for k in ('approx', 'strums'):  # Kept from labels made by hand
        if k in s:
            out[k] = s[k]
    return out


def set_labels(ws, rel, segments):
    key = label_key(ws, rel)
    segs = sorted((clean_segment(s) for s in segments), key=lambda s: s['on'])
    if ws.own:  # Only its own labels: an empty list hides the repository's
        with ws.lock:
            path = ws.json_file('labels.json')
            mine = read_json(path, {'_about': "This workspace's labels, over tools/pitch/labels.json", 'recordings': {}})
            mine['recordings'][key] = segs
            write_labels(mine, path)
        return {'key': key, 'segments': segs}
    with labels_lock:
        data = read_labels()
        if segs:
            data['recordings'][key] = segs
        else:
            data['recordings'].pop(key, None)
        write_labels(data)
    return {'key': key, 'segments': segs}


def import_sample(ws, name, data, overwrite=False):
    base = re.sub(r'[^A-Za-z0-9._ -]+', '_', os.path.basename(name)).strip(' .')
    root, ext = os.path.splitext(base)
    if ext.lower() not in AUDIO_TYPES or not root:
        raise ValueError('a WAV, MP3 or FLAC file')
    os.makedirs(ws.imported, exist_ok=True)
    path, n = os.path.join(ws.imported, base), 2
    while os.path.exists(path) and not overwrite:  # overwrite: the page sending a sample from the user's folder
        path = os.path.join(ws.imported, '%s-%d%s' % (root, n, ext))
        n += 1
    with open(path, 'wb') as f:
        f.write(data)
    ws.samples_cache = None
    if os.path.realpath(ws.samples_home) not in map(os.path.realpath, ws.sample_dirs()):
        raise ValueError('saved to %s, but the server is not offering that folder (--samples)' % path)
    return {'ok': True, 'sample': os.path.relpath(path, ws.samples_home).replace(os.sep, '/')}


# ---- Pitch detector presets (tools/pitch/presets.json) ----

presets_lock = threading.Lock()
SETTINGS_RE = re.compile(r'^[a-z]+=[A-Za-z0-9.\-]+( [a-z]+=[A-Za-z0-9.\-]+)*$')


def pitch_presets(ws=LOCAL):
    """The repository's presets, and hosted, the workspace's own after them. The repository's are all built in
    for a workspace: they're everyone's."""
    with open(PITCH_PRESETS, encoding='utf-8') as f:
        data = json.load(f)
    if ws.own:
        data['presets'] = [dict(p, builtin=True) for p in data['presets']] + \
            read_json(ws.json_file('pitch-presets.json'), {'presets': []})['presets']
    return data


def save_pitch_preset(ws, name, settings, about):
    name, settings = name.strip(), ' '.join(settings.split())
    if not name or len(name) > 60:
        raise ValueError('a name, up to 60 characters')
    if not SETTINGS_RE.match(settings):
        raise ValueError('settings are name=value words')
    with presets_lock:
        data = pitch_presets(ws)
        old = next((p for p in data['presets'] if p['name'] == name), None)
        if old and old.get('builtin'):
            raise ValueError(f'"{name}" is built in: save under another name')
        entry = {'name': name, 'builtin': False, 'settings': settings, 'about': about.strip()[:300]}
        if ws.own:
            path = ws.json_file('pitch-presets.json')
            mine = read_json(path, {'presets': []})
            mine['presets'] = [p for p in mine['presets'] if p['name'] != name] + [entry]
            write_json(path, mine)
            return pitch_presets(ws)
        if old:
            data['presets'][data['presets'].index(old)] = entry
        else:
            data['presets'].append(entry)
        write_json(PITCH_PRESETS, data)
    return data


def delete_pitch_preset(ws, name):
    with presets_lock:
        data = pitch_presets(ws)
        if any(p['name'] == name and p.get('builtin') for p in data['presets']):
            raise ValueError('built-in presets stay')
        if ws.own:
            path = ws.json_file('pitch-presets.json')
            mine = read_json(path, {'presets': []})
            mine['presets'] = [p for p in mine['presets'] if p['name'] != name]
            write_json(path, mine)
            return pitch_presets(ws)
        data['presets'] = [p for p in data['presets'] if p['name'] != name]
        write_json(PITCH_PRESETS, data)
    return data


def read_json(path, default):
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except FileNotFoundError:
        return default


def write_json(path, data):
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write('\n')
    os.replace(tmp, path)


# ---- CPU cost of each module (tools/bench) ----

def bench_module():
    import importlib.util
    spec = importlib.util.spec_from_file_location('pedal_bench', os.path.join(BENCH_DIR, 'bench.py'))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


bench_lock = threading.Lock()


def cpu_measure_pc():
    with bench_lock:
        try:
            return bench_module().measure_pc(modules(), log=lambda s: None)
        except RuntimeError as e:
            raise ValueError(str(e)) from e


def cpu_load(ws):
    """tools/bench/cpu.json, and hosted, what this workspace measured on its own pedal over it"""
    data = bench_module().load()
    if ws.own:
        mine = read_json(ws.json_file('cpu.json'), {})
        if mine.get('pedalBase'):
            data['pedalBase'] = mine['pedalBase']
        if mine.get('flash'):
            data['flash'] = mine['flash']
        if mine.get('pedalNow'):
            data.setdefault('pedalNow', {}).update(mine['pedalNow'])
        for cls, e in mine.get('modules', {}).items():
            data.setdefault('modules', {}).setdefault(cls, {}).update(e)
    return data


def cpu_store_pedal(ws, chain, base, fx, now=None):
    """What bench fx measured on the pedal: into cpu.json, or hosted, the workspace's own (only its pedal's
    measurements: the estimates stay the server's)"""
    bench = bench_module()
    with bench_lock:
        if not ws.own:
            return bench.store_pedal(chain, base, fx, now)
        bench.CPU_JSON = ws.json_file('cpu.json')  # A fresh copy of the module: this changes only this one
        bench.store_pedal(chain, base, fx, now)
    return cpu_load(ws)


# ---- Build, flash, render ----

def run(cmd, cwd=None, timeout=600):
    start = time.time()
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=timeout)
    return {'ok': p.returncode == 0, 'code': p.returncode, 'out': p.stdout, 'err': p.stderr,
            'seconds': round(time.time() - start, 1)}


def make(ws, chain, target=None):
    if not os.path.exists(chain_path(ws, chain)):
        raise ValueError('no chain %s' % chain)
    with make_lock:
        cmd = ['make', '-j8', 'CHAIN=' + chain] + ws.make_args('fw', chain) + ([target] if target else [])
        r = run(cmd, cwd=FIRMWARE)
    # Keep the log short: the size table and any errors/warnings
    lines = (r['out'] + r['err']).splitlines()
    keep = [l for l in lines if len(l) < 300 and re.search(r'error|warning|Error|text\s+data|pedal\.elf|Verified|\*\* ', l)]
    r['log'] = '\n'.join(keep[-60:]) if r['ok'] else '\n'.join(lines[-80:])
    too_big = oversize('\n'.join(lines)) if not r['ok'] else ''
    if too_big:
        r['tooBig'] = too_big
        r['log'] = too_big
    size = re.search(r'^\s*(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+\w+\s+\S*pedal\.elf', r['out'], re.M)
    if size:
        r['flash'] = int(size.group(1)) + int(size.group(2))
        r['ram'] = int(size.group(2)) + int(size.group(3))
    if r['ok']:
        cpu_store_flash(ws, chain)
    return r


def oversize(log):
    """The linker's "region `RAM' overflowed by 406864 bytes", in words ('' if the build failed for another reason)"""
    bench = bench_module()
    caps = {'FLASH': ('flash', bench.FLASH_BYTES), 'RAM': ('RAM', bench.RAM_BYTES)}
    parts = []
    for region, over in re.findall(r"region `(\w+)' overflowed by (\d+) bytes", log):
        if region in caps:
            what, cap = caps[region]
            need = cap + int(over)
            parts.append('%.0f kB of %s, %.0f%% of its %.0f kB' % (need / 1024, what, 100 * need / cap, cap / 1024))
    if not parts:
        return ''
    return ("This chain is too big for the v3.x pedal: it needs %s. It can't be flashed, but it does play in the "
            'virtual pedal and in Sample mode.' % ' and '.join(parts))


def cpu_store_flash(ws, chain):
    """A chain just built: what its firmware's linker map says each module's code takes, into cpu.json (hosted, the
    workspace's own). A map that can't be read only loses the estimate"""
    path = os.path.join(ws.firmware_out(), 'pedal.map')
    if not os.path.exists(path):
        return
    bench = bench_module()
    with bench_lock:
        try:
            if ws.own:
                bench.CPU_JSON = ws.json_file('cpu.json')
            bench.store_flash(path, modules(), chain)
        except (OSError, ValueError) as e:
            print('flash sizes:', e)


def firmware_file(ws, chain, fmt):
    """The built firmware of a chain (fmt: 'hex' or 'bin'), for the page to download and flash: hosted, the
    server can't reach anyone's pedal. Built first, if it isn't up to date (make does nothing then)."""
    if fmt not in ('hex', 'bin'):
        raise ValueError('hex or bin')
    r = make(ws, chain)
    if not r['ok']:
        raise ValueError('build failed:\n' + r['log'])
    return os.path.join(ws.firmware_out(), 'pedal.' + fmt)


def chain_info(ws, chain):
    """The chain's parameters and default state, as the pedal would print for `list` and `dump`."""
    return run([ws.render_exe(chain), '--cmd', 'list', '--cmd', 'dump'], timeout=600)


def resolve_sample(ws, rel):
    for d in ws.sample_dirs():
        path = os.path.realpath(os.path.join(d, rel))
        if path.startswith(os.path.realpath(d) + os.sep) and os.path.isfile(path):
            return path
    raise ValueError('no such sample: %s' % rel)


_shared_samples = None  # The shared folders' files: the same for every workspace


def list_samples(dirs):
    out = []
    for d in dirs:
        for dirpath, _, files in os.walk(d):
            for f in files:
                if f.lower().endswith(('.wav', '.mp3', '.flac')):
                    out.append(os.path.relpath(os.path.join(dirpath, f), d))
    return out


def samples(ws):
    global _shared_samples
    if _shared_samples is None:
        _shared_samples = list_samples(sample_dirs)
    if not ws.own:
        return sorted(_shared_samples)
    if ws.samples_cache is None:
        ws.samples_cache = sorted(set(list_samples([ws.samples_home]) + _shared_samples))
    return ws.samples_cache


def resolve_input(ws, source):
    """'gen:<kind>[:<Hz>]' or 'sample:<path in a sample folder>' -> what the render tool takes."""
    if source.startswith('gen:'):
        if ':'.join(source.split(':')[:2]) not in GENERATORS:
            raise ValueError('unknown generator')
        return source
    if source.startswith('sample:'):
        return resolve_sample(ws, source[len('sample:'):])
    raise ValueError('input is gen:... or sample:<path>')


PITCH_WORD = re.compile(r'^[a-z]+=[A-Za-z0-9.+-]+$')


def render(ws, req):
    """Renders an input through a chain. With 'pitch' (PitchConfig settings, name=value words), also runs the
    pitch detector on the input ('pitch_of': 'in') or the chain's output ('out'), and returns what it found."""
    chain = req.get('chain', '')
    inp = resolve_input(ws, req.get('input', 'gen:pluck'))

    exe = ws.render_exe(chain)
    args = [exe]
    for c in req.get('commands', []):
        c = c.strip()
        if c and not c.startswith('#') and not c.startswith('chain '):
            args += ['--cmd', c]
    for t, c in req.get('at', []):
        args += ['--at', str(float(t)), c]
    args += ['--len', str(float(req.get('len', 4))), '--tail', str(float(req.get('tail', 0)))]
    pitch = req.get('pitch')
    if pitch is not None:
        words = pitch.split()
        if not all(PITCH_WORD.match(w) for w in words):
            raise ValueError('pitch settings are name=value words')
        args += ['--pitch', ' '.join(words), '--pitch-of', 'out' if req.get('pitch_of') == 'out' else 'in']

    # The render tool's own time too: a chain saved again renders again
    key = hashlib.sha1(json.dumps([args, inp, os.path.getmtime(inp) if os.path.isfile(inp) else 0,
                                   os.path.getmtime(exe)]).encode()).hexdigest()[:16]
    os.makedirs(CACHE, exist_ok=True)
    dry, wet = os.path.join(CACHE, key + '-dry.wav'), os.path.join(CACHE, key + '-wet.wav')
    out = []
    if pitch is not None:
        found = os.path.join(CACHE, key + '-pitch.json')
        out = ['--pitch-out', found]
    r = run(args + out + ['--dry', dry, inp, wet])
    if r['ok']:
        r['dry'] = '/cache/' + os.path.basename(dry)
        r['wet'] = '/cache/' + os.path.basename(wet)
        if pitch is not None:
            with open(found) as f:
                r['pitch'] = json.load(f)
    return r


# ---- Live listening ----

class LiveSession:
    """One render tool process in --live mode: commands in, audio out, a block at a time."""

    def __init__(self, ws, chain, source, commands):
        args = [ws.render_exe(chain), '--live']
        for c in commands:
            c = c.strip()
            if c and not c.startswith('#') and not c.startswith('chain '):
                args += ['--cmd', c]
        args.append(resolve_input(ws, source))
        self.lock = threading.Lock()
        self.used = time.time()  # When the page last asked for audio: stopped when it stops asking (hosted)
        self.errors = collections.deque(maxlen=50)
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        threading.Thread(target=self._drain, daemon=True).start()
        header = self.proc.stdout.readline().decode().split()
        if len(header) != 3 or header[0] != 'live':
            self.proc.wait(timeout=5)
            time.sleep(0.1)
            raise ValueError('live render did not start: ' + ' '.join(self.errors)[-800:])
        self.rate = float(header[1])
        self.frames = int(header[2])

    def _drain(self):
        for raw in self.proc.stderr:
            line = raw.decode(errors='replace').rstrip()
            if line.startswith('err') or 'error' in line.lower():  # Command echoes aren't interesting
                self.errors.append(line)

    def chunk(self, commands, frames):
        frames = max(64, min(int(frames), 48000))
        self.used = time.time()
        with self.lock:
            for c in commands:
                c = c.replace('\n', ' ').replace('\r', ' ').strip()
                if c and not c.startswith('chain '):
                    self.proc.stdin.write((c + '\n').encode())
            self.proc.stdin.write(('run %d\n' % frames).encode())
            self.proc.stdin.flush()
            data = self.proc.stdout.read(frames * 8)
            status = self.proc.stdout.readline().decode().strip()
        if len(data) != frames * 8:
            raise ValueError('live render stopped: ' + ' '.join(self.errors)[-800:])
        errors = list(self.errors)
        self.errors.clear()
        return data, status, errors

    def close(self):
        try:
            self.proc.stdin.write(b'quit\n')
            self.proc.stdin.flush()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=1)
        except subprocess.TimeoutExpired:
            self.proc.kill()


def live_count():
    with workspaces_lock:
        return sum(1 for w in workspaces.values() if w.live)


def live_start(ws, req):
    """A workspace's live render: one each, starting one stops its last. Hosted, at most MAX_LIVE at once."""
    with ws.live_lock:
        if ws.live:
            ws.live.close()
            ws.live = None
        if ws.own and live_count() >= MAX_LIVE:
            raise ValueError('the server is busy: %d people are listening already. Try again in a minute' % MAX_LIVE)
        ws.live = LiveSession(ws, req.get('chain', ''), req.get('input', 'gen:pluck'), req.get('commands', []))
        return {'ok': True, 'rate': ws.live.rate, 'frames': ws.live.frames}


def live_stop(ws):
    with ws.live_lock:
        if ws.live:
            ws.live.close()
            ws.live = None
    return {'ok': True}


# ---- Virtual pedal: the firmware app on this PC, with the audio interface as its codec (tools/vpedal) ----

# ---- Live Pedal mode: is the pedal plugged in? ----

ST_VID = '0483'  # STMicroelectronics: the pedal's ST-LINK (its programmer and its console's serial port)


def detect_pedal():
    """Whether an ST-LINK is plugged into this computer, and the serial ports it gives. Only lists USB devices:
    nothing is opened, so a pedal running is left alone. {'ok', 'stlink': bool or None (can't tell here),
    'ports': ['COM5'...], 'name'}"""
    try:
        if os.name == 'nt':
            ps = ("Get-CimInstance Win32_PnPEntity -Filter \"DeviceID LIKE 'USB%%VID_%s%%'\" | "
                  "ForEach-Object { $_.Name }") % ST_VID
            r = subprocess.run(['powershell', '-NoProfile', '-NonInteractive', '-Command', ps],
                               capture_output=True, text=True, timeout=10,
                               creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            names = [n.strip() for n in r.stdout.splitlines() if n.strip()]
            ports = sorted(set(re.findall(r'\((COM\d+)\)', ' '.join(names))))
            link = next((n for n in names if 'link' in n.lower()), names[0] if names else '')
            return {'ok': True, 'stlink': bool(names), 'ports': ports, 'name': link}
        if os.path.isdir('/sys/bus/usb/devices'):
            found = []
            for d in glob.glob('/sys/bus/usb/devices/*/idVendor'):
                with open(d) as f:
                    if f.read().strip().lower() == ST_VID:
                        prod = os.path.join(os.path.dirname(d), 'product')
                        found.append(open(prod).read().strip() if os.path.exists(prod) else 'ST device')
            ports = sorted(os.path.basename(p) for p in glob.glob('/dev/serial/by-id/*STM*') + glob.glob('/dev/serial/by-id/*ST-Link*'))
            return {'ok': True, 'stlink': bool(found), 'ports': ports, 'name': found[0] if found else ''}
    except (OSError, subprocess.SubprocessError) as e:
        return {'ok': False, 'stlink': None, 'ports': [], 'error': str(e)}
    return {'ok': True, 'stlink': None, 'ports': [], 'name': ''}  # macOS and others: the browser's own check


def make_path(path):
    """A path for make's command line: forward slashes, since on Windows make's shell takes a backslash as an
    escape and C:\\Users\\... arrives as C:Users..."""
    return path.replace(os.sep, '/')


def vpedal_build(chain):
    """Builds the virtual pedal for a chain (quick once built); returns the binary's path. Local only: it builds
    from the repository's chains, or the page's own (cache_chain)."""
    check_name(chain)
    extra = []
    if chain_ws(LOCAL, chain) is not LOCAL:
        extra = ['CHAIN_DIR=' + make_path(os.path.abspath(user_ws().chains))]
    with make_lock:
        r = run(['make', '-s', '-C', VPEDAL_DIR, 'CHAIN=' + chain] + extra, timeout=900)
    if not r['ok']:
        raise ValueError('virtual pedal build failed:\n' + (r['out'] + r['err'])[-2000:])
    return os.path.join(VPEDAL_DIR, 'build', 'vpedal-' + chain + ('.exe' if os.name == 'nt' else ''))


def vpedal_devices(chain):
    r = run([vpedal_build(chain), '--list-devices'], timeout=60)
    out = {'backend': None, 'inputs': [], 'outputs': [], 'asio': [], 'error': None if r['ok'] else r['err'] or r['out']}
    for line in r['out'].splitlines():
        m = re.match(r'^(in|out) (\d+)(\*?) (.*)$', line)
        if m:
            out['inputs' if m.group(1) == 'in' else 'outputs'].append(
                {'index': int(m.group(2)), 'default': m.group(3) == '*', 'name': m.group(4)})
        elif re.match(r'^asio \d+ ', line):
            n, name = line[5:].split(' ', 1)
            out['asio'].append({'index': int(n), 'name': name})
        elif line.startswith('backend '):
            out['backend'] = line[8:]
        elif line.startswith('none:'):
            out['error'] = line
    return out


class VirtualPedal:
    """One running virtual pedal. Its console lines go to every page listening on /api/vpedal/events; its
    errors (stderr) go along as '@log ...' lines, so the page doesn't take them for replies."""

    def __init__(self, req):
        exe = vpedal_build(req.get('chain', ''))
        args = [exe, '--channel', str(int(req.get('channel', 1))), '--gain', str(float(req.get('gain', 0))),
                '--volume', str(float(req.get('volume', 1))), '--rec-dir', RECORDINGS]
        os.makedirs(RECORDINGS, exist_ok=True)
        if req.get('asio') is not None and int(req['asio']) >= 0:
            args += ['--asio', str(int(req['asio']))]  # One ASIO driver does input and output
        else:
            for key in ('in', 'out'):
                if req.get(key) is not None and int(req[key]) >= 0:
                    args += ['--' + key, str(int(req[key]))]
            if req.get('shared'):
                args.append('--shared')
        self.chain = req['chain']
        self.listeners = []
        self.lock = threading.Lock()
        self.started = threading.Event()
        self.audio = None
        self.errors = collections.deque(maxlen=20)
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        threading.Thread(target=self._read, args=(self.proc.stdout, ''), daemon=True).start()
        threading.Thread(target=self._read, args=(self.proc.stderr, '@log '), daemon=True).start()
        self.started.wait(timeout=15)
        if self.audio is None:
            self.close()
            raise ValueError('the virtual pedal did not start: ' + ' '.join(self.errors)[-800:])

    def _read(self, stream, prefix):
        for raw in stream:
            line = prefix + raw.decode('utf-8', errors='replace').rstrip('\r\n')
            if prefix:
                self.errors.append(line[len(prefix):])
            elif line.startswith('@pitchrec saved'):
                global _shared_samples
                _shared_samples = None  # The new recording shows in the Samples tab's list
            elif line.startswith('audio '):
                self.audio = line[6:]
                self.started.set()
            self._send(line)
        if not prefix:  # stdout closed: the process has ended
            self.started.set()
            self._send(None)

    def _send(self, line):
        with self.lock:
            for q in self.listeners:
                q.put(line)

    def listen(self):
        q = queue.Queue()
        with self.lock:
            self.listeners.append(q)
        return q

    def unlisten(self, q):
        with self.lock:
            if q in self.listeners:
                self.listeners.remove(q)

    def write(self, lines):
        data = ''.join(l.replace('\n', ' ').replace('\r', ' ').strip() + '\n' for l in lines if l.strip())
        try:
            self.proc.stdin.write(data.encode())
            self.proc.stdin.flush()
        except OSError:
            raise ValueError('the virtual pedal has stopped')

    def close(self):
        try:
            self.proc.stdin.write(b'quit\n')
            self.proc.stdin.flush()
            self.proc.stdin.close()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.proc.kill()


vpedal = None
vpedal_lock = threading.Lock()


def vpedal_start(req):
    global vpedal
    with vpedal_lock:
        if vpedal:
            vpedal.close()
            vpedal = None
        vpedal = VirtualPedal(req)
        return {'ok': True, 'audio': vpedal.audio, 'chain': vpedal.chain}


def vpedal_stop():
    global vpedal
    with vpedal_lock:
        if vpedal:
            vpedal.close()
            vpedal = None
    return {'ok': True}


# ---- HTTP ----

LOCAL_ONLY = 'not on the hosted site: it needs the computer the helper runs on (run serve.py on your own PC for it)'


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        self.new_token = None
        super().__init__(*a, directory=HERE, **kw)

    def log_message(self, fmt, *args):
        if '/api/' in str(args[0] if args else ''):
            sys.stderr.write('%s\n' % (fmt % args))

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        if self.new_token:  # A browser's first visit: the cookie naming its workspace, kept for a year
            secure = '; Secure' if self.headers.get('X-Forwarded-Proto', '') == 'https' else ''
            self.send_header('Set-Cookie', '%s=%s; Path=/; Max-Age=31536000; HttpOnly; SameSite=Lax%s'
                             % (COOKIE, self.new_token, secure))
            self.new_token = None
        super().end_headers()

    def token(self):
        """The browser's workspace cookie; a new one if it has none (sent with this response)"""
        jar = http.cookies.SimpleCookie()
        try:
            jar.load(self.headers.get('Cookie', ''))
        except http.cookies.CookieError:
            pass
        token = jar[COOKIE].value if COOKIE in jar else ''
        if not TOKEN_RE.match(token):
            token = self.new_token = secrets.token_urlsafe(32)
        return token

    def workspace(self):
        return workspace_for(self.token()) if HOSTED else LOCAL

    def list_directory(self, path):
        if HOSTED:  # No listing /cache/ (everyone's renders) or anything else
            self.send_error(HTTPStatus.NOT_FOUND)
            return None
        return super().list_directory(path)

    def send_json(self, obj, status=HTTPStatus.OK):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_file(self, path, content_type, download=None):
        with open(path, 'rb') as f:
            data = f.read()
        self.send_response(HTTPStatus.OK)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(data)))
        if download:
            self.send_header('Content-Disposition', 'attachment; filename="%s"' % download)
        self.end_headers()
        self.wfile.write(data)

    def handle_api(self, method):
        url = urllib.parse.urlparse(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(url.query).items()}
        body = {}
        route = (method, url.path)
        ws = self.workspace()
        own = ws
        if route == ('POST', '/api/sample-import'):  # The file itself, not JSON
            n = int(self.headers.get('Content-Length', 0))
            if n > MAX_UPLOAD:
                return self.send_json({'error': 'too big (%d MB at most)' % (MAX_UPLOAD // 2**20)}, HTTPStatus.BAD_REQUEST)
            try:
                return self.send_json(import_sample(ws, q.get('name', ''), self.rfile.read(n), q.get('overwrite') == '1'))
            except (ValueError, OSError) as e:
                return self.send_json({'error': str(e)}, HTTPStatus.BAD_REQUEST)
        if method == 'POST':
            n = int(self.headers.get('Content-Length', 0))
            if n > 16 * 2**20:
                return self.send_json({'error': 'request too big'}, HTTPStatus.BAD_REQUEST)
            body = json.loads(self.rfile.read(n) or b'{}')
        if not isinstance(body, dict):
            return self.send_json({'error': 'a JSON object'}, HTTPStatus.BAD_REQUEST)
        ws = chain_ws(ws, body.get('chain') or q.get('chain'))  # Run locally: the page's own chains are elsewhere
        try:
            if route == ('GET', '/api/config'):  # What the page should offer
                return self.send_json({'hosted': HOSTED})
            if HOSTED and (url.path.startswith('/api/vpedal/') or url.path == '/api/pedal/detect'
                           or route in (('POST', '/api/flash'), ('POST', '/api/cpu/pc'))):
                return self.send_json({'ok': False, 'error': LOCAL_ONLY}, HTTPStatus.FORBIDDEN)
            if route == ('GET', '/api/sample-file'):
                path = resolve_sample(ws, q.get('path', ''))
                return self.send_file(path, AUDIO_TYPES.get(os.path.splitext(path)[1].lower(), 'application/octet-stream'))
            if route == ('GET', '/api/labels'):
                key = label_key(ws, q.get('sample', ''))
                return self.send_json({'key': key, 'segments': read_labels(ws)['recordings'].get(key, [])})
            if route == ('POST', '/api/labels'):
                return self.send_json(set_labels(ws, body.get('sample', ''), body.get('segments', [])))
            if route == ('GET', '/api/chains'):
                return self.send_json([{'name': c['name'], 'generated': c['graph'] is not None, 'envelope': c['envelope'],
                                        'preset': c['preset']} for c in (read_chain(ws, n) for n in chain_names(ws))])
            if route == ('GET', '/api/chain'):
                return self.send_json(read_chain(ws, q.get('name', '')))
            if route == ('POST', '/api/chain'):
                write_chain(ws, body.get('name', ''), body.get('source', ''), body.get('overwrite', False))
                return self.send_json({'ok': True})
            if route == ('POST', '/api/chain-cache'):
                return self.send_json(cache_chain(own, body.get('name', ''), body.get('graph'), body.get('source', '')))
            if route == ('POST', '/api/chain-setup'):
                set_chain_setup(ws, body.get('name', ''), body.get('lines', []), body.get('preset', ''))
                return self.send_json({'ok': True})
            if route == ('GET', '/api/pedal/detect'):
                return self.send_json(detect_pedal())
            if route == ('GET', '/api/vpedal/devices'):
                return self.send_json(vpedal_devices(q.get('chain', 'flinch')))
            if route == ('POST', '/api/vpedal/start'):
                return self.send_json(vpedal_start(body))
            if route == ('POST', '/api/vpedal/stop'):
                return self.send_json(vpedal_stop())
            if route == ('POST', '/api/vpedal/send'):
                session = vpedal
                if not session:
                    return self.send_json({'error': 'not running'}, HTTPStatus.CONFLICT)
                session.write(body.get('lines', []))
                return self.send_json({'ok': True})
            if route == ('GET', '/api/vpedal/events'):
                return self.send_events()
            if route == ('GET', '/api/envelopes'):
                return self.send_json(envelope_names(ws))
            if route == ('GET', '/api/envelope'):
                return self.send_json(read_envelope(ws, q.get('name', '')))
            if route == ('POST', '/api/envelope'):
                write_envelope(ws, body.get('name', ''), body.get('lines', []), body.get('overwrite', False))
                return self.send_json({'ok': True})
            if route == ('GET', '/api/modules'):
                return self.send_json(modules())
            if route == ('GET', '/api/module-params'):
                return self.send_json(module_params())
            if route == ('GET', '/api/pitch-presets'):
                return self.send_json(pitch_presets(ws))
            if route == ('POST', '/api/pitch-presets'):
                return self.send_json(save_pitch_preset(ws, body.get('name', ''), body.get('settings', ''), body.get('about', '')))
            if route == ('POST', '/api/pitch-presets/delete'):
                return self.send_json(delete_pitch_preset(ws, body.get('name', '')))
            if route == ('GET', '/api/cpu'):
                return self.send_json(cpu_load(ws))
            if route == ('POST', '/api/cpu/pc'):
                return self.send_json(cpu_measure_pc())
            if route == ('POST', '/api/cpu/pedal'):
                return self.send_json(cpu_store_pedal(ws, body.get('chain', ''), body.get('base'), body.get('fx', {}),
                                                      body.get('now')))
            if route == ('GET', '/api/info'):
                return self.send_json(chain_info(ws, q.get('chain', '')))
            if route == ('POST', '/api/build'):
                return self.send_json(make(ws, body.get('chain', '')))
            if route == ('POST', '/api/flash'):
                return self.send_json(make(ws, body.get('chain', ''), 'flash'))
            if route == ('GET', '/api/firmware'):  # ?chain=<name>&format=hex|bin: the firmware to flash, as a file
                chain, fmt = q.get('chain', ''), q.get('format', 'hex')
                return self.send_file(firmware_file(ws, chain, fmt), 'application/octet-stream',
                                      download='pedal-%s.%s' % (check_name(chain), fmt))
            if route == ('GET', '/api/samples'):
                words = q.get('q', '').lower().split()
                hits = [s for s in samples(ws) if all(w in s.lower() for w in words)]
                dirs = ws.sample_dirs()
                if HOSTED:  # Not the server's folders: only whether there are any
                    dirs = [os.path.basename(d) for d in dirs]
                return self.send_json({'total': len(hits), 'samples': hits[:300], 'dirs': dirs})
            if route == ('POST', '/api/render'):
                return self.send_json(render(ws, body))
            if route == ('POST', '/api/live/start'):
                return self.send_json(live_start(ws, body))
            if route == ('POST', '/api/live/stop'):
                return self.send_json(live_stop(ws))
            if route == ('POST', '/api/live/chunk'):
                session = ws.live
                if not session:
                    return self.send_json({'error': 'not running'}, HTTPStatus.CONFLICT)
                data, status, errors = session.chunk(body.get('commands', []), body.get('frames', 2048))
                self.send_response(HTTPStatus.OK)
                self.send_header('Content-Type', 'application/octet-stream')
                self.send_header('Content-Length', str(len(data)))
                self.send_header('X-Live-State', status)
                self.send_header('X-Live-Errors', json.dumps(errors))
                self.end_headers()
                self.wfile.write(data)
                return None
            return self.send_json({'error': 'no such endpoint'}, HTTPStatus.NOT_FOUND)
        except (ValueError, OSError, subprocess.TimeoutExpired) as e:
            return self.send_json({'ok': False, 'error': str(e)}, HTTPStatus.BAD_REQUEST)

    def send_events(self):
        """The virtual pedal's console as server-sent events: one 'data:' per line, 'event: end' when it stops."""
        session = vpedal
        if not session:
            return self.send_json({'error': 'not running'}, HTTPStatus.CONFLICT)
        self.send_response(HTTPStatus.OK)
        self.send_header('Content-Type', 'text/event-stream')
        self.end_headers()
        q = session.listen()
        try:
            self.wfile.write(b': connected\n\n')
            self.wfile.flush()
            while True:
                try:
                    line = q.get(timeout=10)
                except queue.Empty:
                    self.wfile.write(b': ping\n\n')  # Finds out when the page has gone
                    self.wfile.flush()
                    continue
                if line is None:
                    self.wfile.write(b'event: end\ndata: \n\n')
                    self.wfile.flush()
                    return None
                self.wfile.write(('data: ' + line + '\n\n').encode())
                self.wfile.flush()
        except OSError:
            return None  # The page closed the stream
        finally:
            session.unlisten(q)

    def do_GET(self):
        if self.path.startswith('/api/'):
            return self.handle_api('GET')
        if HOSTED:
            self.token()  # The page's own load gives the cookie: its first API calls, at once, then share one workspace
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith('/api/'):
            return self.handle_api('POST')
        self.send_error(HTTPStatus.NOT_FOUND)


# ---- Hosted: tidying up ----

def housekeeping(expire_days):
    """Every half minute: stops live renders nobody is listening to, forgets workspaces not used for an hour (their
    folders stay), and every hour or so deletes renders older than a day and, with --expire-days, workspaces
    nobody has opened for that long."""
    last_sweep = 0
    while True:
        time.sleep(30)
        now = time.time()
        with workspaces_lock:
            items = list(workspaces.items())
        for key, ws in items:
            session = ws.live
            if session and now - session.used > LIVE_IDLE:
                with ws.live_lock:
                    if ws.live is session:
                        session.close()
                        ws.live = None
            if now - ws.seen > 3600 and not ws.live:
                with workspaces_lock:
                    workspaces.pop(key, None)
        if now - last_sweep < 3600:
            continue
        last_sweep = now
        for f in os.listdir(CACHE) if os.path.isdir(CACHE) else []:
            path = os.path.join(CACHE, f)
            try:
                if now - os.path.getmtime(path) > 86400:
                    os.remove(path)
            except OSError:
                pass
        if expire_days:
            for key in os.listdir(WORKSPACES):
                path = os.path.join(WORKSPACES, key)
                with workspaces_lock:
                    in_use = key in workspaces
                if (not in_use and re.match(r'^[0-9a-f]{32}$', key) and os.path.isdir(path)
                        and now - os.path.getmtime(path) > expire_days * 86400):
                    shutil.rmtree(path, ignore_errors=True)


def main():
    global HOSTED, WORKSPACES, MAX_UPLOAD, MAX_LIVE
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--port', type=int, default=8000)
    ap.add_argument('--bind', default='127.0.0.1',
                    help='address to listen on. Hosted, keep the default and put a reverse proxy (HTTPS, logins) in front')
    ap.add_argument('--samples', action='append', default=[],
                    help='folder of WAV/MP3/FLAC files to offer as render inputs (repeatable). '
                         'Default: the repository\'s samples folder and IDMT-SMT-GUITAR_V2 next to the '
                         'repository, those that exist')
    ap.add_argument('--hosted', action='store_true',
                    help='a website for many people: a workspace each, and no virtual pedal, flashing or PC benchmark')
    ap.add_argument('--workspaces', default=os.path.join(REPO, 'workspaces'),
                    help='hosted: the folder of workspaces (default: workspaces/ in the repository, git-ignored)')
    ap.add_argument('--expire-days', type=float, default=0,
                    help='hosted: delete workspaces nobody has opened for this many days (default: keep them)')
    ap.add_argument('--max-live', type=int, default=MAX_LIVE, help='hosted: live renders at once, everyone together')
    ap.add_argument('--max-upload-mb', type=int, default=50, help='hosted: largest sample file to import')
    args = ap.parse_args()
    if not args.samples and not args.hosted:
        os.makedirs(RECORDINGS, exist_ok=True)  # So samples/ exists, and recordings show up as samples
    dirs = args.samples or [os.path.join(REPO, 'samples'), os.path.join(os.path.dirname(REPO), 'IDMT-SMT-GUITAR_V2')]
    sample_dirs.extend(os.path.abspath(d) for d in dirs if os.path.isdir(d))

    if args.hosted:
        HOSTED = True
        WORKSPACES = os.path.abspath(args.workspaces)
        if os.path.realpath(WORKSPACES).startswith(os.path.realpath(HERE) + os.sep):
            sys.exit('--workspaces must not be inside %s: the server would offer its files to anyone' % HERE)
        os.makedirs(WORKSPACES, exist_ok=True)
        if not shutil.which('node'):
            print('Warning: no Node.js (node): saving chains will fail. Install it (apt install nodejs)')
        MAX_LIVE, MAX_UPLOAD = args.max_live, args.max_upload_mb * 2**20
        threading.Thread(target=housekeeping, args=(args.expire_days,), daemon=True).start()

    server = ThreadingHTTPServer((args.bind, args.port), Handler)
    server.daemon_threads = True
    if HOSTED:
        print('Denistone Pedal Creator, hosted: http://%s:%d  (put a reverse proxy with HTTPS and logins in front)' % (args.bind, args.port))
        print('Workspaces: %s' % WORKSPACES)
    else:
        print('Denistone Pedal Creator: http://localhost:%d  (Chrome or Edge, for Web Serial)' % args.port)
    print('Samples: %s' % (', '.join(sample_dirs) or 'none (use --samples DIR)'))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
