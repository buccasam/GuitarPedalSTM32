// The pedal over Web Serial: send a command, get its reply lines; '@' lines arrive as events.
//
// Every command's reply ends with "ok" or "err <reason>" (ARCHITECTURE.md, UART protocol). Commands are sent
// one at a time, so each reply belongs to the command before it.
//
// The same link talks to the virtual pedal (tools/vpedal: the firmware app on this PC's audio interface)
// through the helper: lines in by POST /api/vpedal/send, lines out as server-sent events. Its knobs,
// footswitches and toggles are moved with hw() ("hw knob1 0.4"), which has no reply, like a real knob.

export class PedalLink extends EventTarget {
  constructor() {
    super();
    this.port = null;       // The serial port, or 'virtual'
    this.writer = null;     // {write(text)}
    this.virtual = false;
    this.pending = null;    // {lines, resolve, timer} of the command waiting for its reply
    this.queue = Promise.resolve();
  }

  get connected() { return this.port !== null; }

  static supported() { return 'serial' in navigator; }

  // port: one this page has used before (reconnecting after flashing); else the browser asks which
  async connect(port = null) {
    // Asked for: only ST's devices (the pedal's ST-LINK and its serial port)
    port = port || await navigator.serial.requestPort({ filters: [{ usbVendorId: 0x0483 }] });
    await port.open({ baudRate: 115200 });
    this.port = port;
    const encoder = new TextEncoderStream();
    this.writerClosed = encoder.readable.pipeTo(port.writable);
    this.writer = encoder.writable.getWriter();
    this.readLoop();
    navigator.serial.addEventListener('disconnect', (e) => { if (e.target === port) this.closed(); });
  }

  // The virtual pedal: opts are what /api/vpedal/start takes (chain, in, out, channel, gain, shared)
  async connectVirtual(opts) {
    const r = await fetch('/api/vpedal/start', {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(opts),
    });
    const info = await r.json();
    if (!r.ok || !info.ok) throw new Error(info.error || 'the virtual pedal did not start');
    const events = new EventSource('/api/vpedal/events');
    await new Promise((resolve, reject) => {
      events.onopen = resolve;
      events.onerror = () => reject(new Error('no event stream from the helper'));
    });
    events.onmessage = (e) => this.line(e.data);
    events.addEventListener('end', () => { events.close(); if (this.port) this.closed(); });
    events.onerror = () => { if (events.readyState === EventSource.CLOSED && this.port) this.closed(); };
    this.events = events;
    this.port = 'virtual';
    this.virtual = true;
    this.hwPending = new Map();
    this.writer = { write: (text) => this.post(text.split('\n')) };
    return info;
  }

  post(lines) {
    return fetch('/api/vpedal/send', {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ lines }),
    }).then((r) => { if (!r.ok && this.port) this.closed(); }).catch(() => {});
  }

  // Virtual pedal only: move a control ("knob1", "exp", "fs1", "tog2"; or "gain" dB, "volume", "bypass").
  // While a send is on its way, newer moves of the same control replace older ones.
  hw(what, value) {
    if (!this.virtual) return;
    this.hwPending.set(what, `hw ${what} ${Math.round(value * 10000) / 10000}`);
    if (this.hwBusy) return;
    this.hwBusy = true;
    const pump = async () => {
      while (this.hwPending.size && this.virtual) {
        const lines = [...this.hwPending.values()];
        this.hwPending.clear();
        await this.post(lines);
      }
      this.hwBusy = false;
    };
    pump();
  }

  async disconnect() {
    const port = this.port;
    if (!port) return;
    if (port === 'virtual') {
      this.events?.close();
      await fetch('/api/vpedal/stop', { method: 'POST', body: '{}' }).catch(() => {});
      this.closed();
      return;
    }
    this.port = null;
    try { await this.reader?.cancel(); } catch { /* already gone */ }
    try { await this.writer?.close(); await this.writerClosed; } catch { /* already gone */ }
    try { await port.close(); } catch { /* already gone */ }
    this.closed();
  }

  closed() {
    this.port = null;
    this.virtual = false;
    this.events?.close();
    if (this.pending) { clearTimeout(this.pending.timer); this.pending.resolve({ ok: false, lines: [], error: 'disconnected' }); this.pending = null; }
    this.dispatchEvent(new Event('close'));
  }

  async readLoop() {
    const decoder = new TextDecoderStream();
    this.port.readable.pipeTo(decoder.writable).catch(() => {});
    this.reader = decoder.readable.getReader();
    let partial = '';
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        partial += value;
        const lines = partial.split('\n');
        partial = lines.pop();
        for (const raw of lines) this.line(raw.replace(/\r$/, ''));
      }
    } catch { /* port closed */ }
    if (this.port) this.closed();
  }

  line(text) {
    if (text.startsWith('@')) {
      this.dispatchEvent(new CustomEvent('event', { detail: text.slice(1) }));
      return;
    }
    const p = this.pending;
    this.dispatchEvent(new CustomEvent('log', { detail: { dir: 'rx', text, quiet: !!p?.quiet } }));
    if (!p) return;  // Start-up banner and the like
    if (text === 'ok' || text.startsWith('err')) {
      clearTimeout(p.timer);
      this.pending = null;
      p.resolve({ ok: text === 'ok', lines: p.lines, error: text.startsWith('err') ? text.slice(4) : null });
    } else if (text !== '') {
      p.lines.push(text);
    }
  }

  // Sends one command; resolves to {ok, lines, error}. Commands queue up, so callers needn't wait.
  command(text, { quiet = false, timeout = 3000 } = {}) {
    const run = () => new Promise((resolve) => {
      if (!this.writer) { resolve({ ok: false, lines: [], error: 'not connected' }); return; }
      const timer = setTimeout(() => {
        this.pending = null;
        resolve({ ok: false, lines: [], error: 'no reply' });
      }, timeout);
      this.pending = { lines: [], resolve, timer, quiet };
      this.dispatchEvent(new CustomEvent('log', { detail: { dir: 'tx', text, quiet } }));
      this.writer.write(text + '\n').catch(() => {});
    });
    const result = this.queue.then(run);
    this.queue = result.catch(() => {});
    return result;
  }
}
