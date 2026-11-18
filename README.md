<p align="center"><img src="assets/z-code.svg" width="96" alt="zCode"></p>

# zcode

**Encrypted, PIN-protected, expiring circular codes — an upgraded QR code — for Flutter.** Generate a code, then scan it from
a camera frame even at an angle. Developed by [KMM-ZONE](https://kmm.zone) · [kmm.zone/zcode](https://kmm.zone/zcode).

- **Encrypted.** The payload (up to **3,400 bytes**; a QR code's largest version holds 2,953) is encrypted under your
  app secret. A scanner without the key can read nothing and forge nothing.
- **PIN on any code** (permanent or temporary). The PIN is part of the key: no PIN, no decryption, even for a custom scanner.
- **Expiring.** Expired codes are rejected *before* decryption and return no data.
- **Scans from the side**, rotated, off-centre, in cluttered scenes.

```dart
import 'package:zcode/zcode.dart';

final secret = Uint8List.fromList(utf8.encode('at-least-16-bytes-of-secret'));   // keep it out of source

final svg = ZCode.generatePermanent(userId: 'alice-123', pin: '9090', appSecret: secret);   // an SVG string
final temp = ZCode.generateTemporary(userId: 'guest', expiry: DateTime.now().add(const Duration(hours: 2)), appSecret: secret);

final r = await ZCode.verifyImageAsync(grayscalePixels: px, width: w, height: h, appSecret: secret);
if (r.needsPin)      { /* prompt, then verify the SAME frame again with enteredPin: ... */ }
else if (r.isValid)  { print(r.payload!.userId); }          // r.payload!.data for raw bytes
else                 { print(r.status); }                   // expired, wrong PIN, ... r.header says why
// r.geometry: the code's outline (an ellipse when tilted) in pixels, for a tracking overlay
```

**PIN prompts:** keep the frame that returned `needsPin` and verify *that* frame with the PIN; by the time it has been
typed the phone has usually moved away from the code.

## Read this before relying on it

- **Security:** what a PIN and an expiry do and don't guarantee — in particular that an offline verifier can't make
  expiry unbypassable, and that a short PIN is weak against someone who holds your app secret — is spelled out in the
  [zcode-core security model](https://kmm.zone/zcode). The app secret must be at least 16 bytes.
- **Never tested on a real camera.** Detection was measured only against synthetic camera frames (92% over 0–65° tilt,
  0 false detections in 30 empty scenes). A code should span at least a quarter of the frame width.
- **Bigger payloads need a bigger code.** Capacity comes in six tiers; tiers 0–4 scan dependably in tests, tier 5 does not.
- **The Dart code has never been compiled or analyzed** (no Dart SDK where it was written). Run `flutter analyze` first.
- Targets **Flutter 3.50 / Dart 3.14**. iOS and macOS use **Swift Package Manager only** (via `zcode_core`; no CocoaPods).
- This package contains no native code: it depends on [`zcode_core`](https://pub.dev/packages/zcode_core), which carries the
  prebuilt binaries. Until `zcode_core` is on pub.dev, add a `dependency_overrides` entry pointing at its folder.

---
<sub>Developed by [KMM-ZONE](https://kmm.zone) · zCode: [kmm.zone/zcode](https://kmm.zone/zcode)</sub>
