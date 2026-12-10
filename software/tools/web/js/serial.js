// The pedal over Web Serial: send a command, get its reply lines; '@' lines arrive as events.
//
// Every command's reply ends with "ok" or "err <reason>" (ARCHITECTURE.md, UART protocol). Commands are sent
// one at a time, so each reply belongs to the command before it.

export class PedalLink extends EventTarget {
  constructor() {
    super();
    this.port = null;
    this.writer = null;
    this.pending = null;    // {lines, resolve, timer} of the command waiting for its reply
    this.queue = Promise.resolve();
  }

  get connected() { return this.port !== null; }

  static supported() { return 'serial' in navigator; }

  async connect() {
    const port = await navigator.serial.requestPort();
    await port.open({ baudRate: 115200 });
    this.port = port;
    const encoder = new TextEncoderStream();
    this.writerClosed = encoder.readable.pipeTo(port.writable);
    this.writer = encoder.writable.getWriter();
    this.readLoop();
    navigator.serial.addEventListener('disconnect', (e) => { if (e.target === port) this.closed(); });
  }

  async disconnect() {
    const port = this.port;
    if (!port) return;
    this.port = null;
    try { await this.reader?.cancel(); } catch { /* already gone */ }
    try { await this.writer?.close(); await this.writerClosed; } catch { /* already gone */ }
    try { await port.close(); } catch { /* already gone */ }
    this.closed();
  }

  closed() {
    this.port = null;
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
    if (!p || !p.quiet) this.dispatchEvent(new CustomEvent('log', { detail: { dir: 'rx', text } }));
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
      if (!quiet) this.dispatchEvent(new CustomEvent('log', { detail: { dir: 'tx', text } }));
      this.writer.write(text + '\n').catch(() => {});
    });
    const result = this.queue.then(run);
    this.queue = result.catch(() => {});
    return result;
  }
}
