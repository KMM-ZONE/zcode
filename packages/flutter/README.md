<p align="center"><img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/z-code.png" width="110" alt="zCode"></p>

<h1 align="center">zcode</h1>
<p align="center"><b>Encrypted, PIN-protected, expiring circular codes for Flutter.</b><br>
Generate a zCode, style it, and scan it from a camera frame, even at an angle.</p>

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

- **Encrypted.** The payload (up to **3,400 bytes**, text or raw bytes) is encrypted under your app secret. A scanner
  without the key can neither read nor forge a code.
- **PIN on any code.** Permanent or temporary, a PIN is part of the key: no PIN, no decryption.
- **Expiring.** Temporary codes are rejected once they expire, before anything is decrypted.
- **Styled.** Solid colors, linear and radial gradients, rounded modules, gaps, a background, and your logo in the middle.
- **Scans from the side.** Rotated, off-centre, tilted, and among other things in the frame.
- **Key rotation.** Record which secret made a code (`keyId`) so secrets can be rotated.
- **No native setup.** The engine arrives prebuilt through [`zcode_core`](https://pub.dev/packages/zcode_core).

## Platforms

| Android | iOS | macOS | Linux | Windows | Web |
|:-:|:-:|:-:|:-:|:-:|:-:|
| ✅ | ✅ | ✅ | ✅ | ✅ | ❌ |

iOS and macOS work with Swift Package Manager or CocoaPods, whichever your project uses. The web is not supported
(it has no `dart:ffi`).

## Installation

```yaml
dependencies:
  zcode: ^2.0.0
```

```sh
flutter pub add zcode
```

## Quick start

```dart
import 'dart:convert';
import 'dart:typed_data';

import 'package:zcode/zcode.dart';

// Keep this out of source control. At least 16 bytes.
final secret = Uint8List.fromList(utf8.encode('your-secret-of-at-least-16-bytes'));

// Generate. The result is an SVG string.
final svg = ZCode.generatePermanent(userId: 'alice-123', appSecret: secret);

// Scan an 8-bit grayscale frame.
final result = await ZCode.verifyImageAsync(
  grayscalePixels: pixels,
  width: width,
  height: height,
  appSecret: secret,
);

if (result.isValid) {
  print(result.payload!.userId); // alice-123
}
```

Show the SVG with any SVG widget, for example [`flutter_svg`](https://pub.dev/packages/flutter_svg):
`SvgPicture.string(svg)`.

## Generating

### Permanent and temporary codes

```dart
// Never expires.
final permanent = ZCode.generatePermanent(userId: 'alice-123', appSecret: secret);

// Expires in two hours.
final temporary = ZCode.generateTemporary(
  userId: 'guest-42',
  expiry: DateTime.now().add(const Duration(hours: 2)),
  appSecret: secret,
);
```

### Text or raw bytes

Give `userId` for text, or `data` for raw bytes (up to 3,400). Exactly one of the two.

```dart
ZCode.generatePermanent(data: Uint8List.fromList([0, 1, 2, 255]), appSecret: secret);
```

### A PIN

A PIN works on permanent and temporary codes alike (1 to 64 bytes). Without it the code cannot be decrypted.

```dart
ZCode.generatePermanent(userId: 'member-9', pin: '9090', appSecret: secret);
```

### Key ids

`keyId` (0 to 255) records which secret made the code. A verifier can read it even from a code it cannot decrypt, so it
knows which secret to try.

```dart
ZCode.generatePermanent(userId: 'alice-123', keyId: 3, appSecret: secretNumber3);
```

## Scanning

`verifyImage` and `verifyImageAsync` take an **8-bit grayscale** image (`width * height` bytes). Use `verifyImageAsync`
for a live camera preview so the work runs off the UI isolate.

```dart
final result = await ZCode.verifyImageAsync(
  grayscalePixels: pixels,
  width: width,
  height: height,
  appSecret: secret,
  enteredPin: pinIfYouHaveOne, // optional
);

if (result.needsPin) {
  // Ask for the PIN, then verify the SAME frame again with enteredPin.
} else if (result.isValid) {
  final payload = result.payload!;
  print(payload.userId);   // the data as text
  print(payload.data);     // the data as bytes
  print(payload.type);     // ZCodeType.permanent or ZCodeType.temporary
  print(payload.expiresAt); // null for permanent codes
} else {
  print(result.status);    // expired, wrong PIN, ...
  print(result.header);    // what the code is, even though it could not be read
}
```

`result.geometry` gives the code's outline in pixels (an ellipse when the code is tilted), so you can draw a tracking
overlay on the preview.

### Turning a camera frame into grayscale

On Android a YUV frame's first plane **is** the grayscale image (watch for row padding). An example with the
[`camera`](https://pub.dev/packages/camera) package:

```dart
Uint8List grayscale(CameraImage image) {
  final plane = image.planes[0];
  if (image.format.group == ImageFormatGroup.bgra8888) {
    // iOS: 4 bytes per pixel (B, G, R, A). Rows can be padded, so index with bytesPerRow, not width * 4.
    final out = Uint8List(image.width * image.height);
    for (var y = 0; y < image.height; y++) {
      for (var x = 0; x < image.width; x++) {
        final p = y * plane.bytesPerRow + x * 4;
        out[y * image.width + x] = (plane.bytes[p] * 114 + plane.bytes[p + 1] * 587 + plane.bytes[p + 2] * 299) ~/ 1000;
      }
    }
    return out;
  }
  // YUV: copy each row without its padding.
  final out = Uint8List(image.width * image.height);
  for (var y = 0; y < image.height; y++) {
    out.setRange(y * image.width, (y + 1) * image.width, plane.bytes, y * plane.bytesPerRow);
  }
  return out;
}
```

### Results

| Status | Meaning |
|---|---|
| `ok` | Found, authenticated and decrypted. `payload` is set. |
| `needsPin` | The code is PIN-protected and no PIN was given. Nothing is decrypted. |
| `errWrongPin` | A PIN was given, but it is not the right one. |
| `errExpired` | The code has expired. Nothing is decrypted; `header` says when it expired. |
| `errTampered` | The code was not made with this app secret, or it was altered. |
| `errNotDecodable` | No code was found in the image. |
| `errUnrecoverable` | A code was found but is too damaged or blurred to read. Try another frame. |

`result.header` (type, expiry, whether a PIN is needed, key id) is not secret and is available for the non-`ok` results
above, so your UI can say "expired on Monday" or "enter your PIN". Nothing is ever decrypted in those cases.

## Styling

A zCode doesn't have to be black and white. Styling changes only how the code looks, never what it holds. Pass a
`ZCodeStyle` to `generatePermanent` or `generateTemporary`.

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

```dart
ZCode.generatePermanent(
  userId: 'demo-solid',
  appSecret: secret,
  style: const ZCodeStyle(fill: ZCodeSolidFill(0x1a237e)),
);
```

Colors are `0xRRGGBB` numbers (an alpha byte, as in Flutter's `Color.value`, is ignored).

<br clear="right">

### Linear gradient

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/linear-gradient.png" width="180" align="right" alt="Linear gradient">

```dart
style: const ZCodeStyle(
  fill: ZCodeLinearGradient(
    colors: [0x1a237e, 0x8e24aa],
    angle: 35, // 0 = left to right, 90 = top to bottom
  ),
),
```

Up to 8 colors. Give `positions: [0, 0.4, 1]` to place them yourself.

<br clear="right">

### Radial gradient

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/radial-gradient.png" width="180" align="right" alt="Radial gradient">

```dart
style: const ZCodeStyle(
  fill: ZCodeRadialGradient(
    colors: [0x1a0033, 0xc2185b], // center -> rim
    // centerX: 0, centerY: 0, radius: 1   (in units of the code's radius)
  ),
),
```

<br clear="right">

### Rounded modules

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/rounded.png" width="180" align="right" alt="Rounded modules">

```dart
style: const ZCodeStyle(
  fill: ZCodeSolidFill(0x0d47a1),
  rounding: 0.6, // 0 to 1
  gap: 0.1,      // 0 to 0.4, as a fraction of a module
),
```

<br clear="right">

### Dots

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/dots.png" width="180" align="right" alt="Dots">

```dart
style: const ZCodeStyle(
  fill: ZCodeRadialGradient(colors: [0x311b92, 0xc2185b]),
  rounding: 1, // fully round
  gap: 0.18,
),
```

<br clear="right">

### Your logo in the middle

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/center-image.png" width="180" align="right" alt="Logo in the middle">

```dart
style: ZCodeStyle(
  fill: const ZCodeLinearGradient(colors: [0x0d47a1, 0x6a1b9a], angle: 45),
  centerImage: ZCodeCenterImage(
    bytes: logoPngBytes,            // PNG, JPEG, WebP or SVG
    format: ZCodeImageFormat.png,
    radius: 0.085,                  // up to 0.09
  ),
),
```

The image sits inside the code's dark center disc, clipped to a circle. A transparent image shows on a white plate by
default (`plate:` changes the color, `noPlate: true` removes it).

<br clear="right">

### Everything together

<img src="https://raw.githubusercontent.com/KMM-ZONE/zcode/main/docs/images/everything.png" width="180" align="right" alt="Everything together">

```dart
ZCode.generatePermanent(
  userId: 'demo-everything',
  pin: '2468',
  appSecret: secret,
  style: ZCodeStyle(
    fill: const ZCodeRadialGradient(colors: [0x000033, 0x7b1fa2]),
    rounding: 0.5,
    gap: 0.08,
    centerImage: ZCodeCenterImage(bytes: logoPngBytes, format: ZCodeImageFormat.png, radius: 0.085),
  ),
);
```

<br clear="right">

### Background

```dart
const ZCodeStyle(background: 0xfff8e1);              // a light color
const ZCodeStyle(transparentBackground: true);       // none: the code sits on whatever you place it on
```

### Rules that keep a styled code scannable

- **Use dark inks.** A scanner sees grayscale, so every ink color must be clearly darker than the background. Yellow, light
  orange and similar colors are refused with `ZCodeStatus.errLowContrast`. Gradients can run between any dark colors.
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
| `ZCode.generatePermanent({userId \| data, pin, keyId, style, appSecret})` | A code that never expires. Returns SVG. |
| `ZCode.generateTemporary({userId \| data, expiry, pin, keyId, style, appSecret})` | A code that expires. Returns SVG. |
| `ZCode.verifyImage(...)` / `verifyImageAsync(...)` | Find and decode a code in a grayscale frame. |
| `ZCode.maxDataLength`, `ZCode.tierCapacities` | The size limits. |
| `ZCodeVerifyResult` | `status`, `payload`, `header`, `geometry`, `isValid`, `needsPin`. |
| `ZCodePayload` | `data`, `userId`, `type`, `expiry`, `expiresAt`, `hasPin`, `keyId`, `layout`. |
| `ZCodeStyle` | `fill`, `rounding`, `gap`, `background`, `transparentBackground`, `centerImage`. |
| `ZCodeSolidFill`, `ZCodeLinearGradient`, `ZCodeRadialGradient` | The ink. |
| `ZCodeCenterImage`, `ZCodeImageFormat` | A logo in the middle. |
| `ZCodeGenerateException` | Thrown when a code cannot be generated; `status` and `message` say why. |

When generating can fail, it throws a `ZCodeGenerateException`:

| Status | Meaning |
|---|---|
| `errWeakSecret` | The app secret is shorter than 16 bytes. |
| `errPayloadTooBig` | The data is over 3,400 bytes. |
| `errInvalidArgs` | Empty data, a PIN over 64 bytes, or a key id outside 0–255. |
| `errLowContrast` | A style color is too light to scan. Use a darker ink. |
| `errBadStyle` | A style value is out of range, or the center image is not a valid PNG, JPEG, WebP or SVG. |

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
