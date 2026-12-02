# Changelog

## 1.0.0

First stable release.

- Encrypted payloads, up to 3,400 bytes, text or raw binary.
- PIN protection on permanent and temporary codes.
- Temporary codes are rejected when expired, before anything is decrypted.
- Codes can be scanned at an angle, rotated and off-centre.
- Key ids, so an issuer can rotate secrets.
- Friendly API over the `zcode_core` native engine: `generatePermanent`, `generateTemporary`, `verifyImage`, `verifyImageAsync`.
- Works with Swift Package Manager or CocoaPods on iOS and macOS.

## 0.2.0

- **Rebuilt on `zcode_core`.** The C sources are no longer copied into this package; the native code arrives as prebuilt
  binaries through the `zcode_core` dependency. There is no `sync_core.sh` any more, and nothing native to build here.
- **Encrypted payloads; PIN on permanent codes too; capacity up to 3,400 bytes** (was 32). New `data` (raw bytes)
  alongside `userId` (text); new `pin` and `keyId`; `tempPin` still works.
- `ZCodePayload` gained `data`, `keyId`, `layout`; `ZCodeVerifyResult` gained `header` (the non-secret part of a code that
  couldn't be decrypted: expired, needs a PIN, ...). Expired and PIN-pending codes return **no** payload.
- App secrets under 16 bytes are rejected (`ZCodeStatus.errWeakSecret`).
- Scanning handles viewing angle, rotation and clutter; geometry is the code's elliptical outline.
- Targets Flutter 3.50 / Dart 3.14 (`sdk: ^3.14.0`, `flutter: ">=1.17.0"`); iOS and macOS are SwiftPM-only (no CocoaPods).
- Code made by 1.x is **not** readable by 2.x.
- Fixed: `int.clamp` typed `num` passed where an `int` is required; unprefixed `dart:ffi`/`package:ffi` imports so the
  extension members resolve.
