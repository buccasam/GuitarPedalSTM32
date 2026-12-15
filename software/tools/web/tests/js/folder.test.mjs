// The user's files and the built-in ones together (js/folder.js)
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { Library, MemoryStore, BrowserStore, FolderStore } from '../../js/folder.js';
import { writeChain, writeCommands } from '../../js/files.js';

const graph = { nodes: [{ id: 'in', type: 'input', x: 0, y: 0 }, { id: 'out', type: 'output', x: 0, y: 0 }],
  wires: [{ from: 'in', to: 'out', port: 0 }] };
const builtins = () => ({
  chain: { flinch: writeChain({ name: 'flinch', label: 'Flinch', graph }) },
  trigger: { default: writeCommands({ name: 'Default' }, ['set env1.level -40']) },
  preset: { 'flinch/stock': writeCommands({ name: 'Stock', chain: 'flinch' }, ['set flinch.duty 50']) },
});

test('built-in files are listed first, read-only, their names taken', async () => {
  const lib = new Library(new MemoryStore(), builtins());
  await lib.save('trigger', 'tele', writeCommands({ name: 'Tele bridge' }, ['set env1.level -20']));
  assert.deepEqual(await lib.list('trigger'), [
    { name: 'default', builtin: true, display: 'Default' },
    { name: 'tele', builtin: false, display: 'Tele bridge' },
  ]);
  await assert.rejects(lib.save('trigger', 'default', 'x'), /built in/);
  await assert.rejects(lib.remove('chain', 'flinch'), /built in/);
  await assert.rejects(lib.save('trigger', 'tele', 'x'), /exists/);
  await lib.save('trigger', 'tele', 'set env1.level -21\n', { overwrite: true });
  assert.equal(await lib.read('trigger', 'tele'), 'set env1.level -21\n');
  await assert.rejects(lib.save('trigger', 'Bad Name', 'x'), /lowercase/);
  assert.equal((await lib.list('chain'))[0].display, 'Flinch');
});

test('presets live in their chain\'s folder', async () => {
  const store = new MemoryStore();
  const lib = new Library(store, builtins());
  await lib.save('preset', 'warm', writeCommands({ name: 'Warm', chain: 'flinch' }, ['set flinch.duty 30']), { chain: 'flinch' });
  await lib.save('preset', 'warm', 'x', { chain: 'mine' });
  assert.ok(store.files.has('presets/flinch/warm.preset'));
  assert.ok(store.files.has('presets/mine/warm.preset'));
  assert.deepEqual((await lib.list('preset', 'flinch')).map((e) => [e.name, e.builtin]), [['stock', true], ['warm', false]]);
  assert.deepEqual((await lib.list('preset', 'mine')).map((e) => e.name), ['warm']);
  assert.deepEqual(await lib.list('preset', 'other'), []);
  await assert.rejects(lib.save('preset', 'x', 'x'), /belongs to a chain/);
  await lib.remove('preset', 'warm', 'mine');
  assert.deepEqual(await lib.list('preset', 'mine'), []);
});

test('only chain files go in chains/', async () => {
  const lib = new Library(new MemoryStore(), builtins());
  await assert.rejects(lib.save('chain', 'mine', 'int main() {}'), /not JSON/);
  await lib.save('chain', 'mine', writeChain({ name: 'mine', graph }));
  assert.deepEqual((await lib.list('chain')).map((e) => e.name), ['flinch', 'mine']);
});

test("this browser's storage keeps files between visits", async () => {
  const storage = new Map();
  const ls = { getItem: (k) => storage.get(k) ?? null, setItem: (k, v) => storage.set(k, v) };
  const lib = new Library(new BrowserStore(ls), builtins());
  await lib.save('envshape', 'swell', 'set env.attack 300\n');
  const again = new Library(new BrowserStore(ls), builtins());
  assert.equal(await again.read('envshape', 'swell'), 'set env.attack 300\n');
  assert.equal(again.where, 'this browser');
});

test('moving to a folder copies the user\'s files, never over theirs', async () => {
  const from = new Library(new MemoryStore(), builtins());
  await from.save('chain', 'mine', writeChain({ name: 'mine', graph }));
  await from.save('preset', 'warm', 'set a.b 1\n', { chain: 'mine' });
  await from.save('preset', 'hot', 'set a.b 2\n', { chain: 'flinch' });
  await from.save('trigger', 'tele', 'set env1.level -1\n');
  const to = new Library(new MemoryStore(), builtins());
  await to.save('trigger', 'tele', 'theirs\n');
  const copied = await from.copyTo(to);
  assert.deepEqual(copied.sort(), ['chains/mine.chain', 'presets/flinch/hot.preset', 'presets/mine/warm.preset']);
  assert.equal(await to.read('trigger', 'tele'), 'theirs\n');
});

// A stand-in for the browser's FileSystemDirectoryHandle: what FolderStore uses of it
class FakeDir {
  constructor(name) { this.name = name; this.kind = 'directory'; this.items = new Map(); }
  async getDirectoryHandle(name, { create = false } = {}) {
    if (!this.items.has(name)) { if (!create) throw new Error('NotFoundError'); this.items.set(name, new FakeDir(name)); }
    return this.items.get(name);
  }
  async getFileHandle(name, { create = false } = {}) {
    if (!this.items.has(name)) { if (!create) throw new Error('NotFoundError'); this.items.set(name, { kind: 'file', text: '' }); }
    const f = this.items.get(name);
    return { kind: 'file', getFile: async () => ({ text: async () => f.text }),
      createWritable: async () => { let buf = ''; return { write: async (t) => { buf += t; }, close: async () => { f.text = buf; } }; } };
  }
  async removeEntry(name) { if (!this.items.delete(name)) throw new Error('NotFoundError'); }
  async *entries() { for (const [k, v] of this.items) yield [k, v]; }
}

test('a folder on the computer: subfolders made as needed, files read back, listed and removed', async () => {
  const root = new FakeDir('My pedals');
  const lib = new Library(new FolderStore(root), builtins());
  assert.equal(lib.where, 'My pedals');
  assert.deepEqual(await lib.list('preset', 'flinch').then((l) => l.map((e) => e.name)), ['stock']);
  await lib.save('preset', 'warm', '# name: Warm\nset a.b 1\n', { chain: 'flinch' });
  await lib.save('trigger', 'tele', 'set env1.level -3\n');
  assert.ok(root.items.get('presets').items.get('flinch').items.has('warm.preset'));
  assert.equal(await lib.read('preset', 'warm', 'flinch'), '# name: Warm\nset a.b 1\n');
  assert.deepEqual((await lib.list('preset', 'flinch')).map((e) => [e.name, e.display]), [['stock', 'Stock'], ['warm', 'Warm']]);
  assert.deepEqual((await lib.list('envshape')), []);  // No envshapes/ folder yet
  await lib.remove('trigger', 'tele');
  assert.equal(await lib.exists('trigger', 'tele'), false);
});

test('samples and builds: only in a folder, never outside their own folder', async () => {
  const lib = new Library(new MemoryStore(), builtins());
  await lib.writeFile('builds', 'mine.hex', ':00000001FF\n');
  await lib.writeFile('samples', 'riff.wav', 'RIFF');
  await lib.writeFile('samples', 'notes.txt', 'x');
  assert.deepEqual(await lib.listFiles('samples', ['.wav', '.flac']), ['riff.wav']);
  assert.equal(await lib.readFile('samples', 'riff.wav'), 'RIFF');
  await assert.rejects(lib.writeFile('samples', '../chains/x.chain', 'x'), /not a file name/);
  await assert.rejects(lib.readFile('samples', '.hidden'), /not a file name/);
  const ls = { getItem: () => null, setItem: () => {} };
  const browser = new Library(new BrowserStore(ls), builtins());
  assert.equal(browser.binary, false);
  assert.deepEqual(await browser.listFiles('samples', ['.wav']), []);
  await assert.rejects(browser.writeFile('builds', 'x.hex', 'x'), /choose a folder/);
});

test('chain folders: in the chain file, empty ones kept, only empty ones removed', async () => {
  const lib = new Library(new MemoryStore(), builtins());
  assert.deepEqual(await lib.chainFolders(), []);
  await lib.addChainFolder('Live set');
  await assert.rejects(lib.addChainFolder('live SET'), /already/);
  await assert.rejects(lib.addChainFolder('../x'), /folder name/);
  await lib.save('chain', 'mine', writeChain({ name: 'mine', folder: 'Studio', graph }));
  assert.deepEqual(await lib.chainFolders(), ['Live set', 'Studio']);
  const mine = (await lib.list('chain')).find((e) => e.name === 'mine');
  assert.equal(mine.folder, 'Studio');
  assert.equal((await lib.list('chain')).find((e) => e.name === 'flinch').folder, '');
  await assert.rejects(lib.removeChainFolder('Studio'), /has chains/);
  await lib.removeChainFolder('Live set');
  assert.deepEqual(await lib.chainFolders(), ['Studio']);
  // Moving to a folder on the computer takes the folders along
  const other = new Library(new MemoryStore(), builtins());
  await lib.addChainFolder('Empty one');
  await lib.copyTo(other);
  assert.deepEqual(await other.chainFolders(), ['Empty one', 'Studio']);
});
