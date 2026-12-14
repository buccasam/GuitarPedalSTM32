// Flashing the pedal from the browser, over the serial port the page already talks to it on: ST's ROM
// bootloader and its USART protocol (AN3155). Nothing to install, and nothing but the ST-LINK the pedal is
// plugged in with: its virtual COM port is wired to USART3, where the bootloader listens.
//
// The firmware's console command `bootloader` (platform/Bootloader.h) resets the chip into it. Then:
// sync (0x7F), Get (the commands it has), Get ID (refuses a chip that isn't an STM32H7A3/B3/B0), erase the
// sectors the image needs, write it 256 bytes at a time, read it back, and Go: the new firmware starts.
//
// If anything fails half way the pedal stays in the bootloader, or has no program: flash it again (power
// cycle first if it doesn't answer), or with STM32CubeProgrammer over the ST-LINK.

const ACK = 0x79;
const NACK = 0x1f;
const FLASH = 0x08000000;
const SECTOR = 8192;     // STM32H7B0: 16 sectors of 8 KB
const SECTORS = 16;
const CHUNK = 256;       // Most the Write Memory command takes; a multiple of the 16-byte flash word
const PRODUCT_IDS = { 0x480: 'STM32H7A3/B3/B0' };

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const xor = (bytes, start = 0) => bytes.reduce((a, b) => a ^ b, start);
const be32 = (a) => [(a >>> 24) & 255, (a >>> 16) & 255, (a >>> 8) & 255, a & 255];

// A serial port read byte by byte, with time limits
class Bytes {
  constructor(port) {
    this.port = port;
    this.buf = [];
    this.waiter = null;
    this.ended = false;
  }

  async open() {
    // The bootloader's settings: 8 data bits, even parity, 1 stop bit
    await this.port.open({ baudRate: 115200, dataBits: 8, parity: 'even', stopBits: 1, bufferSize: 4096 });
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.getReader();
    this.pump();
  }

  async pump() {
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        for (const b of value) this.buf.push(b);
        this.wake();
      }
    } catch { /* closed */ }
    this.ended = true;
    this.wake();
  }

  wake() {
    const w = this.waiter;
    this.waiter = null;
    if (w) w();
  }

  async read(n, ms) {
    const end = Date.now() + ms;
    while (this.buf.length < n) {
      if (this.ended) throw new Error('the serial port closed');
      const left = end - Date.now();
      if (left <= 0) throw new Error('no answer from the bootloader');
      let timer;
      await new Promise((r) => { this.waiter = r; timer = setTimeout(r, left); });
      clearTimeout(timer);  // Data came first: don't leave the timer running
    }
    return this.buf.splice(0, n);
  }

  write(bytes) { return this.writer.write(Uint8Array.from(bytes)); }

  drain() { this.buf.length = 0; }

  async close() {
    try { await this.reader.cancel(); } catch { /* gone */ }
    try { this.reader.releaseLock(); } catch { /* gone */ }
    try { this.writer.releaseLock(); } catch { /* gone */ }
    try { await this.port.close(); } catch { /* gone */ }
  }
}

// One bootloader session on an open Bytes
class Bootloader {
  constructor(io) { this.io = io; }

  async ack(ms = 1000, what = 'command') {
    const [b] = await this.io.read(1, ms);
    if (b === ACK) return;
    throw new Error(b === NACK ? `the bootloader refused the ${what}` : `the bootloader answered 0x${b.toString(16)} to the ${what}`);
  }

  async sync() {
    for (let i = 0; i < 10; i++) {
      this.io.drain();
      await this.io.write([0x7f]);
      try {
        const [b] = await this.io.read(1, 400);
        if (b === ACK || b === NACK) return;  // NACK: it had synced already
      } catch { /* try again */ }
      await sleep(100);
    }
    throw new Error('no bootloader on the serial port: is the pedal on, and its firmware new enough?');
  }

  async command(code, what) {
    await this.io.write([code, code ^ 0xff]);
    await this.ack(1000, what);
  }

  async get() {
    await this.command(0x00, 'Get');
    const [n] = await this.io.read(1, 1000);
    const data = await this.io.read(n + 1, 1000);
    await this.ack();
    return { version: data[0], commands: new Set(data.slice(1)) };
  }

  async getId() {
    await this.command(0x02, 'Get ID');
    const [n] = await this.io.read(1, 1000);
    const pid = await this.io.read(n + 1, 1000);
    await this.ack();
    return (pid[0] << 8) | pid[1];
  }

  async address(a, what) {
    const bytes = be32(a);
    await this.io.write([...bytes, xor(bytes)]);
    await this.ack(1000, what);
  }

  async erase(sectors, extended) {
    if (extended) {
      await this.command(0x44, 'Extended Erase');
      const n = sectors.length - 1;
      const payload = [n >> 8, n & 255, ...sectors.flatMap((s) => [s >> 8, s & 255])];
      await this.io.write([...payload, xor(payload)]);
    } else {
      await this.command(0x43, 'Erase');
      const payload = [sectors.length - 1, ...sectors];
      await this.io.write([...payload, xor(payload)]);
    }
    await this.ack(10000 + 3000 * sectors.length, 'erase');
  }

  async write(a, data) {
    await this.command(0x31, 'Write Memory');
    await this.address(a, 'write address');
    const n = data.length - 1;
    await this.io.write([n, ...data, xor(data, n)]);
    await this.ack(5000, 'write');
  }

  async read(a, length) {
    await this.command(0x11, 'Read Memory');
    await this.address(a, 'read address');
    await this.io.write([length - 1, (length - 1) ^ 0xff]);
    await this.ack(1000, 'read length');
    return this.io.read(length, 3000);
  }

  async go(a) {
    await this.command(0x21, 'Go');
    await this.address(a, 'start address');
  }
}

// Flashes image (the firmware's .bin, from 0x08000000) through port (a SerialPort, closed: the pedal already
// in its bootloader). progress(what, fraction) as it goes. Leaves the port closed, the new firmware running.
export async function flashStm32(port, image, progress = () => {}) {
  if (image.length === 0 || image.length > SECTOR * SECTORS) throw new Error(`a firmware of ${image.length} bytes won't fit`);
  const padded = new Uint8Array(Math.ceil(image.length / CHUNK) * CHUNK).fill(0xff);
  padded.set(image);
  const io = new Bytes(port);
  await io.open();
  try {
    const boot = new Bootloader(io);
    progress('connecting', 0);
    await boot.sync();
    const { commands } = await boot.get();
    const id = await boot.getId();
    if (!PRODUCT_IDS[id]) throw new Error(`this isn't the pedal's chip (product ID 0x${id.toString(16)}): not flashing it`);
    const extended = commands.has(0x44);
    if (!extended && !commands.has(0x43)) throw new Error('the bootloader has no erase command');

    const sectors = Array.from({ length: Math.ceil(padded.length / SECTOR) }, (_, i) => i);
    progress('erasing', 0);
    await boot.erase(sectors, extended);

    // Chunks of nothing but 0xFF are what erasing left: no need to write or check them
    const chunks = [];
    for (let at = 0; at < padded.length; at += CHUNK) {
      const data = padded.subarray(at, at + CHUNK);
      if (data.some((b) => b !== 0xff)) chunks.push([at, data]);
    }
    for (let i = 0; i < chunks.length; i++) {
      const [at, data] = chunks[i];
      await boot.write(FLASH + at, Array.from(data));
      progress('writing', (i + 1) / chunks.length);
    }
    for (let i = 0; i < chunks.length; i++) {
      const [at, data] = chunks[i];
      const back = await boot.read(FLASH + at, data.length);
      const bad = back.findIndex((b, j) => b !== data[j]);
      if (bad >= 0) throw new Error(`verify failed at 0x${(FLASH + at + bad).toString(16)}: flash again`);
      progress('verifying', (i + 1) / chunks.length);
    }
    await boot.go(FLASH);
    progress('done', 1);
  } finally {
    await io.close();
  }
}
