'use strict';
// Needs @kmm-zone/zcode_core installed (from npm, or linked locally: see scripts/check_packages.py).
const assert = require('node:assert/strict'), fs = require('node:fs'), path = require('node:path');
const { ZCode, ZCodeStatus, ZCodeFill, centerImage, grayscaleFromRgba, ZCodeGenerateError } = require('../lib/index.js');
const SECRET = Buffer.from('example-app-secret-change-me');
const FIXTURE_SECRET = Buffer.from('node-fixture-secret-0123456789ab');
let n = 0; const t = (name, fn) => { fn(); n++; console.log('ok:   ' + name); };

// Real rasterised codes made by the engine's camera simulation (see test/fixtures/README.md).
const fx = (f) => fs.readFileSync(path.join(__dirname, 'fixtures', f));
const frame = (name, extra = {}) => ZCode.verifyImage({ grayscalePixels: fx(name + '.gray'), width: 300, height: 300, appSecret: FIXTURE_SECRET, currentTime: 1700000000, ...extra });

t('generates a code', () => assert.ok(ZCode.generatePermanent({ userId: 'alice-123', appSecret: SECRET }).startsWith('<svg')));
t('decodes it from an image, with the data as text and bytes', () => {
  const r = frame('permanent'); assert.ok(r.isValid && r.status === ZCodeStatus.ok);
  assert.equal(r.payload.userId, 'alice-123'); assert.equal(r.payload.data.length, 9); assert.equal(r.payload.expiresAt, null);
});
t('a PIN code needs its PIN, and gives nothing without it', () => {
  const r = frame('pin'); assert.ok(r.needsPin && !r.isValid); assert.equal(r.payload, null); assert.equal(r.header.hasPin, true);
  assert.equal(frame('pin', { enteredPin: '4821' }).payload.userId, 'vip-guest');
  assert.equal(frame('pin', { enteredPin: '0000' }).status, 'wrongPin');
});
t('an expired code returns no data, and says when it expired', () => {
  const r = frame('expired'); assert.equal(r.status, 'expired'); assert.equal(r.payload, null); assert.equal(r.header.expiresAt.getTime(), 1000000000 * 1000);
});
t('RGBA pixels work too, via the grayscale helper', () => {
  const gray = fx('permanent.gray'), rgba = new Uint8Array(gray.length * 4);
  for (let i = 0; i < gray.length; i++) { rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = gray[i]; rgba[i * 4 + 3] = 255; }
  assert.deepEqual(Array.from(grayscaleFromRgba(rgba, 300, 300).slice(0, 50)), Array.from(gray.slice(0, 50)));
  assert.equal(ZCode.verifyImage({ rgba, width: 300, height: 300, appSecret: FIXTURE_SECRET, currentTime: 1700000000 }).payload.userId, 'alice-123');
});
t('a styled code', () => {
  const svg = ZCode.generatePermanent({ userId: 'styled', appSecret: SECRET, style: { fill: ZCodeFill.radial(['#000033', '#7b1fa2']), rounding: 0.5, gap: 0.08 } });
  assert.ok(svg.includes('<radialGradient') && svg.includes('stroke-linejoin="round"'));
});
t('gradient helpers validate', () => { assert.throws(() => ZCodeFill.linear(['#000']), RangeError); assert.throws(() => ZCodeFill.linear(['#000', '#111'], { positions: [0] }), RangeError); });
t('a center image', () => assert.ok(ZCode.generatePermanent({ userId: 'logo', appSecret: SECRET, style: { centerImage: centerImage(Buffer.from('iVBORw0KGgo=', 'base64'), 'png') } }).includes('data:image/png;base64,')));
t('too-light ink: a readable error', () => assert.throws(() => ZCode.generatePermanent({ userId: 'x', appSecret: SECRET, style: { fill: '#ffcc00' } }), (e) => e instanceof ZCodeGenerateError && e.status === 'lowContrast' && /too light/.test(e.message)));
t('weak secret and oversized data', () => {
  assert.throws(() => ZCode.generatePermanent({ userId: 'x', appSecret: 'short' }), (e) => e.status === 'weakSecret');
  assert.throws(() => ZCode.generatePermanent({ data: Buffer.alloc(3401), appSecret: SECRET }), (e) => e.status === 'payloadTooBig');
});
t('argument checks', () => {
  assert.throws(() => ZCode.generatePermanent({ appSecret: SECRET }), TypeError);
  assert.throws(() => ZCode.generatePermanent({ userId: 'a', data: Buffer.from('b'), appSecret: SECRET }), TypeError);
  assert.throws(() => ZCode.generatePermanent({ userId: '', appSecret: SECRET }), TypeError);
  assert.throws(() => ZCode.generateTemporary({ userId: 'a', appSecret: SECRET }), TypeError);
});
t('temporary codes with a PIN', () => assert.ok(ZCode.generateTemporary({ userId: 'tmp', pin: '1234', expiry: new Date(Date.now() + 36e5), appSecret: SECRET }).length > 1000));
t('limits are exposed', () => { assert.equal(ZCode.maxDataLength, 3400); assert.equal(ZCode.tierCapacities.length, 6); });
console.log(`\n${n} checks, 0 failed`);
