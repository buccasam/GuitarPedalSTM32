// Where the user's files are kept (WORKFLOW.md, "Where the folder is"): a folder on their computer, chosen with
// the browser's folder picker (File System Access API, Chrome and Edge), or, until one is chosen, this browser's
// own storage. A Library puts the built-in files (from the server, read-only) and the user's together.
// The storage classes all do the same five things on paths like "presets/flinch/warm.preset".

import { KINDS, validName, validFolder, parseCommands, parseChain } from './files.js';

// ---- Storage ----

// In memory: for tests
export class MemoryStore {
  constructor() { this.files = new Map(); this.label = 'memory'; this.binary = true; }
  async list(dir) {
    const pre = dir + '/';
    return [...this.files.keys()].filter((p) => p.startsWith(pre) && !p.slice(pre.length).includes('/'))
      .map((p) => p.slice(pre.length));
  }
  async read(path) {
    if (!this.files.has(path)) throw new Error(`no ${path}`);
    return this.files.get(path);
  }
  async write(path, text) { this.files.set(path, text); }
  async readFile(path) { return this.read(path); }
  async remove(path) { this.files.delete(path); }
}

// This browser's storage (localStorage): until a folder is chosen, and in browsers without a folder picker
export class BrowserStore extends MemoryStore {
  constructor(storage = globalThis.localStorage, key = 'pedal.files') {
    super();
    this.storage = storage;
    this.key = key;
    this.label = 'this browser';
    this.binary = false;  // Samples and builds need a folder: this storage holds a few MB at most
    try { this.files = new Map(Object.entries(JSON.parse(storage.getItem(key) || '{}'))); } catch { /* empty */ }
  }
  save() { this.storage.setItem(this.key, JSON.stringify(Object.fromEntries(this.files))); }
  async write(path, text) { await super.write(path, text); this.save(); }
  async remove(path) { await super.remove(path); this.save(); }
}

// A folder on the computer (a FileSystemDirectoryHandle)
export class FolderStore {
  constructor(handle) { this.handle = handle; this.label = handle.name; this.binary = true; }
  async dirOf(path, create) {
    const parts = path.split('/');
    let d = this.handle;
    for (const p of parts.slice(0, -1)) d = await d.getDirectoryHandle(p, { create });
    return { d, name: parts.at(-1) };
  }
  async list(dir) {
    let d;
    try { ({ d } = await this.dirOf(dir + '/x', false)); } catch { return []; }
    const out = [];
    for await (const [name, h] of d.entries()) if (h.kind === 'file') out.push(name);
    return out;
  }
  async readFile(path) {  // A File (a Blob): samples, builds
    const { d, name } = await this.dirOf(path, false);
    return (await d.getFileHandle(name)).getFile();
  }
  async read(path) { return (await this.readFile(path)).text(); }
  async write(path, text) {
    const { d, name } = await this.dirOf(path, true);
    const w = await (await d.getFileHandle(name, { create: true })).createWritable();
    await w.write(text);
    await w.close();
  }
  async remove(path) {
    const { d, name } = await this.dirOf(path, false);
    await d.removeEntry(name);
  }
}

// A file's own name, nothing that leaves its folder
function safeFile(name) {
  if (!name || /[\\/]/.test(name) || name.startsWith('.')) throw new Error(`not a file name: ${name}`);
  return name;
}

// ---- The library: built-in files and the user's ----

const pathOf = (kind, name, chain) => {
  const k = KINDS[kind];
  if (!k) throw new Error(`no kind ${kind}`);
  if (kind === 'preset' && !validName(chain)) throw new Error('a preset belongs to a chain');
  return `${k.folder}/${kind === 'preset' ? chain + '/' : ''}${name}${k.ext}`;
};

// The display name in a file: a .chain's "label", a command file's "# name:"
function displayOf(kind, text, name) {
  try {
    if (kind === 'chain') return JSON.parse(text).label || name;
    return parseCommands(text).meta.name || name;
  } catch { return name; }
}

// A chain file's folder ('' for none)
function folderOf(text) {
  try {
    const f = JSON.parse(text).folder;
    return validFolder(f) ? f : '';
  } catch { return ''; }
}

const FOLDERS = 'chains/folders.json';  // The chain folders made, so an empty one stays

export class Library {
  // builtins: {chain: {name: text}, preset: {'<chain>/<name>': text}, envshape: {...}, trigger: {...}}
  constructor(store, builtins = {}) {
    this.store = store;
    this.builtins = { chain: {}, preset: {}, envshape: {}, trigger: {}, ...builtins };
  }

  get where() { return this.store.label; }

  builtinKey(kind, name, chain) { return kind === 'preset' ? `${chain}/${name}` : name; }
  isBuiltin(kind, name, chain) { return this.builtinKey(kind, name, chain) in this.builtins[kind]; }

  // [{name, display, builtin}], built-in first, each sorted
  async list(kind, chain = '') {
    const ext = KINDS[kind].ext;
    const dir = pathOf(kind, 'x', chain).split('/').slice(0, -1).join('/');
    const mine = (await this.store.list(dir)).filter((f) => f.endsWith(ext)).map((f) => f.slice(0, -ext.length))
      .filter((n) => validName(n) && !this.isBuiltin(kind, n, chain));
    const builtin = Object.keys(this.builtins[kind])
      .filter((k) => kind !== 'preset' || k.startsWith(chain + '/')).map((k) => (kind === 'preset' ? k.slice(chain.length + 1) : k));
    const entry = async (name, isBuiltin) => {
      const text = isBuiltin ? this.builtins[kind][this.builtinKey(kind, name, chain)] : await this.store.read(pathOf(kind, name, chain)).catch(() => '');
      const e = { name, builtin: isBuiltin, display: displayOf(kind, text, name) };
      if (kind === 'chain') e.folder = isBuiltin ? '' : folderOf(text);
      return e;
    };
    return [...await Promise.all(builtin.sort().map((n) => entry(n, true))),
      ...await Promise.all(mine.sort().map((n) => entry(n, false)))];
  }

  async read(kind, name, chain = '') {
    if (this.isBuiltin(kind, name, chain)) return this.builtins[kind][this.builtinKey(kind, name, chain)];
    return this.store.read(pathOf(kind, name, chain));
  }

  async exists(kind, name, chain = '') {
    if (this.isBuiltin(kind, name, chain)) return true;
    try { await this.store.read(pathOf(kind, name, chain)); return true; } catch { return false; }
  }

  // Writes the user's file. Built-in names are taken: save under another. overwrite: replace one of theirs
  async save(kind, name, text, { chain = '', overwrite = false } = {}) {
    if (!validName(name)) throw new Error('file names are lowercase letters, digits and _, starting with a letter');
    if (this.isBuiltin(kind, name, chain)) throw new Error(`${name} is built in: save it under another name`);
    if (kind === 'chain') parseChain(text, name);  // Only a chain file goes in chains/
    const path = pathOf(kind, name, chain);
    if (!overwrite && await this.exists(kind, name, chain)) throw new Error(`${name} exists`);
    await this.store.write(path, text);
  }

  async remove(kind, name, chain = '') {
    if (this.isBuiltin(kind, name, chain)) throw new Error(`${name} is built in`);
    await this.store.remove(pathOf(kind, name, chain));
  }

  // ---- Chain folders: a chain's is in its file; the list keeps empty ones too ----

  // Every folder: those made, and those a chain names. Sorted
  async chainFolders() {
    let made = [];
    try { made = JSON.parse(await this.store.read(FOLDERS)).folders ?? []; } catch { /* none yet */ }
    const named = (await this.list('chain')).map((e) => e.folder);
    return [...new Set([...made, ...named].filter(validFolder))].sort((a, b) => a.localeCompare(b));
  }

  async saveChainFolders(folders) {
    await this.store.write(FOLDERS, JSON.stringify({ folders: [...new Set(folders.filter(validFolder))].sort() }) + '\n');
  }

  async addChainFolder(name) {
    if (!validFolder(name)) throw new Error('a folder name is letters, digits, spaces, - and _ (up to 32)');
    const all = await this.chainFolders();
    if (all.some((f) => f.toLowerCase() === name.toLowerCase())) throw new Error(`there's a folder ${name} already`);
    await this.saveChainFolders([...all, name]);
  }

  // Only an empty folder goes
  async removeChainFolder(name) {
    if ((await this.list('chain')).some((e) => e.folder === name)) throw new Error(`${name} has chains in it`);
    await this.saveChainFolders((await this.chainFolders()).filter((f) => f !== name));
  }

  // ---- Other files: samples/ (audio) and builds/ (firmware): kept only in a folder ----

  get binary() { return Boolean(this.store.binary); }

  async listFiles(dir, exts) {
    if (!this.binary) return [];
    return (await this.store.list(dir)).filter((f) => exts.some((e) => f.toLowerCase().endsWith(e))).sort();
  }

  async readFile(dir, name) { return this.store.readFile(`${dir}/${safeFile(name)}`); }

  async writeFile(dir, name, data) {
    if (!this.binary) throw new Error('choose a folder to keep samples and builds');
    await this.store.write(`${dir}/${safeFile(name)}`, data);
  }

  // Everything of the user's in another place (moving from this browser's storage to a folder): names that
  // exist there already are skipped. Returns [copied paths]
  async copyTo(other) {
    const copied = [];
    for (const kind of ['chain', 'envshape', 'trigger']) {
      for (const e of await this.list(kind)) {
        if (e.builtin || await other.exists(kind, e.name)) continue;
        await other.save(kind, e.name, await this.read(kind, e.name));
        copied.push(pathOf(kind, e.name));
      }
    }
    const folders = await this.chainFolders();
    if (folders.length) await other.saveChainFolders([...await other.chainFolders(), ...folders]);
    const chains = new Set([...Object.keys(this.builtins.chain), ...(await this.list('chain')).map((e) => e.name)]);
    for (const chain of chains) {
      for (const e of await this.list('preset', chain)) {
        if (e.builtin || await other.exists('preset', e.name, chain)) continue;
        await other.save('preset', e.name, await this.read('preset', e.name, chain), { chain });
        copied.push(pathOf('preset', e.name, chain));
      }
    }
    return copied;
  }
}

// ---- The folder chosen last time (a handle kept in IndexedDB: the browser asks again for permission) ----

const DB = 'pedal', STORE = 'handles';
function idb() {
  return new Promise((res, rej) => {
    const r = indexedDB.open(DB, 1);
    r.onupgradeneeded = () => r.result.createObjectStore(STORE);
    r.onsuccess = () => res(r.result);
    r.onerror = () => rej(r.error);
  });
}
export async function rememberFolder(handle) {
  const db = await idb();
  await new Promise((res, rej) => {
    const t = db.transaction(STORE, 'readwrite');
    if (handle) t.objectStore(STORE).put(handle, 'folder'); else t.objectStore(STORE).delete('folder');
    t.oncomplete = res;
    t.onerror = () => rej(t.error);
  });
}
export async function rememberedFolder() {
  try {
    const db = await idb();
    return await new Promise((res) => {
      const r = db.transaction(STORE).objectStore(STORE).get('folder');
      r.onsuccess = () => res(r.result ?? null);
      r.onerror = () => res(null);
    });
  } catch { return null; }
}
export const canPickFolder = () => typeof globalThis.showDirectoryPicker === 'function';
