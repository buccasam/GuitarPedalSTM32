// What the user has chosen and where their work stands (WORKFLOW.md): the mode, the hardware, the chain, preset
// and trigger file open, which have unsaved changes, whether the chain playing is the one on screen, and why a
// step can't be used yet. Pure: the page draws from it, tests run it under Node.

export const MODES = {
  live: {
    label: 'Live Pedal Mode', for: 'I have the pedal ready: guitar, pedal and amp plugged in',
    sound: 'the pedal itself', needs: 'Chrome or Edge, and the pedal on its ST-LINK',
  },
  samples: {
    label: 'Samples Mode', for: 'I want to hear my pedal using audio samples',
    sound: 'the pedal\'s code running on the server, on a sample or a test sound', needs: 'any browser',
  },
  virtual: {
    label: 'Virtual Pedal Mode', for: 'I want to hear my pedal through my audio interface and instrument',
    sound: 'the pedal\'s firmware running on this computer, with its audio interface', needs: 'serve.py on this computer',
    localOnly: true,
  },
};

export const HARDWARE = {
  v3: { label: 'v3.x', chip: 'STM32H7B0, 280 MHz', flash: 128 * 1024, ram: 1024 * 1024 },
  v4: { label: 'v4.0', chip: 'GD32H7, 600 MHz' },  // Its flash and RAM: once the part is picked
};
// Its name in the header's menu, with the most a firmware can take: "v3.x (STM32H7B0, 280 MHz, 128.0 kB)"
export const hardwareName = (hw) => {
  const { label, chip, flash } = HARDWARE[hw];
  return `${label} (${chip}${flash ? `, ${(flash / 1024).toFixed(1)} kB` : ''})`;
};

export class Session {
  constructor({ hosted = false } = {}) {
    this.hosted = hosted;
    this.mode = null;
    this.hardware = null;
    this.folderName = '';   // The folder chosen, as the browser names it ('' : none yet)
    // The chain open: {name, builtin, key (chainKey of the graph on screen), loadedKey (as opened or saved),
    // startup: {preset, trigger}}
    this.chain = null;
    this.preset = null;   // {name, builtin, madeFor (the chain it was made for), dirty}
    this.trigger = null;  // {name, builtin, dirty}
    this.built = new Map();    // Chain name -> the key last built (Samples, Virtual pedal)
    this.flashed = new Map();  // Chain name -> the key last flashed from this page (Live pedal)
    this.pedal = { connected: false, chain: '' };  // Live pedal: the chain the pedal says it runs
    this.listeners = new Set();
    // Names remembered from last time, for the page to reopen
    this.last = { chainName: '', presetName: '', triggerName: '' };
  }

  // ---- Listening ----

  onChange(fn) {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  changed() {
    for (const fn of this.listeners) fn(this);
  }

  // ---- Choices ----

  modeProblem(mode) {
    if (!MODES[mode]) return 'no such mode';
    if (MODES[mode].localOnly && this.hosted) {
      return `${MODES[mode].label} needs the computer's own audio interface: run serve.py on your computer for it`;
    }
    return null;
  }

  setMode(mode) {
    const problem = this.modeProblem(mode);
    if (problem) throw new Error(problem);
    this.mode = mode;
    this.changed();
  }

  setHardware(hw) {
    if (!HARDWARE[hw]) throw new Error('no such hardware');
    this.hardware = hw;
    this.changed();
  }

  // Set up enough to work: the landing page is done
  get ready() {
    return Boolean(this.mode && this.hardware);
  }

  // ---- What's open ----

  openChain({ name, builtin = false, key, startup = {} }) {
    this.chain = { name, builtin, key, loadedKey: key, startup: { preset: startup.preset || '', trigger: startup.trigger || '' } };
    this.changed();
  }

  // The graph on screen changed (key: its chainKey). touched: a change worth saving even if it builds the same
  // (a module moved)
  editChain(key, touched = false) {
    if (!this.chain) return;
    this.chain.key = key;
    if (touched) this.chain.touched = true;
    this.changed();
  }

  chainSaved(name, { startup } = {}) {
    if (!this.chain) return;
    this.chain.name = name;
    this.chain.builtin = false;
    this.chain.loadedKey = this.chain.key;
    this.chain.touched = false;
    if (startup) this.chain.startup = { preset: startup.preset || '', trigger: startup.trigger || '' };
    this.changed();
  }

  // "Don't save": the chain's changes are dropped (what's on screen is replaced next)
  discardChainEdits() {
    if (!this.chain) return;
    this.chain.key = this.chain.loadedKey;
    this.chain.touched = false;
    this.changed();
  }

  get chainDirty() {
    return Boolean(this.chain && (this.chain.touched || this.chain.key !== this.chain.loadedKey));
  }

  openPreset({ name, builtin = false, madeFor = '' }) {
    this.preset = { name, builtin, madeFor, dirty: false };
    this.changed();
  }

  // A setting changed. With no preset open, the settings are a new preset, not saved yet (name '')
  editPreset() {
    if (this.preset?.dirty) return;
    if (this.preset) this.preset.dirty = true;
    else this.preset = { name: '', builtin: false, madeFor: this.playingChain, dirty: true };
    this.changed();
  }

  // Undo changes: back to the preset as loaded or saved (with none open: back to the chain's start-up settings)
  presetReverted() {
    if (this.preset?.name) this.preset.dirty = false;
    else this.preset = null;
    this.changed();
  }

  closePreset() {
    this.preset = null;
    this.changed();
  }

  presetSaved(name, madeFor = this.playingChain) {
    this.preset = { name, builtin: false, madeFor, dirty: false };
    this.changed();
  }

  openTrigger({ name, builtin = false }) {
    this.trigger = { name, builtin, dirty: false };
    this.changed();
  }

  editTrigger() {
    if (this.trigger?.dirty) return;
    if (this.trigger) this.trigger.dirty = true;
    else this.trigger = { name: '', builtin: false, dirty: true };
    this.changed();
  }

  triggerSaved(name) {
    this.trigger = { name, builtin: false, dirty: false };
    this.changed();
  }

  // ---- Builds and the pedal ----

  chainBuilt() {
    if (this.chain) this.built.set(this.chain.name, this.chain.key);
    this.changed();
  }

  chainFlashed() {
    if (!this.chain) return;
    this.flashed.set(this.chain.name, this.chain.key);
    this.pedal.chain = this.chain.name;
    this.changed();
  }

  pedalConnected(chainName) {
    this.pedal = { connected: true, chain: chainName || '' };
    this.changed();
  }

  pedalDisconnected() {
    this.pedal = { connected: false, chain: this.pedal.chain };
    this.changed();
  }

  // Is the chain on screen what's playing? 'needs-build' / 'built' (Samples, Virtual pedal) or
  // 'needs-flash' / 'on-pedal' (Live pedal); null with no chain open
  get chainState() {
    const c = this.chain;
    if (!c) return null;
    if (this.mode === 'live') {
      if (this.pedal.chain !== c.name) return 'needs-flash';
      // Flashed from here: that graph. Otherwise the pedal's chain of that name is taken to be the file as opened
      const onPedal = this.flashed.get(c.name) ?? c.loadedKey;
      return onPedal === c.key ? 'on-pedal' : 'needs-flash';
    }
    return this.built.get(c.name) === c.key ? 'built' : 'needs-build';
  }

  // The chain the Preset step works on. Live pedal: the one the pedal runs, until the chain on screen is
  // flashed, so a slider never points at a parameter the pedal doesn't have
  get playingChain() {
    if (this.mode === 'live' && this.pedal.connected) return this.pedal.chain;
    return this.chain?.name ?? '';
  }

  // ---- Why a step or action can't be used yet (null: it can) ----

  blocked(what) {
    if (!this.ready) return 'Choose a mode and the hardware first';
    switch (what) {
      case 'chain':
        return null;
      case 'preset':
        if (!this.chain && !(this.mode === 'live' && this.pedal.connected)) return 'Choose a chain first';
        return null;
      case 'build':
        if (!this.chain) return 'Choose a chain first';
        return null;
      case 'flash':  // Not the pedal's connection: run locally the helper flashes through the ST-LINK, and hosted
        // with no pedal connected the firmware is downloaded to flash with STM32CubeProgrammer
        if (!this.chain) return 'Choose a chain first';
        if (this.mode !== 'live') return 'Build + flash is for Live pedal mode';
        return null;
      case 'triggers':
        return null;
      case 'save-folder':
        if (!this.folderName) return 'Choose your pedals folder first';
        return null;
      default:
        return null;
    }
  }

  // ---- Unsaved work ----

  // What would be lost: [{kind, name}], for the "Save ...?" prompts
  unsaved() {
    const out = [];
    if (this.chainDirty) out.push({ kind: 'chain', name: this.chain.name });
    if (this.preset?.dirty) out.push({ kind: 'preset', name: this.preset.name || 'the new preset' });
    if (this.trigger?.dirty) out.push({ kind: 'trigger', name: this.trigger.name || 'the new triggers' });
    return out;
  }

  // What switching to something else would lose: switching chain loses the chain and its preset, a preset the
  // preset, triggers the triggers, the mode or folder all of them
  wouldLose(action) {
    const kinds = {
      chain: ['chain', 'preset'], preset: ['preset'], trigger: ['trigger'],
      mode: ['chain', 'preset', 'trigger'], folder: ['chain', 'preset', 'trigger'], leave: ['chain', 'preset', 'trigger'],
    }[action] ?? [];
    return this.unsaved().filter((u) => kinds.includes(u.kind));
  }

  // Live pedal: what the pedal won't come back with after power-off: [reasons]
  lostAtPowerOff() {
    if (this.mode !== 'live' || !this.pedal.connected || !this.chain) return [];
    const out = [];
    const start = this.chain.startup;
    if (this.preset && (this.preset.dirty || this.preset.name !== start.preset)) {
      out.push(`the pedal starts with ${start.preset ? `preset ${start.preset}` : 'no preset'}, not ${this.preset.name}${this.preset.dirty ? ' as changed' : ''}`);
    }
    if (this.trigger && (this.trigger.dirty || this.trigger.name !== start.trigger)) {
      out.push(`the pedal starts with ${start.trigger ? `triggers ${start.trigger}` : 'its default triggers'}, not ${this.trigger.name}${this.trigger.dirty ? ' as changed' : ''}`);
    }
    return out;
  }

  // A preset loaded on a chain it wasn't made for (WORKFLOW.md, "Decided"): the warning, or null
  get presetWarning() {
    const p = this.preset, chain = this.playingChain;
    if (!p || !p.name || !p.madeFor || !chain || p.madeFor === chain) return null;
    return `${p.name} was made for ${p.madeFor}: some settings were skipped, and the rest may not sound as intended`;
  }

  // ---- Kept between visits (localStorage) ----

  toJSON() {
    return {
      mode: this.mode, hardware: this.hardware, folderName: this.folderName,
      chainName: this.chain?.name ?? this.last.chainName, presetName: this.preset?.name ?? this.last.presetName,
      triggerName: this.trigger?.name ?? this.last.triggerName,
      built: [...this.built], flashed: [...this.flashed],
    };
  }

  restore(data) {
    if (!data || typeof data !== 'object') return;
    if (MODES[data.mode] && !this.modeProblem(data.mode)) this.mode = data.mode;
    if (HARDWARE[data.hardware]) this.hardware = data.hardware;
    if (typeof data.folderName === 'string') this.folderName = data.folderName;
    for (const k of ['chainName', 'presetName', 'triggerName']) if (typeof data[k] === 'string') this.last[k] = data[k];
    const pairs = (v) => (Array.isArray(v) ? v.filter((p) => Array.isArray(p) && p.length === 2) : []);
    this.built = new Map(pairs(data.built));
    this.flashed = new Map(pairs(data.flashed));
  }
}
