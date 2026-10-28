## 0.1.0

- **Scanning from an angle.** The detector was rewritten (in zcode-core): it
  now handles viewing angle, in-plane rotation, off-center placement and
  cluttered backgrounds, and no longer reports codes in scenes that contain
  none. The previous detector decoded 0 of 18 realistic synthetic views and
  falsely reported a code in 8 of 12 empty scenes. See zcode-core's README
  for the measured numbers and what they do not cover (no real camera yet).
- **`ZCodeGeometry` is now the code's elliptical outline** (`axisA`, `axisB`,
  `angle`, plus `radius` = sqrt(axisA\*axisB)), since a tilted circle is an
  ellipse. Source-compatible for `centerX`/`centerY`/`radius`.
- **Added `ZCode.verifyImageAsync`** — runs on a background isolate.
- **Fixed: static-analysis errors.** `dart:ffi` and `package:ffi` were
  imported with prefixes, which stops Dart applying their extension members
  (`toNativeUtf8`, `asTypedList`, `.ref`, ...). Imported unprefixed now.
  Also: public typedef names, removed an unused `ffigen` dev dependency,
  `publish_to: none` (placeholder homepage).
- **Added: `sync_core.sh --check`** (CI drift detection) and
  `tool/adopt_core_submodule.sh` (track the zcode-core GitHub repo as a
  submodule).
- Struct change: `zcode_geometry` is now 28 bytes (was 16). Verified by
  `tool/verify_abi.py`.
- Removed `zcode_detect_from_grayscale` from the C API: with rotation unknown
  there is no single set of bits to return. (Not bound from Dart.)

Still true: the Dart layer itself has not been run or analyzed (no Dart SDK
where it was written) — see README.md "Status".

## 0.0.1

- **iOS/macOS: Swift Package Manager support** (`ios/zcode/Package.swift`,
  `macos/zcode/Package.swift`), with the podspecs kept and repointed at
  the same source.
- **Fixed: relative `#include "../include/zcode.h"`** in the vendored C
  source, which would have been a hard compile error in this package's
  layout. Now a bare include.
- **Fixed: exported symbols.** Public C functions are marked `ZCODE_API`
  so release builds don't dead-strip them on iOS/macOS and Windows DLLs
  actually export them.
- **Added: `ZCodeVerifyResult.geometry`** (`ZCodeGeometry`: center +
  radius in image pixels), reported whenever a code is located, even if
  decoding then fails.
- **Added: `sync_core.sh`** (three vendored locations) and
  `tool/verify_abi.py` (ctypes check of the C ABI the Dart bindings
  depend on).
- Removed zcode-core's three outer decorative rings from generated codes.

Still true: the Dart layer itself has not been run (no Dart SDK where it
was written) — see README.md "Status".

## 0.0.1

Initial version. Wraps zcode-core via dart:ffi.
