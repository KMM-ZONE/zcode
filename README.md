# zcode

Dart/Flutter wrapper for [zcode-core](../zcode-core) — generate and verify
zCode permanent/temporary circular "fingerprint" codes, locally, no
backend required.

## Status — read this before using it

What has and hasn't been verified, by layer:

| Layer                                                     | Status                                                                                                                                                                                                                                               |
| --------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **zcode-core** (the C engine)                             | Genuinely tested: 25 pipeline checks, 2000 randomized Reed-Solomon trials, 20 checks through real rasterized images. See its README.                                                                                                                 |
| **The C ABI this package's Dart code depends on**         | Verified by `tool/verify_abi.py`: builds the shared library from this package's own `src/`, confirms exports, and drives it through `ctypes` with struct layouts and signatures mirroring `lib/src/zcode_bindings.dart` field-for-field (13 checks). |
| **The Dart code itself** (`lib/`)                         | **Not run.** No Dart/Flutter SDK was available where this was written. The ABI it depends on is verified; the Dart code that uses it is not.                                                                                                         |
| **Native build files** (CMake, `Package.swift`, podspecs) | Source compiles cleanly with `gcc` using each build system's exact include paths (all three vendored locations, zero warnings). The build files themselves were **not run** through CMake/Gradle/Xcode/SPM.                                          |

**Before trusting this:** `flutter pub get`, run the example, and confirm a
generate → verify round trip reads `userId`/`expiry`/`hasPin` back
correctly — then build for every platform you ship to.

## Architecture: where zcode-core comes from

The C source is vendored into this package (`src/` and two more copies —
below). That's normal and expected for a Flutter FFI plugin, not a
shortcut: it's how `flutter create --template=plugin_ffi` scaffolds
native code, and it's how virtually every Flutter plugin wrapping a C
library works. There's no universal "depend on a precompiled C library"
mechanism across CocoaPods/SPM (iOS/macOS), Gradle/CMake (Android) and
CMake (Linux/Windows) at once — each needs local _source_ to compile
itself. And pub.dev is a Dart registry; it has no concept of versioned C
source, so **you do not publish zcode-core to pub.dev** for this to work.

The real risk isn't vendoring, it's a **silently drifting copy**. Two
ways to manage that:

**Now — `./sync_core.sh /path/to/zcode-core`.** Copies the core into all
three locations, shows a diff first, refuses to overwrite this package's
own `src/CMakeLists.txt`. (Tested: it detects drift independently in each
location, repairs it, and a second run reports in-sync.) Follow it with
`python3 tool/verify_abi.py`.

**Recommended once zcode-core has its own git repo — a git submodule.**
No registry needed, just two git repos (private is fine):

```sh
cd zcode
git rm -r src
git submodule add <zcode-core-repo-url> src
# update later:   cd src && git pull origin main && cd .. && git add src && git commit
# fresh clone:    git clone --recurse-submodules <zcode-repo-url>
```

That makes the core a versioned pointer (git records exactly which
zcode-core commit each zcode release was built against) instead of a dead
copy. Note SPM needs its own copy inside `ios/` and `macos/` regardless
(see below), so with a submodule you'd still run a small copy step for
those two — the submodule solves "which core version is this", not the
SPM-layout requirement.

### Why three copies, not one

| Location                     | Used by                        |
| ---------------------------- | ------------------------------ |
| `src/`                       | CMake: Android, Linux, Windows |
| `ios/zcode/Sources/zcode/`   | SPM **and** CocoaPods: iOS     |
| `macos/zcode/Sources/zcode/` | SPM **and** CocoaPods: macOS   |

Swift Package Manager requires source to physically live inside the
package directory — it can't reach out to a sibling `../src` the way
CocoaPods could. So iOS/macOS get their own copy, which both
`Package.swift` and the `.podspec` point at (one location per platform,
not one per build system). All three are written by `sync_core.sh`.

### A bug this restructuring caught

`zcode-core`'s `zcode.c` and `payload.h` originally used
`#include "../include/zcode.h"` — a relative path that only worked
because `include/` happened to sit next to `src/` in zcode-core. Vendored
into any other layout it's a hard compile error, and it sat undetected in
the first version of this package because nothing was ever compiled here.
Both now use a bare `#include "zcode.h"`, resolved through the include
paths every build config already sets up.

## Native builds

- **Android / Linux / Windows:** CMake (`src/CMakeLists.txt`), producing
  `libzcode.so` / `zcode.dll`.
- **iOS / macOS:** Swift Package Manager (`ios/zcode/Package.swift`,
  `macos/zcode/Package.swift`) **and** CocoaPods (`*.podspec`). Flutter
  plugins are expected to support both for now. Symbols are linked into
  the app; Dart resolves them via `DynamicLibrary.process()`.

### Release builds: exported symbols

Every public C function is marked `ZCODE_API`. Without it:

- **iOS/macOS release builds dead-strip** C functions that nothing in
  native code references (the linker can't see Dart's runtime
  `lookup()`), and lookup fails with "symbol not found".
- **Windows DLLs export nothing** unless told to.

The shared-library export (`nm -D`) is verified; actual release-build
behavior on iOS/macOS/Windows was not run.

### "CocoaPods not installed" when building for iOS

That error means Flutter fell back to CocoaPods because a plugin
(previously `zcode`) lacked SPM support. `zcode` now has it, so that
specific trigger is gone. If you still see it, either another plugin in
your app also lacks SPM (then `brew install cocoapods` is the fix), or SPM
isn't enabled in your Flutter install (`flutter config
--enable-swift-package-manager`). Not verified against a real Flutter
build.

## Usage

```dart
import 'dart:convert';
import 'dart:typed_data';
import 'package:zcode/zcode.dart';

final secret = Uint8List.fromList(utf8.encode('your-app-secret'));

final svg = ZCode.generatePermanent(userId: 'alice-123', appSecret: secret);
// SVG text — render with flutter_svg or a WebView; this package does no
// rendering beyond producing the SVG.

final tempSvg = ZCode.generateTemporary(
  userId: 'bob-456',
  expiry: DateTime.now().add(const Duration(hours: 2)),
  tempPin: '4821',
  appSecret: secret,
);

// Verify a raw 8-bit grayscale buffer (row-major, width*height bytes).
final result = ZCode.verifyImage(
  grayscalePixels: bytes, width: w, height: h,
  appSecret: secret, enteredPin: userEnteredPin,
);

if (result.needsPin) { /* prompt, then call again with enteredPin */ }
else if (result.isValid) { print('Accepted: ${result.payload!.userId}'); }
else { print('Rejected: ${result.status}'); }

// Where the code was found, in PIXELS of the image you passed in — for a
// tracking overlay. Present whenever a code was located, even if decoding
// then failed, so a tracker can show "a code is here" regardless of validity.
final g = result.geometry;   // ZCodeGeometry(centerX, centerY, radius) or null
```

`verifyImage` runs synchronously on the calling isolate. Detection and
decode are fast in C, but if you poll frequently on large frames, consider
running it in a background isolate — not done here, not profiled.

## What this package does NOT do

- **No camera/image capture** — you supply the grayscale buffer.
- **No SVG rendering widget.**
- **No bits-level API** — internal plumbing in the C header.
- **No CSPRNG fix.** zcode-core's PIN salt still uses `rand()` — flagged
  there, not production-safe. See zcode-core/README.md "Security notes."

## Layout

```
src/                        Vendored zcode-core (CMake: Android/Linux/Windows)
ios/zcode/                  Package.swift + Sources/zcode/  (SPM + CocoaPods)
macos/zcode/                Package.swift + Sources/zcode/  (SPM + CocoaPods)
ios/zcode.podspec, macos/zcode.podspec
android/, linux/, windows/  Thin wrappers delegating to src/CMakeLists.txt
lib/zcode.dart              Public API
lib/src/zcode_bindings.dart Raw FFI declarations
sync_core.sh                Syncs zcode-core into all three vendored copies
tool/verify_abi.py          Verifies the C ABI the Dart bindings depend on
```
