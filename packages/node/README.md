<p align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/z-code.png" width="110" alt="zCode"></p>

<h1 align="center">@kmm-zone/zcode</h1>
<p align="center"><b>Encrypted, PIN-protected, expiring circular codes for Node.js, Deno, Bun and browsers.</b><br>
Generate a zCode, style it, and scan it from an image, even at an angle.</p>

<table>
<tr>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/standard.png" width="150" alt="Standard"><br><sub>Standard</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/permanent-pin.png" width="150" alt="Permanent + PIN"><br><sub>Permanent + PIN</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/temporary-pin.png" width="150" alt="Temporary + PIN"><br><sub>Temporary + PIN</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/solid-color.png" width="150" alt="Solid color"><br><sub>Solid color</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/linear-gradient.png" width="150" alt="Linear gradient"><br><sub>Linear gradient</sub></td>
</tr>
<tr>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/radial-gradient.png" width="150" alt="Radial gradient"><br><sub>Radial gradient</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/rounded.png" width="150" alt="Rounded"><br><sub>Rounded</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/dots.png" width="150" alt="Dots"><br><sub>Dots</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/center-image.png" width="150" alt="Logo"><br><sub>Logo</sub></td>
<td align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/everything.png" width="150" alt="Everything"><br><sub>Everything</sub></td>
</tr>
</table>

## Features

- **Encrypted.** The payload (up to **3,400 bytes**, text or raw bytes) is encrypted under your app secret.
- **PIN on any code.** Permanent or temporary, a PIN is part of the key: no PIN, no decryption.
- **Expiring.** Temporary codes are rejected once they expire, before anything is decrypted.
- **Styled.** Solid colors, linear and radial gradients, rounded modules, gaps, a background and your logo in the middle.
- **Scans from the side.** Rotated, off-centre, tilted, and among other things in the frame.
- **Nothing to compile.** The engine is a single WebAssembly binary: no native add-ons, no node-gyp.
- **Typed.** TypeScript types included; CommonJS and ES modules.

## Installation

```sh
npm install @kmm-zone/zcode
```

Node.js 18 or newer. It also runs in Deno, Bun and browsers (anywhere WebAssembly runs).

## Quick start

```js
import { ZCode } from '@kmm-zone/zcode';   // or: const { ZCode } = require('@kmm-zone/zcode');

const appSecret = Buffer.from('your-secret-of-at-least-16-bytes');   // keep it out of source control

// Generate. The result is an SVG string.
const svg = ZCode.generatePermanent({ userId: 'alice-123', appSecret });

// Scan an image: pass RGBA pixels (e.g. a canvas ImageData) or 8-bit grayscale.
const result = ZCode.verifyImage({ rgba: imageData.data, width: imageData.width, height: imageData.height, appSecret });

if (result.isValid) console.log(result.payload.userId);   // alice-123
```

## Generating

```js
// Never expires.
ZCode.generatePermanent({ userId: 'alice-123', appSecret });

// Expires in two hours.
ZCode.generateTemporary({ userId: 'guest-42', expiry: new Date(Date.now() + 2 * 3600e3), appSecret });

// Raw bytes instead of text (up to 3,400).
ZCode.generatePermanent({ data: Buffer.from([0, 1, 2, 255]), appSecret });

// A PIN: works on permanent and temporary codes (1 to 64 bytes).
ZCode.generatePermanent({ userId: 'member-9', pin: '9090', appSecret });

// Which secret made the code, so secrets can be rotated (0 to 255).
ZCode.generatePermanent({ userId: 'alice-123', keyId: 3, appSecret });
```

Give `userId` for text or `data` for bytes: exactly one of the two.

## Scanning

`verifyImage` takes **RGBA** pixels (`rgba`, `width * height * 4` bytes, for example a canvas `ImageData.data`) or
**8-bit grayscale** (`grayscalePixels`, `width * height` bytes).

```js
const result = ZCode.verifyImage({ rgba, width, height, appSecret, enteredPin: pinIfYouHaveOne });

if (result.needsPin) {
  // Ask for the PIN, then verify the SAME frame again with enteredPin.
} else if (result.isValid) {
  const p = result.payload;
  p.userId;      // the data as text
  p.data;        // the data as a Buffer
  p.type;        // 'permanent' | 'temporary'
  p.expiresAt;   // a Date, or null for permanent codes
} else {
  result.status;  // 'expired', 'wrongPin', ...
  result.header;  // what the code is, even though it could not be read
}
```

`result.geometry` gives the code's outline in the image (an ellipse when tilted) for drawing an overlay.

### In the browser

```js
const ctx = canvas.getContext('2d');
const frame = ctx.getImageData(0, 0, canvas.width, canvas.height);
const result = ZCode.verifyImage({ rgba: frame.data, width: frame.width, height: frame.height, appSecret });
```

`grayscaleFromRgba(rgba, width, height)` is exported if you want the grayscale conversion on its own.

### Results

| `status` | Meaning |
|---|---|
| `'ok'` | Found, authenticated and decrypted. `payload` is set. |
| `'needsPin'` | The code is PIN-protected and no PIN was given. Nothing is decrypted. |
| `'wrongPin'` | A PIN was given, but it is not the right one. |
| `'expired'` | The code has expired. Nothing is decrypted; `header.expiresAt` says when. |
| `'tampered'` | The code was not made with this app secret, or it was altered. |
| `'notDecodable'` | No code was found in the image. |
| `'unrecoverable'` | A code was found but is too damaged or blurred to read. Try another frame. |

`result.header` (type, expiry, whether a PIN is needed, key id) is not secret and is available for the non-`ok` results,
so your UI can say "expired on Monday" or "enter your PIN". Nothing is ever decrypted in those cases.

## Styling

A zCode doesn't have to be black and white. Styling changes only how the code looks, never what it holds. Pass a
`style` to `generatePermanent` or `generateTemporary`.

Every code above was made with the app secret `example-app-secret-change-me`, so you can scan them to try each case.
(Use a secret of your own in a real app.)

| Code | Data | PIN |
|---|---|---|
| Standard | `demo-user-42` | — |
| Permanent + PIN | `demo-member-9` | 9090 |
| Temporary + PIN | `demo-visitor-7` | 4821 |
| Solid color | `demo-solid` | — |
| Linear gradient | `demo-linear` | — |
| Radial gradient | `demo-radial` | — |
| Rounded | `demo-rounded` | — |
| Dots | `demo-dots` | — |
| Logo | `demo-logo` | — |
| Everything | `demo-everything` | 2468 |

### Solid color

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/solid-color.png" width="180" align="right" alt="Solid color">

```js
ZCode.generatePermanent({ userId: 'demo-solid', appSecret, style: { fill: '#1a237e' } });
```

Colors are `'#rrggbb'` strings or `0xRRGGBB` numbers.

<br clear="right">

### Linear gradient

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/linear-gradient.png" width="180" align="right" alt="Linear gradient">

```js
import { ZCodeFill } from '@kmm-zone/zcode';

style: { fill: ZCodeFill.linear(['#1a237e', '#8e24aa'], { angle: 35 }) },   // 0 = left to right, 90 = top to bottom
```

Up to 8 colors; `positions: [0, 0.4, 1]` places them yourself.

<br clear="right">

### Radial gradient

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/radial-gradient.png" width="180" align="right" alt="Radial gradient">

```js
style: { fill: ZCodeFill.radial(['#1a0033', '#c2185b']) },   // center -> rim
```

<br clear="right">

### Rounded modules

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/rounded.png" width="180" align="right" alt="Rounded modules">

```js
style: { fill: '#0d47a1', rounding: 0.6, gap: 0.1 },   // rounding 0..1, gap 0..0.4 of a module
```

<br clear="right">

### Dots

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/dots.png" width="180" align="right" alt="Dots">

```js
style: { fill: ZCodeFill.radial(['#311b92', '#c2185b']), rounding: 1, gap: 0.18 },
```

<br clear="right">

### Your logo in the middle

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/center-image.png" width="180" align="right" alt="Logo in the middle">

```js
import { centerImage } from '@kmm-zone/zcode';

style: {
  fill: ZCodeFill.linear(['#0d47a1', '#6a1b9a'], { angle: 45 }),
  centerImage: centerImage(logoPngBytes, 'png', { radius: 0.085 }),   // png, jpeg, webp or svg; radius up to 0.09
},
```

The image sits inside the code's dark center disc, clipped to a circle. A transparent image shows on a white plate by
default (`plate` changes the color).

<br clear="right">

### Everything together

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/everything.png" width="180" align="right" alt="Everything together">

```js
ZCode.generatePermanent({
  userId: 'demo-everything', pin: '2468', appSecret,
  style: {
    fill: ZCodeFill.radial(['#000033', '#7b1fa2']),
    rounding: 0.5,
    gap: 0.08,
    centerImage: centerImage(logoPngBytes, 'png', { radius: 0.085 }),
  },
});
```

<br clear="right">

### Background

```js
style: { background: '#fff8e1' }          // a light color
style: { background: 'transparent' }      // none: the code sits on whatever you place it on
```

### Rules that keep a styled code scannable

- **Use dark inks.** A scanner sees grayscale, so every ink color must be clearly darker than the background. Yellow, light
  orange and similar colors are refused with a `ZCodeGenerateError` whose `status` is `'lowContrast'`. Gradients can run
  between any dark colors.
- **Keep the center image small.** It can take up to 0.09 of the code's radius, so a dark ring remains around it.
- **Light backgrounds only.** Dark ink on a light background is what scanners expect.
- **The standard black-and-white code** is the default, and the safest choice for the harshest conditions.

## Payload size

A code can hold up to **3,400 bytes** of text or raw data. The generator picks the smallest of six capacity tiers that fits
your data, so a short ID gives a simple, open code and a large payload gives a denser one.

| Tier | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| Holds up to (bytes) | 56 | 346 | 827 | 1,495 | 2,360 | 3,400 |

## Scanning tips

- **Size.** The code should span at least a quarter of the frame width. Bigger payloads make denser codes, which need to
  appear larger in the frame.
- **Light and focus.** Even light and a steady, focused camera matter more than anything else. Glare across the code is the
  most common reason a code will not read.
- **Contrast.** Keep inks dark. The standard black-and-white code is always the most forgiving choice.
- **PIN prompts.** Keep the frame that returned `needsPin` and verify *that same frame* again with the PIN. By the time
  it has been typed, the phone has usually moved away from the code.

## API

| | |
|---|---|
| `ZCode.generatePermanent({ userId \| data, appSecret, pin?, keyId?, style? })` | A code that never expires. Returns SVG. |
| `ZCode.generateTemporary({ userId \| data, expiry, appSecret, pin?, keyId?, style? })` | A code that expires. Returns SVG. |
| `ZCode.verifyImage({ rgba \| grayscalePixels, width, height, appSecret, enteredPin?, currentTime? })` | Find and decode a code. Returns a `ZCodeVerifyResult`. |
| `ZCode.maxDataLength`, `ZCode.tierCapacities` | The size limits. |
| `ZCodeFill.solid / linear / radial` | Build a fill. |
| `centerImage(bytes, type, { radius?, plate? })` | A logo in the middle. |
| `grayscaleFromRgba(rgba, width, height)` | RGBA to 8-bit grayscale. |
| `ZCodeGenerateError` | Thrown when a code cannot be generated; `status` says why: `'weakSecret'`, `'payloadTooBig'`, `'invalidArgs'`, `'lowContrast'` or `'badStyle'`. |

## Good to know

- **Keep the app secret private.** Every key is derived from it, and it must be at least 16 bytes. Keep it in secure
  storage or on your server, not in source control. Anything shipped inside an app can in principle be extracted, so for
  high-value checks verify on a server.
- **A PIN protects the contents.** A code with a PIN cannot be decrypted without it, by any scanner. A short PIN can be
  guessed by someone who also holds your app secret; use a longer one where that matters.
- **Expiry is checked before decryption.** An expired code returns no data. Because an offline scanner enforces expiry
  with its own clock, use a server check or key rotation (`keyId`) when expiry must be unbypassable.
- **Styling never changes what a code holds.** A styled code is verified with the same secret, PIN and expiry rules as
  the standard one.

## License

See [LICENSE](LICENSE).

---
<sub>Developed by [KMM-ZONE](https://kmm.zone) · zCode: [kmm.zone/zcode](https://kmm.zone/zcode)</sub>
