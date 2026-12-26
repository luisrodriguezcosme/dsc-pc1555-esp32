// Runs the script inside src/zone_web.cpp's page against a fake browser.
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';

const src = readFileSync(new URL('../../src/zone_web.cpp', import.meta.url), 'utf8');
const js = src.match(/<script>([\s\S]*?)<\/script>/)[1];

async function run(replies) {
  const els = {}, timers = [];
  const el = id => (els[id] ??= { style: {}, textContent: '', innerHTML: '', className: '' });
  const fetch = async () => {
    const r = replies.length > 1 ? replies.shift() : replies[0];
    if (r === null) throw new Error('unreachable');
    return { json: async () => r };
  };
  const setTimeout = (f, ms) => { if (ms === 1500) timers.push(f); return 0; };
  const total = replies.length;
  new Function('document', 'fetch', 'setTimeout', 'clearTimeout', js)(
    { getElementById: el }, fetch, setTimeout, () => {});
  for (let i = 0; i < total + 3; i++) {
    await new Promise(r => setImmediate(r));
    timers.shift()?.();
  }
  await new Promise(r => setImmediate(r));
  return el;
}

const reply = (states, extra = {}) => ({
  zones: states.map((state, i) => ({ n: i + 1, name: `Z${i + 1}`, state, mv: 1390 })),
  uptime: '0d 0h 1m', rssi: -50, ageMs: 40, sampling: true, ...extra });
const cases = [
  [[reply(['closed', 'closed'])], 'All closed'],
  [[reply(['closed', 'OPEN'])], 'Open'],
  [[reply(['OPEN', 'SHORT/tamper'])], 'TAMPER'],
  [[reply(['closed', 'unknown'])], 'Check wiring'],
  [[reply(['closed', 'FAULT/check wiring'])], 'Check wiring'],
  [[reply(['closed', 'closed'], { sampling: false })], 'Not reading zones'],
  [[reply(['closed', 'closed']), null, null, null, null], 'No contact'],
];
for (const [replies, want] of cases) {
  const el = await run(replies);
  assert.equal(el('state').textContent, want);
}
console.log('web page: all checks passed');
