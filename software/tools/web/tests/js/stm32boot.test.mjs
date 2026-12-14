// The browser flasher (js/stm32boot.js) against a simulated STM32 USART bootloader (ST AN3155)
// behind a fake Web Serial port
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { flashStm32 } from '../../js/stm32boot.js';

const ACK = 0x79, NACK = 0x1f;
const flash = new Uint8Array(128 * 1024).fill(0x00);  // Not erased: erase must happen first
const xor = (a, s = 0) => a.reduce((x, y) => x ^ y, s);

function makePort(pid = 0x480) {
  let toHost;
  const inbox = [];
  let synced = false;
  let waiting = null;
  const take = async (n) => {
    while (inbox.length < n) await new Promise((r) => { waiting = r; });
    return inbox.splice(0, n);
  };
  const send = (...b) => toHost.enqueue(Uint8Array.from(b));
  const log = { erased: [], writes: 0, reads: 0, go: null, opened: null };
  async function device() {
    for (;;) {
      const [c] = await take(1);
      if (!synced) { if (c === 0x7f) { synced = true; send(ACK); } continue; }
      if (c === 0x7f) { send(NACK); continue; }
      const [cc] = await take(1);
      if ((c ^ cc) !== 0xff) { send(NACK); continue; }
      const addr = async () => { const a = await take(5); if (xor(a.slice(0, 4)) !== a[4]) throw new Error('addr checksum'); send(ACK); return ((a[0] << 24) | (a[1] << 16) | (a[2] << 8) | a[3]) >>> 0; };
      if (c === 0x00) { send(ACK); send(11, 0x31, 0x00, 0x01, 0x02, 0x11, 0x21, 0x31, 0x44, 0x63, 0x73, 0x82, 0x92); send(ACK); }
      else if (c === 0x02) { send(ACK, 1, pid >> 8, pid & 255, ACK); }
      else if (c === 0x44) {
        send(ACK);
        const nn = await take(2); const n = ((nn[0] << 8) | nn[1]) + 1;
        const s = await take(2 * n); const [cs] = await take(1);
        if (xor([...nn, ...s]) !== cs) throw new Error('erase checksum');
        for (let i = 0; i < n; i++) { const sec = (s[2 * i] << 8) | s[2 * i + 1]; flash.fill(0xff, sec * 8192, (sec + 1) * 8192); log.erased.push(sec); }
        send(ACK);
      } else if (c === 0x31) {
        send(ACK); const a = await addr();
        const [n1] = await take(1); const d = await take(n1 + 1); const [cs] = await take(1);
        if (xor(d, n1) !== cs) throw new Error('write checksum');
        if ((n1 + 1) % 4) throw new Error('write length');
        const off = a - 0x08000000;
        for (let i = 0; i < d.length; i++) {
          if (flash[off + i] !== 0xff) throw new Error('write to flash not erased at ' + (off + i));
          flash[off + i] = d[i];
        }
        log.writes++; send(ACK);
      } else if (c === 0x11) {
        send(ACK); const a = await addr();
        const [n1, nc] = await take(2); if ((n1 ^ nc) !== 0xff) throw new Error('read length');
        send(ACK); const off = a - 0x08000000; toHost.enqueue(flash.slice(off, off + n1 + 1)); log.reads++;
      } else if (c === 0x21) { send(ACK); log.go = await addr(); }
      else send(NACK);
    }
  }
  return {
    log,
    async open(opts) {
      log.opened = opts;
      this.readable = new ReadableStream({ start(c) { toHost = c; } });
      this.writable = new WritableStream({ write(chunk) { inbox.push(...chunk); const w = waiting; waiting = null; if (w) w(); } });
      device().catch((e) => { log.error = e.message; });
    },
    async close() {},
  };
}


// A firmware-sized image that isn't a multiple of the 256-byte write size
const image = Uint8Array.from({ length: 3 * 8192 + 1000 }, (_, i) => (i * 7 + (i >> 8)) & 255);

test('flashes an image: erases only its sectors, writes, verifies, starts it', async () => {
  flash.fill(0);
  const port = makePort();
  const phases = new Set();
  await flashStm32(port, image, (what) => phases.add(what));
  assert.equal(port.log.error, undefined);
  assert.deepEqual(port.log.opened && [port.log.opened.baudRate, port.log.opened.parity], [115200, 'even']);
  assert.deepEqual(port.log.erased, [0, 1, 2, 3]);
  assert.ok(image.every((b, i) => flash[i] === b), 'flash holds the image');
  assert.equal(port.log.go, 0x08000000);
  assert.ok(phases.size >= 2);
});

test('refuses another chip before erasing anything', async () => {
  flash.fill(0);
  const port = makePort(0x450);
  await assert.rejects(flashStm32(port, image));
  assert.equal(port.log.erased.length, 0);
});
