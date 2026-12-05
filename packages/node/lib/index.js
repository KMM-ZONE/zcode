'use strict';
/* @kmm-zone/zcode: the friendly API over the zCode engine (@kmm-zone/zcode_core).
 * Developed by KMM-ZONE (https://kmm.zone) - https://kmm.zone/zcode */
const core = require('@kmm-zone/zcode_core');

const toStatus = {
  OK: 'ok', NEEDS_PIN: 'needsPin', ERR_NOT_DECODABLE: 'notDecodable', ERR_UNRECOVERABLE: 'unrecoverable', ERR_CHECKSUM: 'checksum',
  ERR_TAMPERED: 'tampered', ERR_EXPIRED: 'expired', ERR_WRONG_PIN: 'wrongPin', ERR_INVALID_ARGS: 'invalidArgs',
  ERR_OUT_OF_MEMORY: 'outOfMemory', ERR_PAYLOAD_TOO_BIG: 'payloadTooBig', ERR_WEAK_SECRET: 'weakSecret',
  ERR_BAD_STYLE: 'badStyle', ERR_LOW_CONTRAST: 'lowContrast',
};
/** Every status a verification can return. */
const ZCodeStatus = Object.freeze(Object.fromEntries(Object.values(toStatus).map((v) => [v, v])));

const MESSAGES = {
  weakSecret: 'The app secret must be at least 16 bytes.',
  payloadTooBig: 'The data is larger than 3400 bytes.',
  invalidArgs: 'Invalid arguments (empty data, a PIN over 64 bytes, or a key id outside 0-255).',
  badStyle: 'The style is invalid: a value is out of range, or the center image is not a valid PNG, JPEG, WebP or SVG.',
  lowContrast: 'A color in the style is too light to scan. Use darker ink colors, or a lighter background.',
};

/** Thrown when a code cannot be generated. `status` says why. */
class ZCodeGenerateError extends Error {
  constructor(status) {
    super(MESSAGES[status] || `Could not generate a zCode: ${status}.`);
    this.name = 'ZCodeGenerateError';
    this.status = status;
  }
}

function stops(colors, positions) {
  if (!Array.isArray(colors) || colors.length < 2 || colors.length > 8) throw new RangeError('a gradient needs 2 to 8 colors');
  if (positions && positions.length !== colors.length) throw new RangeError('positions must have one entry per color');
  return colors.map((color, i) => (positions ? { color, at: positions[i] } : color));
}

/** Colors are "#rrggbb" strings or 0xRRGGBB numbers. */
const ZCodeFill = Object.freeze({
  /** One color. */
  solid: (color) => ({ type: 'solid', color }),
  /** A gradient along a line across the code. angle: 0 = left to right, 90 = top to bottom. */
  linear: (colors, { angle = 0, positions } = {}) => ({ type: 'linear', angle, stops: stops(colors, positions) }),
  /** A gradient radiating from a point (units of the code's radius; 0,0 is the middle; radius 1 reaches the rim). */
  radial: (colors, { center = [0, 0], radius = 1, positions } = {}) => ({ type: 'radial', stops: stops(colors, positions), center, radius }),
});

/** A logo or icon for the middle of the code: PNG, JPEG, WebP or SVG bytes. */
function centerImage(image, type, { radius = 0.08, plate } = {}) {
  return { image, type, radius, ...(plate !== undefined ? { plate } : {}) };
}

const text = (data) => Buffer.from(data).toString('utf8');

/** The result of verifying an image. `payload` exists only when `isValid`. */
class ZCodeVerifyResult {
  constructor(raw) {
    this.status = toStatus[raw.statusName] || raw.statusName;
    this.statusName = raw.statusName;
    this.geometry = raw.geometry;
    this.header = raw.header && { ...raw.header, expiresAt: raw.header.type === 'temporary' ? new Date(raw.header.expiry * 1000) : null };
    const p = raw.payload;
    this.payload = p && {
      type: p.type, data: p.data, userId: text(p.data), expiry: p.expiry, hasPin: p.hasPin, keyId: p.keyId, layout: p.layout,
      expiresAt: p.type === 'temporary' ? new Date(p.expiry * 1000) : null,
    };
  }
  get isValid() { return this.status === 'ok'; }
  get needsPin() { return this.status === 'needsPin'; }
}

/** Converts RGBA pixels (a canvas ImageData, or a decoded camera frame) to the 8-bit grayscale the engine reads. */
function grayscaleFromRgba(rgba, width, height) {
  if (rgba.length !== width * height * 4) throw new TypeError('rgba must be width * height * 4 bytes');
  const out = new Uint8Array(width * height);
  for (let i = 0, j = 0; j < out.length; i += 4, j++) out[j] = (rgba[i] * 299 + rgba[i + 1] * 587 + rgba[i + 2] * 114 + 500) / 1000;
  return out;
}

function secretOf(o) {
  if (o.appSecret == null) throw new TypeError('appSecret is required');
  return o.appSecret;
}
function dataOf(o) {
  if ((o.userId == null) === (o.data == null)) throw new TypeError('Provide exactly one of userId or data.');
  const d = o.data != null ? o.data : o.userId;
  if (d.length === 0) throw new TypeError('The data must not be empty.');
  return d;
}
function generate(fn, base, extra) {
  try {
    return fn({ data: dataOf(base), secret: secretOf(base), pin: base.pin, keyId: base.keyId, style: base.style, ...extra });
  } catch (e) {
    if (e && e.name === 'ZCodeError') throw new ZCodeGenerateError(toStatus[e.statusName] || e.statusName);
    throw e;
  }
}

const ZCode = {
  /** Most data a code can hold, in bytes. */
  maxDataLength: core.MAX_DATA_LEN,
  /** The most data each capacity tier holds, smallest first. */
  get tierCapacities() { return core.layoutMaxData(); },

  /** A code that never expires, as SVG. Give `userId` (text) or `data` (bytes); optional `pin`, `keyId`, `style`. */
  generatePermanent(o) { return generate(core.generatePermanent, o, {}); },

  /** A code that expires at `expiry` (a Date or unix seconds). */
  generateTemporary(o) {
    if (o.expiry == null) throw new TypeError('expiry is required');
    return generate(core.generateTemporary, o, { expiry: o.expiry });
  },

  /**
   * Finds and decodes a code. Give `grayscalePixels` (width * height bytes) or `rgba` (width * height * 4 bytes).
   * For a PIN prompt, keep the frame that returned `needsPin` and verify that same frame again with `enteredPin`.
   */
  verifyImage(o) {
    const pixels = o.grayscalePixels || (o.rgba ? grayscaleFromRgba(o.rgba, o.width, o.height) : null);
    if (!pixels) throw new TypeError('Provide grayscalePixels or rgba');
    return new ZCodeVerifyResult(core.verifyImage({
      pixels, width: o.width, height: o.height, secret: secretOf(o), pin: o.enteredPin, now: o.currentTime,
    }));
  },
};

module.exports = { ZCode, ZCodeStatus, ZCodeFill, ZCodeVerifyResult, ZCodeGenerateError, centerImage, grayscaleFromRgba };
