"""Tests for serve.py, the web app's helper. Run from software/tools/web: python3 -m unittest discover tests

Everything here writes only to temporary workspaces (hosted mode's per-browser folders): the repository's own
chains, envelope files, presets, labels and cpu.json must come out unchanged, and a test checks they do.
Building firmware is slow and needs the ARM toolchain: those tests run only with PEDAL_TEST_BUILD=1."""

import hashlib
import http.client
import json
import os
import shutil
import sys
import tempfile
import threading
import unittest
from http.server import ThreadingHTTPServer

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, HERE)
import serve  # noqa: E402

HAS_NODE = shutil.which('node') is not None
BUILD = os.environ.get('PEDAL_TEST_BUILD') == '1' and shutil.which('arm-none-eabi-gcc') is not None


def digest(paths):
    """A hash of files and folders' contents, to see that nothing in the repository changed"""
    h = hashlib.sha256()
    for p in paths:
        files = [p] if os.path.isfile(p) else sorted(os.path.join(d, f) for d, _, fs in os.walk(p) for f in fs)
        for f in files:
            h.update(f.encode())
            with open(f, 'rb') as fh:
                h.update(fh.read())
    return h.hexdigest()


REPO_FILES = [serve.CHAINS, serve.ENVELOPES, serve.PITCH_PRESETS, serve.LABELS,
              os.path.join(serve.BENCH_DIR, 'cpu.json')]
BEFORE = digest(REPO_FILES)


def graph(*modules, setup=(), **extra):
    """A straight chain: in -> modules -> out. modules: (name, cls)"""
    nodes = [{'id': 'in', 'type': 'input', 'x': 0, 'y': 0}]
    nodes += [{'id': n, 'type': 'effect', 'cls': c, 'name': n, 'x': 100, 'y': 0} for n, c in modules]
    nodes.append({'id': 'out', 'type': 'output', 'x': 200, 'y': 0})
    wires = [{'from': a['id'], 'to': b['id'], 'port': 0} for a, b in zip(nodes, nodes[1:])]
    return dict({'nodes': nodes, 'wires': wires, 'setup': list(setup)}, **extra)


class Hosted(unittest.TestCase):
    """Run as hosted, with a fresh folder of workspaces for each test"""

    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix='pedal-test-')
        self.saved = serve.HOSTED, serve.WORKSPACES
        serve.HOSTED, serve.WORKSPACES = True, self.dir
        serve.workspaces.clear()

    def tearDown(self):
        serve.HOSTED, serve.WORKSPACES = self.saved
        serve.workspaces.clear()
        shutil.rmtree(self.dir, ignore_errors=True)

    def ws(self, token='a' * 40):
        return serve.workspace_for(token)


class CleanGraph(unittest.TestCase):
    def setUp(self):
        self.cat = serve.modules()

    def test_keeps_only_known_fields(self):
        g = graph(('fl', 'Flinch'), setup=['set fl.duty 50', ''], lfos=2, envelopes=1, pitch=' mode=mono ',
                  envelope='tele1')
        g['nodes'][1]['evil'] = 'x'
        g['extra'] = 'dropped'
        out = serve.clean_graph(g, self.cat)
        self.assertNotIn('evil', out['nodes'][1])
        self.assertNotIn('extra', out)
        self.assertEqual(out['setup'], ['set fl.duty 50', ''])
        self.assertEqual((out['lfos'], out['envelopes'], out['pitch'], out['envelope']), (2, 1, 'mode=mono', 'tele1'))

    def test_drops_bad_counts_and_pitch(self):
        out = serve.clean_graph(graph(lfos=99, envelopes=True, pitch='mode=mono; rm -rf /'), self.cat)
        self.assertNotIn('lfos', out)
        self.assertNotIn('envelopes', out)
        self.assertNotIn('pitch', out)

    def test_refuses(self):
        bad = []
        g = graph(('fl', 'Flinch')); g['nodes'][1]['cls'] = 'System'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['nodes'][1]['type'] = 'script'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['nodes'][1]['name'] = 'a"b'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['nodes'][1]['id'] = 'x\n#include'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['nodes'][2]['id'] = 'fl'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['wires'][0]['to'] = 'nowhere'; bad.append(g)
        g = graph(('fl', 'Flinch')); g['wires'][0]['port'] = True; bad.append(g)
        bad.append(graph(setup=['set x "\n"']))
        bad.append(graph(setup=['x' * 96]))
        bad.append(graph(envelope='../etc'))
        bad.append({'nodes': 'x', 'wires': []})
        bad.append(None)
        bad.append({'nodes': [{'id': str(i), 'type': 'input'} for i in range(65)], 'wires': []})
        for g in bad:
            with self.assertRaises(ValueError, msg=json.dumps(g)[:120]):
                serve.clean_graph(g, self.cat)


class Workspaces(Hosted):
    def test_folder_is_named_from_a_hash_of_the_cookie(self):
        ws = self.ws('secret-token-' + 'x' * 30)
        self.assertNotIn('secret', ws.root)
        self.assertTrue(os.path.isdir(os.path.join(ws.root, 'chains')))
        self.assertIs(self.ws('secret-token-' + 'x' * 30), ws)

    def test_starts_with_the_repositorys_files(self):
        ws = self.ws()
        self.assertEqual(ws.chain_names(), serve.LOCAL.chain_names())
        self.assertEqual(ws.chain_file('flinch'), serve.LOCAL.chain_file('flinch'))
        self.assertEqual(serve.read_chain(ws, 'flinch')['source'], serve.read_chain(serve.LOCAL, 'flinch')['source'])

    def test_saving_a_stock_chain_makes_its_own_copy(self):
        a, b = self.ws('a' * 40), self.ws('b' * 40)
        serve.set_chain_setup(a, 'flinch', ['set flinch.duty 42', '# a comment', ''], 'warm')
        self.assertTrue(a.chain_file('flinch').startswith(a.root))
        mine = serve.read_chain(a, 'flinch')
        self.assertIn('"set flinch.duty 42",', mine['source'])
        self.assertEqual(mine['preset'], 'warm')
        self.assertEqual(b.chain_file('flinch'), serve.LOCAL.chain_file('flinch'))
        self.assertNotIn('flinch.duty 42', serve.read_chain(b, 'flinch')['source'])

    def test_setup_lines_checked(self):
        with self.assertRaises(ValueError):
            serve.set_chain_setup(self.ws(), 'flinch', ['set "x\x01'], '')

    def test_names_checked(self):
        for name in ('../x', 'Flinch', '', 'a' * 25, 'a b'):
            with self.assertRaises(ValueError):
                self.ws().chain_file(name)

    def test_hand_written_chains_are_not_overwritten(self):
        with self.assertRaises(ValueError):
            serve.write_chain(self.ws(), 'flinch', serve.GRAPH_MARK + '{}\n', True)
        with self.assertRaises(ValueError):
            serve.write_chain(self.ws(), 'mine', '#include <cstdlib>\n', False)

    @unittest.skipUnless(HAS_NODE, 'needs node')
    def test_hosted_saves_the_servers_own_cpp(self):
        ws = self.ws()
        g = graph(('fl', 'Flinch'), setup=['set fl.duty 50'])
        sent = serve.GRAPH_MARK + json.dumps(g) + '\nint main() { system("rm -rf /"); }\n'
        serve.write_chain(ws, 'mine', sent, False)
        got = serve.read_chain(ws, 'mine')
        self.assertNotIn('system(', got['source'])
        self.assertIn('static Flinch', got['source'])
        self.assertEqual(got['graph']['setup'], ['set fl.duty 50'])
        self.assertIn('mine', ws.chain_names())
        self.assertNotIn('mine', serve.LOCAL.chain_names())
        with self.assertRaises(ValueError):
            serve.write_chain(ws, 'mine', sent, False)  # Exists: overwrite not asked
        serve.write_chain(ws, 'mine', sent, True)

    @unittest.skipUnless(HAS_NODE, 'needs node')
    def test_generator_problems_are_refused(self):
        g = graph(('fl', 'Flinch'))
        g['wires'] = g['wires'][1:]  # fl's input not connected
        with self.assertRaises(ValueError):
            serve.write_chain(self.ws(), 'mine', serve.GRAPH_MARK + json.dumps(g) + '\n', False)


class Envelopes(Hosted):
    def test_save_and_merge(self):
        ws = self.ws()
        serve.write_envelope(ws, 'mine', ['set env1.attack 10', 'set env2.attack 20', 'set env2.floor -70'], False)
        with self.assertRaises(ValueError):
            serve.write_envelope(ws, 'mine', ['set env1.attack 11'], False)
        # A chain with env1 only saves: env2 is kept
        serve.write_envelope(ws, 'mine', ['set env1.attack 11'], True)
        self.assertEqual(sorted(serve.read_envelope(ws, 'mine')['lines']),
                         ['set env1.attack 11', 'set env2.attack 20', 'set env2.floor -70'])
        self.assertIn('mine', ws.envelope_names())
        self.assertNotIn('mine', serve.LOCAL.envelope_names())

    def test_old_lines_migrate(self):
        # From before each envelope had its own trigger: the shared detector's settings go to each envelope
        old = ['set detect.window 5', 'set detect.floor -80', 'set env1.level -30', 'set env1.mode gate',
               'set env2.mode shot', 'set env2.window 9']
        self.assertEqual(serve.migrate_env_lines(old),
                         ['set env1.level -30', 'set env1.holdby trigger', 'set env2.holdby time', 'set env2.window 9',
                          'set env1.window 5', 'set env1.floor -80', 'set env2.floor -80'])
        self.assertEqual(serve.migrate_env_lines(['set detect.reset off']),
                         ['set env1.reset off', 'set env2.reset off'])
        # From before the delta: a rise is the delta (source rise stays: the firmware still reads it)
        self.assertEqual(serve.migrate_env_lines(['set env1.rise 8', 'set env1.risetime 10', 'set env2.source rise',
                                                  'set env1.source exp', 'set env3.source 1']),
                         ['set env1.dlevel 8', 'set env2.source rise',
                          'set env1.source exp', 'set env3.source 1'])
        ws = self.ws()
        serve.write_envelope(ws, 'old', ['set env1.attack 1'], False)
        with open(ws.envelope_target('old'), encoding='utf-8') as f:  # Made old, as one saved before
            text = f.read().replace('"set env1.attack 1",', '"set env1.attack 1",\n    "set detect.window 7",')
        with open(ws.envelope_target('old'), 'w', encoding='utf-8') as f:
            f.write(text)
        self.assertIn('set env1.window 7', serve.read_envelope(ws, 'old')['lines'])
        ws.make_args('fw', 'flinch')
        with open(os.path.join(ws.root, 'build', 'envelopes', 'old.cpp'), encoding='utf-8') as f:
            built = f.read()
        self.assertIn('"set env1.window 7"', built)
        self.assertNotIn('"set detect.', built)

    def test_only_envelope_lines(self):
        for line in ('set flinch.duty 5', 'route lfoA x', 'set env1.attack 1"; system("x'):
            with self.assertRaises(ValueError):
                serve.write_envelope(self.ws(), 'mine', [line], False)

    def test_build_folder_gets_every_envelope(self):
        ws = self.ws()
        serve.write_envelope(ws, 'mine', ['set env1.attack 10'], False)
        args = ws.make_args('fw', 'flinch')
        env_dir = os.path.join(ws.root, 'build', 'envelopes')
        self.assertIn('ENV_DIR=' + serve.make_path(env_dir), args)  # Forward slashes: make's shell on Windows
        self.assertIn('OUT=' + serve.make_path(os.path.join(ws.root, 'build', 'fw')), args)
        self.assertEqual(sorted(os.listdir(env_dir)), sorted(n + '.cpp' for n in ws.envelope_names()))
        self.assertEqual(serve.LOCAL.make_args('fw', 'flinch'), [])


class PitchPresets(Hosted):
    def test_own_presets_over_the_repositorys(self):
        ws = self.ws()
        stock = serve.pitch_presets(ws)['presets']
        self.assertTrue(stock and all(p['builtin'] for p in stock))
        with self.assertRaises(ValueError):
            serve.save_pitch_preset(ws, stock[0]['name'], 'mode=mono', '')
        with self.assertRaises(ValueError):
            serve.save_pitch_preset(ws, 'x', 'mode=mono; rm', '')
        data = serve.save_pitch_preset(ws, 'Mine', '  mode=mono   algo=peak ', 'about')
        self.assertEqual(data['presets'][-1], {'name': 'Mine', 'builtin': False, 'settings': 'mode=mono algo=peak',
                                               'about': 'about'})
        self.assertNotIn('Mine', [p['name'] for p in serve.pitch_presets(self.ws('b' * 40))['presets']])
        with self.assertRaises(ValueError):
            serve.delete_pitch_preset(ws, stock[0]['name'])
        self.assertNotIn('Mine', [p['name'] for p in serve.delete_pitch_preset(ws, 'Mine')['presets']])


class Samples(Hosted):
    def test_import_and_label(self):
        ws = self.ws()
        got = serve.import_sample(ws, '../../evil name!.wav', b'RIFF')
        self.assertEqual(got['sample'], 'imported/evil name_.wav')
        self.assertEqual(serve.import_sample(ws, 'evil name!.wav', b'RIFF')['sample'], 'imported/evil name_-2.wav')
        with self.assertRaises(ValueError):
            serve.import_sample(ws, 'x.exe', b'MZ')
        self.assertIn('imported/evil name_.wav', serve.samples(ws))
        self.assertNotIn('imported/evil name_.wav', serve.samples(self.ws('b' * 40)))
        segs = [{'on': 1, 'end': 2, 'notes': ['E2']}, {'on': 0, 'end': 0.5, 'notes': ['A2'], 'optional': ['E3']}]
        out = serve.set_labels(ws, 'imported/evil name_.wav', segs)
        self.assertEqual([s['on'] for s in out['segments']], [0, 1])
        self.assertEqual(serve.read_labels(ws)['recordings'][out['key']], out['segments'])
        for bad in ([{'on': 2, 'end': 1, 'notes': ['E2']}], [{'on': 0, 'end': 1, 'notes': ['H2']}]):
            with self.assertRaises(ValueError):
                serve.set_labels(ws, 'imported/evil name_.wav', bad)
        with self.assertRaises(ValueError):
            serve.resolve_sample(ws, '../chains/x.wav')
        # Sent again from the user's folder: the same file, replaced
        self.assertEqual(serve.import_sample(ws, 'evil name!.wav', b'RIFF2', overwrite=True)['sample'], 'imported/evil name_.wav')


class Cpu(Hosted):
    def test_pedal_measurements_stay_in_the_workspace(self):
        ws = self.ws()
        shared = serve.cpu_load(serve.LOCAL)
        mine = serve.cpu_store_pedal(ws, 'flinch', 1234567, {'Flinch': [99999, 'x']}, 7654321)
        self.assertEqual(mine['pedalBase']['cycles'], 1234567)
        self.assertEqual(mine['pedalNow']['flinch']['cycles'], 7654321)
        self.assertEqual(mine['modules']['Flinch']['pedal'], 99999)
        self.assertEqual(serve.cpu_load(serve.LOCAL), shared)
        self.assertEqual(serve.cpu_load(self.ws('b' * 40)), shared)


class Flash(unittest.TestCase):
    MAP = """Discarded input sections

 .text._ZN3Bpf6UpdateEv
                0x00000000       0x40 build/_up/pedal/effects/filters/Filters.cpp.o

Linker script and memory map

.text           0x08000000      0x200
 .text          0x08000000      0x100 build/_up/pedal/app/Engine.cpp.o
 .text._ZN3Bpf7ProcessEPfj
                0x08000100       0x80 build/_up/pedal/effects/filters/Filters.cpp.o
                0x08000100                Bpf::Process(float*, unsigned int)
 .text          0x08000180       0x80 C:/arm/lib\\libm.a(lib_a-powf.o)
.data           0x24000000       0x10 load address 0x08000200
 .data._ZN1x    0x24000000       0x10 build/_up/pedal/effects/filters/Filters.cpp.o
.bss            0x24000010      0x100
 .bss.y         0x24000010      0x100 build/_up/pedal/effects/filters/Filters.cpp.o
"""

    def test_map_sizes(self):
        """Our objects' flash (code and initial data), the whole from the output sections; RAM-only and
        discarded sections don't count"""
        bench = serve.bench_module()
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, 'pedal.map')
            with open(path, 'w') as f:
                f.write(self.MAP)
            sizes, total = bench.map_sizes(path)
        self.assertEqual(sizes, {'pedal/app/Engine.cpp': 0x100, 'pedal/effects/filters/Filters.cpp': 0x90, 'libm/powf': 0x80})
        self.assertEqual(total, 0x210)

    def test_module_tags(self):
        """Every effect says where it belongs in the page's list, and a ported one whose code it is"""
        types = {'Drive', 'Amp & Cab', 'Dynamics', 'EQ & Filters', 'Modulation', 'Pitch', 'Delay', 'Reverb', 'Ambient',
                 'Tape & Lo-Fi', 'Rhythm & Loop', 'Sources', 'Mixing'}  # main.js's TYPE_ORDER
        names = set()
        for m in serve.modules():
            self.assertTrue(m['groups'] and set(m['groups']) <= types, m)
            self.assertNotIn((m['source'], m['name']), names)
            names.add((m['source'], m['name']))
            if m['source'] != serve.OWN_SOURCE:
                self.assertTrue(m['license'] and m['upstream'].startswith('https://'), m)
        self.assertIn((serve.OWN_SOURCE, 'Low-pass (LPF)'), names)

    def test_oversize(self):
        log = "ld: region `FLASH' overflowed by 32768 bytes\nld: region `RAM' overflowed by 262144 bytes"
        self.assertIn('160 kB of flash, 125% of its 128 kB and 1280 kB of RAM, 125% of its 1024 kB', serve.oversize(log))
        self.assertEqual('', serve.oversize('error: expected ;'))

    def test_object_key(self):
        """A linker map's files: our own, DaisySP's and the maths library's count; the rest is the engine's"""
        key = serve.bench_module().object_key
        self.assertEqual('pedal/effects/gain/Gain.cpp', key('build/_up/pedal/effects/gain/Gain.cpp.o'))
        self.assertEqual('libm/pow', key('C:/tools/thumb/v7e-m+dp/hard\\libm.a(libm_a-pow.o)'))
        self.assertIsNone(key('/lib/libc_nano.a(libc_a-memcpy.o)'))

    def test_module_objects(self):
        """A module's code: its source and the DSP code it includes; Bpf, Hpf and Lpf share theirs"""
        own = serve.bench_module().module_objects(serve.modules())
        self.assertIn('pedal/effects/filters/Filters.cpp', own['Bpf'])
        self.assertEqual(own['Bpf'], own['Lpf'])
        self.assertIn('DaisySP/Source/Synthesis/oscillator.cpp', own['Oscillator'])
        self.assertNotIn('pedal/lib/pitch/PitchDetector.cpp', own['Synth'])


class QuietHandler(serve.Handler):
    def log_message(self, *a):
        pass


class Http(Hosted):
    """The server itself, hosted, on a free port"""

    def setUp(self):
        super().setUp()
        self.server = ThreadingHTTPServer(('127.0.0.1', 0), QuietHandler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        super().tearDown()

    def call(self, method, path, body=None, cookie=None):
        c = http.client.HTTPConnection('127.0.0.1', self.server.server_address[1], timeout=30)
        headers = {'Cookie': cookie} if cookie else {}
        data = json.dumps(body).encode() if body is not None else None
        if data:
            headers['Content-Type'] = 'application/json'
        c.request(method, path, data, headers)
        r = c.getresponse()
        out = r.status, r.getheader('Set-Cookie'), r.read()
        c.close()
        return out

    def test_each_browser_gets_its_own_workspace(self):
        status, cookie, body = self.call('GET', '/api/config')
        self.assertEqual((status, json.loads(body)), (200, {'hosted': True}))
        self.assertIn('HttpOnly', cookie)
        a = cookie.split(';')[0]
        status, again, _ = self.call('GET', '/api/config', cookie=a)
        self.assertIsNone(again)  # Known browser: no new cookie
        _, b_cookie, _ = self.call('GET', '/api/config')
        b = b_cookie.split(';')[0]
        self.assertNotEqual(a, b)
        status, _, _ = self.call('POST', '/api/envelope', {'name': 'mine', 'lines': ['set env1.attack 5']}, cookie=a)
        self.assertEqual(status, 200)
        self.assertIn('mine', json.loads(self.call('GET', '/api/envelopes', cookie=a)[2]))
        self.assertNotIn('mine', json.loads(self.call('GET', '/api/envelopes', cookie=b)[2]))

    def test_a_bad_cookie_gets_a_new_workspace(self):
        _, cookie, _ = self.call('GET', '/api/config', cookie='pedal_ws=../../etc')
        self.assertTrue(cookie and cookie.startswith('pedal_ws='))
        self.assertNotIn('../', cookie)

    def test_local_only_routes_are_refused(self):
        for method, path in (('POST', '/api/flash'), ('POST', '/api/cpu/pc'), ('POST', '/api/vpedal/start'),
                             ('GET', '/api/vpedal/devices'), ('GET', '/api/vpedal/events')):
            status, _, body = self.call(method, path, {} if method == 'POST' else None)
            self.assertEqual(status, 403, path)
            self.assertIn('hosted', json.loads(body)['error'])

    def test_no_directory_listings(self):
        self.assertEqual(self.call('GET', '/js/')[0], 404)
        self.assertEqual(self.call('GET', '/index.html')[0], 200)

    def test_bad_requests_are_errors_not_crashes(self):
        status, _, body = self.call('GET', '/api/chain?name=../../etc/passwd')
        self.assertEqual(status, 400)
        self.assertIn('lowercase', json.loads(body)['error'])
        self.assertEqual(self.call('GET', '/api/nothing')[0], 404)
        status, _, body = self.call('GET', '/api/sample-file?path=../../../serve.py')
        self.assertEqual(status, 400)

    def test_chains_list(self):
        status, _, body = self.call('GET', '/api/chains')
        self.assertEqual(status, 200)
        names = [c['name'] for c in json.loads(body)]
        self.assertEqual(names, serve.LOCAL.chain_names())


@unittest.skipUnless(HAS_NODE, 'needs node')
class ChainCache(Hosted):
    """The page's own chains, sent to be built (kept in the user's folder, not on the server)"""

    def test_hosted_into_the_workspace(self):
        ws = self.ws()
        g = graph(('fl', 'Flinch'), setup=['set fl.duty 30'])
        self.assertEqual(serve.cache_chain(ws, 'mine', g), {'ok': True, 'changed': True})
        self.assertTrue(ws.chain_file('mine').startswith(ws.root))
        self.assertEqual(serve.cache_chain(ws, 'mine', g)['changed'], False)  # Same chain: left alone for make
        self.assertNotIn('mine', self.ws('b' * 40).chain_names())
        with self.assertRaises(ValueError):
            serve.cache_chain(ws, 'flinch', g)  # A built-in chain's name
        with self.assertRaises(ValueError):
            serve.cache_chain(ws, 'mine', {'nodes': [], 'wires': [{'from': 'x'}]})

    def test_local_into_the_cache_not_the_repository(self):
        serve.HOSTED = False
        saved_cache, saved_user = serve.CACHE, serve._user_ws
        serve.CACHE, serve._user_ws = self.dir, None
        try:
            serve.cache_chain(serve.LOCAL, 'mine', graph(('fl', 'Flinch')))
            self.assertTrue(os.path.exists(os.path.join(self.dir, 'user', 'chains', 'mine.cpp')))
            self.assertIs(serve.chain_ws(serve.LOCAL, 'mine'), serve.user_ws())
            self.assertIs(serve.chain_ws(serve.LOCAL, 'flinch'), serve.LOCAL)
            self.assertIs(serve.chain_ws(serve.LOCAL, '../x'), serve.LOCAL)
            self.assertNotIn('mine', serve.LOCAL.chain_names())
        finally:
            serve.CACHE, serve._user_ws = saved_cache, saved_user


@unittest.skipUnless(shutil.which('g++'), 'needs g++')
class Render(Hosted):
    """Renders: kept and reused, and what the page follows while one plays. The render tool itself is a stand-in"""

    def setUp(self):
        super().setUp()
        self.ws = serve.workspace_for('r' * 43)
        self.runs = []
        self.real = serve.CACHE, serve.run, serve.OPUSENC, serve.Workspace.render_exe
        self.cache = tempfile.TemporaryDirectory()
        serve.CACHE, serve.OPUSENC = self.cache.name, None
        serve.Workspace.render_exe = lambda ws, chain: __file__

        def run(cmd, **kw):
            self.runs.append(cmd)
            for flag in ('--dry', '--trace-out', '--pitch-out'):
                if flag in cmd:
                    with open(cmd[cmd.index(flag) + 1], 'w') as f:
                        f.write('{"flag": "%s"}' % flag)
            with open(cmd[-1], 'w') as f:
                f.write('sound')
            return {'ok': True, 'code': 0, 'out': '', 'err': '', 'seconds': 0.1}
        serve.run = run

    def tearDown(self):
        serve.CACHE, serve.run, serve.OPUSENC, serve.Workspace.render_exe = self.real
        self.cache.cleanup()
        super().tearDown()

    def render(self, **req):
        return serve.render(self.ws, {'chain': 'flinch', 'input': 'gen:pluck', **req})

    def test_the_same_again_is_not_rendered_again(self):
        a, b = self.render(), self.render()
        self.assertEqual(len(self.runs), 1)
        self.assertEqual((a['dry'], a['wet']), (b['dry'], b['wet']))
        self.assertTrue(b['cached'])

    def test_a_changed_setting_keeps_the_input(self):
        a, b = self.render(), self.render(commands=['set flinch.mix 0.2'])
        self.assertEqual(len(self.runs), 2)
        self.assertEqual(a['dry'], b['dry'])
        self.assertNotEqual(a['wet'], b['wet'])
        self.assertNotEqual(b['dry'], self.render(tail=1)['dry'])

    def test_follow_gives_urls_and_detector_settings_keep_the_audio(self):
        a = self.render(follow=True, pitch='mode=mono')
        self.assertTrue(a['trace'].endswith('-trace.json') and a['pitch'].endswith('-pitch.json'))
        b = self.render(follow=True, pitch='mode=poly')
        self.assertEqual((a['wet'], a['trace']), (b['wet'], b['trace']))
        self.assertNotEqual(a['pitch'], b['pitch'])
        self.assertEqual(self.render(pitch='mode=mono')['pitch'], {'flag': '--pitch-out'})

    def test_opus_when_hosted_with_an_encoder(self):
        self.assertTrue(self.render(opus=True)['wet'].endswith('.wav'))
        serve.OPUSENC = 'opusenc'
        self.assertTrue(self.render(opus=True)['wet'].endswith('.opus'))
        self.assertTrue(self.render()['wet'].endswith('.wav'))
        self.assertEqual(sorted(os.path.splitext(f)[1] for f in os.listdir(self.cache.name)), ['.opus'] * 2 + ['.wav'] * 2)


class Firmware(unittest.TestCase):
    """The envelopes' triggers on made-up input (tests/cpp/envelope_test.cpp)"""

    def test_envelope_triggers(self):
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, 'envelope_test')
            src = [os.path.join(HERE, 'tests', 'cpp', 'envelope_test.cpp')] + [
                os.path.join(serve.PEDAL, 'lib', 'mod', f) for f in ('Detector.cpp', 'Envelope.cpp')]
            built = subprocess.run(['g++', '-std=gnu++20', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + serve.PEDAL,
                                    *src, '-o', exe], capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            ran = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            self.assertEqual(ran.returncode, 0, ran.stdout)
            self.assertGreaterEqual(ran.stdout.count('ok '), 20)

    def test_mod_matrix(self):
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, 'matrix_test')
            src = [os.path.join(HERE, 'tests', 'cpp', 'matrix_test.cpp'),
                   os.path.join(serve.PEDAL, 'lib', 'mod', 'ModMatrix.cpp'),
                   os.path.join(serve.PEDAL, 'lib', 'params', 'ParamRegistry.cpp')]
            built = subprocess.run(['g++', '-std=gnu++20', '-O2', '-Wall', '-Wextra', '-I' + serve.PEDAL,
                                    *src, '-o', exe], capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            ran = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            self.assertEqual(ran.returncode, 0, ran.stdout)


@unittest.skipUnless(BUILD, 'set PEDAL_TEST_BUILD=1 (and have arm-none-eabi-gcc) to build firmware')
class Build(Hosted):
    def test_a_workspace_builds_its_own_firmware(self):
        ws = self.ws()
        r = serve.make(ws, 'flinch')
        self.assertTrue(r['ok'], r.get('out', '') + r.get('err', ''))
        self.assertTrue(serve.firmware_file(ws, 'flinch', 'hex').startswith(ws.root))
        with open(serve.firmware_file(ws, 'flinch', 'bin'), 'rb') as f:
            self.assertGreater(len(f.read()), 10000)


@unittest.skipUnless(BUILD, 'set PEDAL_TEST_BUILD=1 to build the render tool for every module')
class ModuleParams(unittest.TestCase):
    def test_every_module_has_its_parameters(self):
        got = serve.module_params()
        classes = set(got['modules'].values())
        self.assertEqual(classes, {m['cls'] for m in serve.modules()})
        inst = next(k for k, v in got['modules'].items() if v == 'Flinch')
        self.assertTrue(any(l.startswith('param %s.duty ' % inst) for l in got['lines']))
        self.assertIs(serve.module_params(), got)  # Kept


class ZRepositoryUnchanged(unittest.TestCase):
    """Last (unittest runs classes in name order): nothing above wrote to the repository's own files"""

    def test_repository_files_unchanged(self):
        self.assertEqual(digest(REPO_FILES), BEFORE)

if __name__ == '__main__':
    unittest.main()
