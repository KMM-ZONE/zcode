## 1.0.1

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

## 1.0.0

Initial version. Wraps zcode-core via dart:ffi.
