<p align="center"><img src="assets/z-code.svg" width="96" alt="zCode"></p>

# zcode

**Encrypted, PIN-protected, expiring circular codes for Flutter.** Generate a zCode, then scan it from a camera frame,
even when the code is viewed at an angle.

- **Encrypted.** The payload (up to **3,400 bytes**) is encrypted under your app secret. A scanner without the key
  can neither read nor forge a code.
- **PIN on any code.** Permanent or temporary, a PIN is part of the key: no PIN, no decryption.
- **Expiring.** Temporary codes are rejected once they expire, before anything is decrypted.
- **Scans from the side**, rotated, off-centre, and among other things in the frame.
- **Binary-safe.** Store text or raw bytes.

## Platforms

Android, iOS, macOS, Linux and Windows. (The web is not supported.) iOS and macOS work with Swift Package Manager or
CocoaPods. The native engine arrives through [`zcode_core`](https://pub.dev/packages/zcode_core), which is added
automatically.

## Installation

```yaml
dependencies:
  zcode: ^1.0.0
```

## Quick start

```dart
import 'dart:convert';
import 'dart:typed_data';

import 'package:zcode/zcode.dart';

final secret = Uint8List.fromList(utf8.encode('your-secret-of-at-least-16-bytes'));

// Generate (returns an SVG string).
final svg = ZCode.generatePermanent(userId: 'alice-123', pin: '9090', appSecret: secret);
final temp = ZCode.generateTemporary(
  userId: 'guest-42',
  expiry: DateTime.now().add(const Duration(hours: 2)),
  appSecret: secret,
);

// Scan: pass an 8-bit grayscale camera frame.
final result = await ZCode.verifyImageAsync(
  grayscalePixels: pixels,
  width: width,
  height: height,
  appSecret: secret,
);

if (result.needsPin) {
  // Ask for the PIN, then verify the same frame again with enteredPin.
} else if (result.isValid) {
  print(result.payload!.userId); // or result.payload!.data for raw bytes
} else {
  print(result.status); // expired, wrong PIN, ...
}
```

`result.geometry` gives the code's outline in pixels (an ellipse when the code is tilted), which is handy for drawing a
tracking overlay.

### PIN prompts

Keep the frame that returned `needsPin` and verify **that same frame** with the PIN. By the time a PIN has been typed,
the phone has usually moved away from the code.

## Payload size

You can store up to 3,400 bytes (`ZCode.maxDataLength`). The generator chooses the smallest of six capacity tiers
(`ZCode.tierCapacities`) that fits your data. Larger payloads make a denser code, which has to appear larger in the
camera frame to scan; as a rule of thumb the code should span at least a quarter of the frame width, and more for
bigger payloads.

## API

|                                                    |                                                                                                                        |
| -------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------- |
| `ZCode.generatePermanent(...)`                     | A code that never expires. Optional `pin`, `keyId`.                                                                    |
| `ZCode.generateTemporary(...)`                     | A code with an `expiry`. Optional `pin`, `keyId`.                                                                      |
| `ZCode.verifyImage(...)` / `verifyImageAsync(...)` | Find and decode a code in a frame.                                                                                     |
| `ZCodeVerifyResult`                                | `status`, `payload`, `geometry`, and a `header` (type, expiry, PIN, key id) even when the code could not be decrypted. |
| `ZCodePayload`                                     | `data` (bytes), `userId` (text), `type`, `expiry`, `hasPin`, `keyId`.                                                  |

## Good to know

- **Keep the app secret private.** Every key is derived from it, and it must be at least 16 bytes. Store it in secure storage
  or on your server, not in source control. Anything shipped inside an app can in principle be extracted, so for
  high-value checks verify on a server.
- **A PIN protects the contents.** A code with a PIN cannot be decrypted without it, by any scanner. A short PIN can be
  guessed by someone who also holds your app secret; use a longer one where that matters.
- **Expiry is checked before decryption.** An expired code returns no data. Because an offline scanner enforces expiry
  with its own clock, use a server check or key rotation (`keyId`) when expiry must be unbypassable.

## License

See [LICENSE](LICENSE).

---

<sub>Developed by [KMM-ZONE](https://kmm.zone) · zCode: [kmm.zone/zcode](https://kmm.zone/zcode)</sub>
