/// Dart/Flutter wrapper for zcode-core.
///
/// This package is FFI plumbing over a C engine (zcode-core) that has
/// been extensively tested on its own (crypto vectors, Reed-Solomon
/// recovery, a full generate/decode pipeline, and image-based detection
/// against real rasterized pixels — see zcode-core/README.md for exact,
/// reproducible numbers). The Dart layer in this package has NOT been
/// run — no Dart/Flutter SDK was available in the sandbox this was
/// built in. The struct layout was cross-checked against the compiled
/// C ABI by hand (see lib/src/zcode_bindings.dart's header comment), but
/// "cross-checked by hand" is not the same guarantee as "executed."
/// Please run the example app and, ideally, a round trip against known
/// values before trusting this in anything real.
library;

import 'dart:convert';
// Unprefixed on purpose — see the note at the top of src/zcode_bindings.dart.
import 'dart:ffi';
import 'dart:isolate';
import 'dart:typed_data';
import 'package:ffi/ffi.dart';

import 'src/zcode_bindings.dart';

export 'src/zcode_bindings.dart' show ZCodeStatus, ZCodeType;

/// A decoded, verified zCode payload.
class ZCodePayload {
  const ZCodePayload({
    required this.type,
    required this.userId,
    required this.expiry,
    required this.hasPin,
  });

  final ZCodeType type;
  final String userId;

  /// Unix seconds. 0 / meaningless for [ZCodeType.permanent].
  final int expiry;

  /// Only meaningful for [ZCodeType.temporary].
  final bool hasPin;

  @override
  String toString() =>
      'ZCodePayload(type: $type, userId: $userId, expiry: $expiry, hasPin: $hasPin)';
}

/// Where the detector found a zCode, in **pixels of the image passed to
/// [ZCode.verifyImage]** (not normalized — you know your own image size).
///
/// The code's outline is the image of a circle, so viewed at an angle it is
/// an ellipse: [centerX]/[centerY], semi-axes [axisA] >= [axisB], and
/// [angle] — the direction of the major axis in radians from +x (image y
/// points down). [radius] is sqrt(axisA * axisB) for callers that just want
/// a circle.
///
/// Reported only when the detector found something with a zCode's actual
/// structure (dark disc, light gap, a ring of ~64 dashes) — not merely a dark
/// region — so it doesn't wander onto random scenery. Accurate to about a
/// pixel on synthetic renders; not yet tested on a real camera.
class ZCodeGeometry {
  const ZCodeGeometry({
    required this.centerX,
    required this.centerY,
    required this.radius,
    required this.axisA,
    required this.axisB,
    required this.angle,
  });

  final double centerX;
  final double centerY;
  final double radius;
  final double axisA;
  final double axisB;
  final double angle;

  @override
  String toString() =>
      'ZCodeGeometry(center: ($centerX, $centerY), axes: ($axisA, $axisB), angle: $angle)';
}

/// Result of [ZCode.verifyImage].
class ZCodeVerifyResult {
  const ZCodeVerifyResult(this.status, this.payload, {this.geometry});

  final ZCodeStatus status;

  /// Non-null only when [status] is [ZCodeStatus.ok].
  final ZCodePayload? payload;

  /// Non-null whenever the detector located a code, **even if decoding
  /// then failed** (unreadable, expired, wrong PIN, tampered, ...), so a
  /// tracker can show "a code is here" independent of whether it turned
  /// out to be valid. Null means nothing code-like was found at all.
  final ZCodeGeometry? geometry;

  /// True only for a fully accepted code — not expired, and (if it has
  /// one) the PIN matched.
  bool get isValid => status == ZCodeStatus.ok;

  /// True when the code is otherwise valid but a PIN still needs to be
  /// collected from the person and verification retried with it.
  bool get needsPin => status == ZCodeStatus.needsPin;

  @override
  String toString() =>
      'ZCodeVerifyResult(status: $status, payload: $payload, geometry: $geometry)';
}

/// Thrown when native generation fails (invalid input, buffer too small,
/// payload too big for the grid's capacity — see zcode-core's README
/// "Capacity budget"). Verification failures are NOT exceptions — they
/// come back as a normal [ZCodeVerifyResult] with a non-ok [ZCodeStatus],
/// since "this code is expired" or "wrong PIN" are expected outcomes of
/// calling verify, not exceptional program states.
class ZCodeGenerateException implements Exception {
  ZCodeGenerateException(this.status, this.message);
  final ZCodeStatus status;
  final String message;

  @override
  String toString() => 'ZCodeGenerateException($status): $message';
}

class ZCode {
  ZCode._();

  static final ZCodeBindings _b = ZCodeBindings();

  /// Max SVG output size this package will accept from native before
  /// giving up — generous relative to what zcode-core's own examples
  /// produced (tens of KB; see zcode-core/examples/). Raise if your
  /// rendering parameters produce larger output.
  static const int _maxSvgBytes = 4 * 1024 * 1024;

  static String _statusMessage(ZCodeStatus status) {
    final ptr = _b.statusString(status.value);
    return ptr.toDartString();
  }

  /// Generates a permanent zCode for [userId] and returns it as an SVG
  /// document (string). [appSecret] is the HMAC key used for tamper
  /// resistance — see zcode-core's README/DESIGN.md for what this does
  /// and does not protect against (it's a local, on-device key, not a
  /// substitute for server-side signing if that threat model matters).
  static String generatePermanent({
    required String userId,
    required Uint8List appSecret,
  }) {
    final userIdPtr = userId.toNativeUtf8();
    final secretPtr = calloc<Uint8>(appSecret.length);
    final svgPtr = calloc<Uint8>(_maxSvgBytes);
    final lenPtr = calloc<Size>();
    lenPtr.value = _maxSvgBytes;

    try {
      secretPtr.asTypedList(appSecret.length).setAll(0, appSecret);

      final status = ZCodeStatus.fromValue(_b.generatePermanent(
        userIdPtr,
        secretPtr,
        appSecret.length,
        svgPtr,
        lenPtr,
      ));

      if (status != ZCodeStatus.ok) {
        throw ZCodeGenerateException(status, _statusMessage(status));
      }
      return utf8.decode(svgPtr.asTypedList(lenPtr.value));
    } finally {
      calloc.free(userIdPtr);
      calloc.free(secretPtr);
      calloc.free(svgPtr);
      calloc.free(lenPtr);
    }
  }

  /// Generates a temporary zCode. [expiry] is converted to unix seconds.
  /// [tempPin], if non-null, is required to verify this code
  /// successfully — see [ZCode.verifyImage]'s [ZCodeVerifyResult.needsPin].
  static String generateTemporary({
    required String userId,
    required DateTime expiry,
    String? tempPin,
    required Uint8List appSecret,
  }) {
    final userIdPtr = userId.toNativeUtf8();
    final pinPtr = tempPin?.toNativeUtf8() ?? nullptr.cast<Utf8>();
    final secretPtr = calloc<Uint8>(appSecret.length);
    final svgPtr = calloc<Uint8>(_maxSvgBytes);
    final lenPtr = calloc<Size>();
    lenPtr.value = _maxSvgBytes;

    try {
      secretPtr.asTypedList(appSecret.length).setAll(0, appSecret);
      final expirySeconds = expiry.toUtc().millisecondsSinceEpoch ~/ 1000;

      final status = ZCodeStatus.fromValue(_b.generateTemporary(
        userIdPtr,
        expirySeconds,
        pinPtr,
        secretPtr,
        appSecret.length,
        svgPtr,
        lenPtr,
      ));

      if (status != ZCodeStatus.ok) {
        throw ZCodeGenerateException(status, _statusMessage(status));
      }
      return utf8.decode(svgPtr.asTypedList(lenPtr.value));
    } finally {
      calloc.free(userIdPtr);
      if (tempPin != null) calloc.free(pinPtr);
      calloc.free(secretPtr);
      calloc.free(svgPtr);
      calloc.free(lenPtr);
    }
  }

  /// Verifies a zCode from a raw 8-bit grayscale image buffer
  /// ([grayscalePixels], row-major, exactly `width * height` bytes —
  /// converting a camera frame or decoded image to this format is the
  /// caller's responsibility; this package does no image I/O itself).
  ///
  /// Uses zcode-core's detector, which handles viewing angle, rotation,
  /// off-center placement and clutter — see its README for exactly what's
  /// been measured (synthetic camera views) and, importantly, what hasn't
  /// (a real camera). Takes ~20-30ms for a phone-sized frame on a desktop
  /// CPU, more on a phone: prefer [verifyImageAsync] on the UI isolate. Does not throw for an invalid/expired/wrong-PIN code — check
  /// [ZCodeVerifyResult.status] (or the convenience getters).
  static ZCodeVerifyResult verifyImage({
    required Uint8List grayscalePixels,
    required int width,
    required int height,
    required Uint8List appSecret,
    DateTime? currentTime,
    String? enteredPin,
  }) {
    if (grayscalePixels.length != width * height) {
      throw ArgumentError(
          'grayscalePixels.length (${grayscalePixels.length}) must equal width*height (${width * height})');
    }

    final pixelsPtr = calloc<Uint8>(grayscalePixels.length);
    final secretPtr = calloc<Uint8>(appSecret.length);
    final pinPtr = enteredPin?.toNativeUtf8() ?? nullptr.cast<Utf8>();
    final payloadPtr = calloc<ZCodePayloadNative>();
    final geometryPtr = calloc<ZCodeGeometryNative>();

    try {
      pixelsPtr.asTypedList(grayscalePixels.length).setAll(0, grayscalePixels);
      secretPtr.asTypedList(appSecret.length).setAll(0, appSecret);
      final now = (currentTime ?? DateTime.now()).toUtc().millisecondsSinceEpoch ~/ 1000;

      final statusValue = _b.verifyImage(
        pixelsPtr,
        width,
        height,
        secretPtr,
        appSecret.length,
        now,
        pinPtr,
        payloadPtr,
        geometryPtr,
      );
      final status = ZCodeStatus.fromValue(statusValue);

      // Read geometry BEFORE branching on status: it's set whenever a
      // bullseye was found, even if decoding then failed.
      ZCodeGeometry? geometry;
      final g = geometryPtr.ref;
      if (g.found != 0) {
        geometry = ZCodeGeometry(
          centerX: g.centerX,
          centerY: g.centerY,
          radius: g.radius,
          axisA: g.axisA,
          axisB: g.axisB,
          angle: g.angle,
        );
      }

      if (status != ZCodeStatus.ok) {
        return ZCodeVerifyResult(status, null, geometry: geometry);
      }

      final native = payloadPtr.ref;
      final idBytes = <int>[];
      for (int i = 0; i < 64; i++) {
        final b = native.userIdBytes[i];
        if (b == 0) break;
        idBytes.add(b);
      }

      final payload = ZCodePayload(
        type: ZCodeType.fromValue(native.type),
        userId: utf8.decode(idBytes),
        expiry: native.expiry,
        hasPin: native.hasPin != 0,
      );
      return ZCodeVerifyResult(status, payload, geometry: geometry);
    } finally {
      calloc.free(pixelsPtr);
      calloc.free(secretPtr);
      if (enteredPin != null) calloc.free(pinPtr);
      calloc.free(payloadPtr);
      calloc.free(geometryPtr);
    }
  }

  /// Same as [verifyImage], but runs on a background isolate so a live
  /// camera preview doesn't stutter while it works.
  ///
  /// Each call spawns a short-lived isolate (a few ms of overhead) — fine
  /// at a few calls per second, and deliberately simple. A long-lived
  /// worker isolate would avoid that overhead; not done here, and not
  /// profiled on a device.
  static Future<ZCodeVerifyResult> verifyImageAsync({
    required Uint8List grayscalePixels,
    required int width,
    required int height,
    required Uint8List appSecret,
    DateTime? currentTime,
    String? enteredPin,
  }) {
    // Capture only plain sendable values; the native bindings are created
    // fresh inside the new isolate (statics are per-isolate).
    return Isolate.run(() => verifyImage(
          grayscalePixels: grayscalePixels,
          width: width,
          height: height,
          appSecret: appSecret,
          currentTime: currentTime,
          enteredPin: enteredPin,
        ));
  }
}
