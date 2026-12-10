#!/usr/bin/env python3
"""Local helper for the web app: serves the page and does what a browser can't.

    python3 software/tools/web/serve.py [--port 8000] [--samples DIR ...]

then open http://localhost:8000 in Chrome or Edge (Web Serial needs one of them).

The page talks to the pedal itself, over Web Serial. This helper only:
  - lists, reads and writes chain files (app/chains/<name>.cpp)
  - lists the modules a chain can use (found in the effects' headers)
  - builds and flashes the firmware (make / make flash CHAIN=<name>)
  - renders audio through a chain with the PC render tool, and lists sample WAVs to render

It listens on 127.0.0.1 only, and uses nothing outside the Python standard library.
"""
import argparse
import hashlib
import json
import os
import re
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
FIRMWARE = os.path.join(SOFTWARE, 'stm32h7b0vbt6_guitar_pedal')
RENDER = os.path.join(SOFTWARE, 'tools', 'render', 'render.sh')
CACHE = os.path.join(HERE, 'cache')  # Rendered WAVs, served as /cache/...; safe to delete

GRAPH_MARK = '// graph: '  # First line of a chain made by the chain editor
NAME_RE = re.compile(r'^[a-z][a-z0-9_]{0,23}$')
GENERATORS = ['gen:pluck', 'gen:sine', 'gen:sweep', 'gen:noise', 'gen:impulse']

sample_dirs = []
make_lock = threading.Lock()  # One build or flash at a time: they share the firmware's build folder


# ---- Chains ----

def chain_names():
    return sorted(f[:-4] for f in os.listdir(CHAINS) if f.endswith('.cpp'))


def chain_path(name):
    if not NAME_RE.match(name or ''):
        raise ValueError('chain names are lowercase letters, digits and _, starting with a letter')
    return os.path.join(CHAINS, name + '.cpp')


def read_chain(name):
    with open(chain_path(name)) as f:
        source = f.read()
    graph = None
    first = source.split('\n', 1)[0]
    if first.startswith(GRAPH_MARK):
        graph = json.loads(first[len(GRAPH_MARK):])
    return {'name': name, 'source': source, 'graph': graph}


def write_chain(name, source, overwrite):
    path = chain_path(name)
    if not source.startswith(GRAPH_MARK):
        raise ValueError('only chains made by the chain editor can be written')
    if os.path.exists(path):
        with open(path) as f:
            existing = f.readline()
        if not existing.startswith(GRAPH_MARK):
            raise ValueError("'%s' is a hand-written chain: save under another name" % name)
        if not overwrite:
            raise ValueError("'%s' exists" % name)
    with open(path, 'w') as f:
        f.write(source)


# ---- Modules a chain can use ----

CLASS_RE = re.compile(r'^class\s+(\w+)\s*:\s*public\s+(\w+)', re.M)


def modules():
    """Every concrete Effect or Source whose constructor takes just a name, plus Mixer."""
    found = {}  # class -> (base, header, description, extra-arg constructor?)
    for root in (os.path.join(PEDAL, 'effects'), os.path.join(PEDAL, 'lib', 'dsp')):
        for dirpath, _, files in os.walk(root):
            for f in sorted(files):
                if not f.endswith('.h'):
                    continue
                path = os.path.join(dirpath, f)
                with open(path) as fh:
                    text = fh.read()
                header = os.path.relpath(path, PEDAL)
                first = text.split('\n', 1)[0]
                desc = first[3:].strip() if first.startswith('// ') else ''
                for m in CLASS_RE.finditer(text):
                    cls, base = m.group(1), m.group(2)
                    needs_more = re.search(r'\b%s\s*\(\s*const char\s*\*\s*\w+\s*,' % cls, text) is not None
                    found[cls] = (base, header, desc, needs_more)

    def kind(cls):
        seen = set()
        while cls in found and cls not in seen:
            seen.add(cls)
            cls = found[cls][0]
        return {'Effect': 'effect', 'Source': 'source'}.get(cls)

    out = []
    for cls, (base, header, desc, needs_more) in sorted(found.items()):
        k = 'mixer' if cls == 'Mixer' else kind(cls)
        if k and not needs_more:
            out.append({'cls': cls, 'kind': k, 'header': header, 'desc': desc})
    return out


# ---- Build, flash, render ----

def run(cmd, cwd=None, timeout=600):
    start = time.time()
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout)
    return {'ok': p.returncode == 0, 'code': p.returncode, 'out': p.stdout, 'err': p.stderr,
            'seconds': round(time.time() - start, 1)}


def make(chain, target=None):
    chain_path(chain)
    cmd = ['make', '-j8', 'CHAIN=' + chain] + ([target] if target else [])
    with make_lock:
        r = run(cmd, cwd=FIRMWARE)
    # Keep the log short: the size table and any errors/warnings
    lines = (r['out'] + r['err']).splitlines()
    keep = [l for l in lines if len(l) < 300 and re.search(r'error|warning|Error|text\s+data|build/pedal\.elf|Verified|\*\* ', l)]
    r['log'] = '\n'.join(keep[-60:]) if r['ok'] else '\n'.join(lines[-80:])
    size = re.search(r'^\s*(\d+)\s+(\d+)\s+(\d+)\s+\d+\s+\w+\s+build/pedal\.elf', r['out'], re.M)
    if size:
        r['flash'] = int(size.group(1)) + int(size.group(2))
        r['ram'] = int(size.group(2)) + int(size.group(3))
    return r


def chain_info(chain):
    """The chain's parameters and default state, as the pedal would print for `list` and `dump`."""
    chain_path(chain)
    return run([RENDER, chain, '--cmd', 'list', '--cmd', 'dump'], timeout=600)


def resolve_sample(rel):
    for d in sample_dirs:
        path = os.path.realpath(os.path.join(d, rel))
        if path.startswith(os.path.realpath(d) + os.sep) and os.path.isfile(path):
            return path
    raise ValueError('no such sample: %s' % rel)


_samples_cache = None


def samples():
    global _samples_cache
    if _samples_cache is None:
        out = []
        for d in sample_dirs:
            for dirpath, _, files in os.walk(d):
                for f in files:
                    if f.lower().endswith('.wav'):
                        out.append(os.path.relpath(os.path.join(dirpath, f), d))
        _samples_cache = sorted(out)
    return _samples_cache


def render(req):
    chain = req.get('chain', '')
    chain_path(chain)
    source = req.get('input', 'gen:pluck')
    if source.startswith('gen:'):
        if source.split(':')[0] + ':' + source.split(':')[1] not in GENERATORS:
            raise ValueError('unknown generator')
        inp = source
    elif source.startswith('sample:'):
        inp = resolve_sample(source[len('sample:'):])
    else:
        raise ValueError('input is gen:... or sample:<path>')

    args = [RENDER, chain]
    for c in req.get('commands', []):
        c = c.strip()
        if c and not c.startswith('#') and not c.startswith('chain '):
            args += ['--cmd', c]
    for t, c in req.get('at', []):
        args += ['--at', str(float(t)), c]
    args += ['--len', str(float(req.get('len', 4))), '--tail', str(float(req.get('tail', 0)))]

    key = hashlib.sha1(json.dumps([args, inp, os.path.getmtime(inp) if os.path.isfile(inp) else 0]).encode()).hexdigest()[:16]
    os.makedirs(CACHE, exist_ok=True)
    dry, wet = os.path.join(CACHE, key + '-dry.wav'), os.path.join(CACHE, key + '-wet.wav')
    r = run(args + ['--dry', dry, inp, wet])
    if r['ok']:
        r['dry'] = '/cache/' + os.path.basename(dry)
        r['wet'] = '/cache/' + os.path.basename(wet)
    return r


# ---- HTTP ----

class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=HERE, **kw)

    def log_message(self, fmt, *args):
        if '/api/' in (args[0] if args else ''):
            sys.stderr.write('%s\n' % (fmt % args))

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

    def send_json(self, obj, status=HTTPStatus.OK):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def handle_api(self, method):
        url = urllib.parse.urlparse(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(url.query).items()}
        body = {}
        if method == 'POST':
            n = int(self.headers.get('Content-Length', 0))
            body = json.loads(self.rfile.read(n) or b'{}')
        route = (method, url.path)
        try:
            if route == ('GET', '/api/chains'):
                return self.send_json([{'name': n, 'generated': read_chain(n)['graph'] is not None}
                                       for n in chain_names()])
            if route == ('GET', '/api/chain'):
                return self.send_json(read_chain(q.get('name', '')))
            if route == ('POST', '/api/chain'):
                write_chain(body.get('name', ''), body.get('source', ''), body.get('overwrite', False))
                return self.send_json({'ok': True})
            if route == ('GET', '/api/modules'):
                return self.send_json(modules())
            if route == ('GET', '/api/info'):
                return self.send_json(chain_info(q.get('chain', '')))
            if route == ('POST', '/api/build'):
                return self.send_json(make(body.get('chain', '')))
            if route == ('POST', '/api/flash'):
                return self.send_json(make(body.get('chain', ''), 'flash'))
            if route == ('GET', '/api/samples'):
                words = q.get('q', '').lower().split()
                hits = [s for s in samples() if all(w in s.lower() for w in words)]
                return self.send_json({'total': len(hits), 'samples': hits[:300], 'dirs': sample_dirs})
            if route == ('POST', '/api/render'):
                return self.send_json(render(body))
            return self.send_json({'error': 'no such endpoint'}, HTTPStatus.NOT_FOUND)
        except (ValueError, OSError, subprocess.TimeoutExpired) as e:
            return self.send_json({'ok': False, 'error': str(e)}, HTTPStatus.BAD_REQUEST)

    def do_GET(self):
        if self.path.startswith('/api/'):
            return self.handle_api('GET')
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith('/api/'):
            return self.handle_api('POST')
        self.send_error(HTTPStatus.NOT_FOUND)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--port', type=int, default=8000)
    ap.add_argument('--samples', action='append', default=[],
                    help='folder of WAVs to offer as render inputs (repeatable). '
                         'Default: IDMT-SMT-GUITAR_V2 next to the repository, if it exists')
    args = ap.parse_args()
    dirs = args.samples or [os.path.join(os.path.dirname(REPO), 'IDMT-SMT-GUITAR_V2')]
    sample_dirs.extend(os.path.abspath(d) for d in dirs if os.path.isdir(d))

    server = ThreadingHTTPServer(('127.0.0.1', args.port), Handler)
    print('Pedal web app: http://localhost:%d  (Chrome or Edge, for Web Serial)' % args.port)
    print('Samples: %s' % (', '.join(sample_dirs) or 'none (use --samples DIR)'))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
