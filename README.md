# zcode

Dart/Flutter wrapper for [zcode-core](../zcode-core) — generate and verify
zCode permanent/temporary circular "fingerprint" codes, locally, no
backend required.

## Status — read this before using it

What has and hasn't been verified, by layer:

| Layer                                                     | Status                                                                                                                                                                                                                                                                                                                                 |
| --------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **zcode-core** (the C engine)                             | Tested: 25 pipeline checks, 2000 randomized Reed-Solomon trials, 20 checks through real rasterized images, and a synthetic-camera harness (tilt, rotation, clutter, blur, noise, lighting): ~85% decoded across 0-65° tilt, 0/30 false positives. **Not tested against an actual camera.** See its README.                             |
| **The C ABI this package's Dart code depends on**         | Verified by `tool/verify_abi.py`: builds the shared library from this package's own `src/`, confirms exports, and drives it through `ctypes` with struct layouts and signatures mirroring `lib/src/zcode_bindings.dart` field-for-field (13 checks, including the PIN flow).                                                           |
| **The Dart code itself** (`lib/`)                         | **Not run, and not analyzed.** No Dart SDK was available where this was written, so `dart analyze` has never been run on it. It parses cleanly with a real Dart grammar and has been reviewed for the specific static-analysis traps below — but "parses" is not "analyzes clean," and the first thing to do is run `flutter analyze`. |
| **Native build files** (CMake, `Package.swift`, podspecs) | Source compiles cleanly with `gcc` using each build system's exact include paths (all three vendored locations, zero warnings). The build files themselves were **not run** through CMake/Gradle/Xcode/SPM.                                                                                                                            |

**Before trusting this:** `flutter pub get`, `flutter analyze`, run the
example, confirm a generate -> verify round trip reads
`userId`/`expiry`/`hasPin` back, then build for every platform you ship to.

### Static-analysis traps this code was reviewed for

- **Extension members need unprefixed imports.** `toNativeUtf8`,
  `toDartString`, `asTypedList`, `.ref`, `.value` and indexing an `Array`
  are all extension members. Dart does not apply an extension implicitly
  when its library is imported under a prefix, so the first version of this
  package (which imported `dart:ffi as ffi` and `package:ffi as pkg_ffi`)
  would have reported every one of them as undefined. Both are now imported
  unprefixed.
- A bulk find-and-replace while fixing that once turned
  `package:ffi/ffi.dart` into `package:ffi/dart` — caught on review, and a
  reminder that "parses" proves little.
- Private typedef names in a public class's public fields (a lint) — the
  typedefs are now public.
- An unused `ffigen` dev dependency — removed.

## Architecture: where zcode-core comes from

The C source is vendored into this package (`src/` and two more copies —
below). That's normal for a Flutter FFI plugin, not a shortcut: it's how
`flutter create --template=plugin_ffi` scaffolds native code. There's no
universal "depend on a precompiled C library" mechanism across CocoaPods/SPM
(iOS/macOS), Gradle/CMake (Android) and CMake (Linux/Windows) at once —
each needs local _source_. And pub.dev is a Dart registry with no concept of
versioned C source, so **you do not publish zcode-core to pub.dev**.

### Using the zcode-core repository (recommended)

Track https://github.com/KMM-ZONE/zcode-core as a **git submodule** at
`third_party/zcode-core`, and use `sync_core.sh` to materialise it into the
committed copies:

```sh
tool/adopt_core_submodule.sh        # one time: adds the submodule + syncs
# later, to pick up a new zcode-core commit:
git submodule update --remote third_party/zcode-core
./sync_core.sh third_party/zcode-core --apply
python3 tool/verify_abi.py
# in CI — fails the build if the committed copies drift from the submodule:
git submodule update --init && ./sync_core.sh third_party/zcode-core --check
```

**Why the committed copies must stay even with a submodule.** The
submodule makes the core a versioned pointer (git records exactly which
zcode-core commit each release was built against). But to my knowledge
`pub` does **not** fetch submodules for `git:` dependencies, so an app that
depends on this package by git URL would receive an empty core folder. The
committed copies are what make the package self-contained wherever it's
consumed; the submodule is your source of truth, and `--check` keeps the
two honest. (If you only ever consume this package as a local `path:`
dependency from a recursive checkout, the submodule alone would do.)

The workflow above (adopt, drift detection, resync) was tested end to end
against a local stand-in repository. It was **not** tested against your
actual repository — that one is private and I had no credentials, so
whoever runs it needs git access (and so does CI).

### Without the repository: `./sync_core.sh /path/to/zcode-core`

Same script, pointed at any checkout. Copies the core into all three
locations, shows a diff first, never overwrites this package's own
`src/CMakeLists.txt`. Tested: detects drift independently in each location,
repairs it, and a second run reports in-sync.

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
// The detector handles viewing angle, rotation, and clutter — the code does
// not need to be held square-on or upright.
final result = await ZCode.verifyImageAsync(   // runs on a background isolate
  grayscalePixels: bytes, width: w, height: h,
  appSecret: secret, enteredPin: userEnteredPin,
);
// (ZCode.verifyImage is the synchronous equivalent.)

if (result.needsPin) { /* prompt, then verify the SAME frame again with enteredPin */ }
else if (result.isValid) { print('Accepted: ${result.payload!.userId}'); }
else { print('Rejected: ${result.status}'); }

// Where the code was found, in PIXELS of the image you passed in, for a
// tracking overlay. Present whenever a code with zCode structure was
// located, even if decoding then failed — and NOT for random dark regions.
// Viewed at an angle the outline is an ellipse:
final g = result.geometry; // centerX, centerY, axisA >= axisB, angle (rad), radius
```

**PIN prompts: verify the frame you already have.** When a result says
`needsPin`, keep that frame's pixels and verify _that same frame_ once the
user types the PIN. Re-capturing a fresh frame at submit time is a trap: the
user has usually lowered the phone to type, so the new frame has no code in
it. (The first version of the demo screen did exactly this, and a correct PIN
appeared to fail.)

`verifyImage` runs synchronously on the calling isolate (~20-30ms for a phone-sized frame on a desktop CPU; more on a phone). Use `verifyImageAsync` for live scanning. It spawns a short-lived isolate per call (a few ms of overhead) — simple, not profiled on a device.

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
sync_core.sh                Syncs zcode-core into all three vendored copies (--check for CI)
tool/adopt_core_submodule.sh  One-time: track the zcode-core repo as a submodule
tool/verify_abi.py          Verifies the C ABI the Dart bindings depend on
```
