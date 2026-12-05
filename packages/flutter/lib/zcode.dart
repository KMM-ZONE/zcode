/// zCode: encrypted, PIN-protected, expiring circular codes.
///
/// Generate a code, then scan it from a camera frame even at an angle. The payload (up to 3,400 bytes) is encrypted
/// under your app secret; a PIN, if you set one, is part of the key, so nothing can be decrypted without it.
///
/// Developed by KMM-ZONE (https://kmm.zone) - https://kmm.zone/zcode
///
/// ```dart
/// final svg = ZCode.generatePermanent(userId: 'alice-123', pin: '9090', appSecret: secret);
/// final r = await ZCode.verifyImageAsync(grayscalePixels: px, width: w, height: h, appSecret: secret);
/// if (r.needsPin) { /* verify the SAME frame again with enteredPin */ }
/// else if (r.isValid) print(r.payload!.userId);
/// ```
library;

import 'dart:convert';
// Unprefixed on purpose: `.ref`, `.value`, `.asTypedList`, `.toNativeUtf8` and `Array` indexing are EXTENSION members,
// which Dart does not apply implicitly when the library is imported under a prefix.
import 'dart:ffi';
import 'dart:isolate';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';
import 'package:zcode_core/zcode_core.dart';

import 'src/style.dart';

export 'package:zcode_core/zcode_core.dart'
    show ZCodeStatus, ZCodeType, kZCodeMaxDataLen, kZCodeMinSecretLen;

export 'src/style.dart';

// Room for the largest tier, rounded modules and a large center image together.
const int _svgCapacity = 8 * 1024 * 1024;

/// Thrown when a code could not be generated. [status] says why (for example weak secret or payload too big).
class ZCodeGenerateException implements Exception {
  const ZCodeGenerateException(this.status);
  final ZCodeStatus status;

  String get message => switch (status) {
    ZCodeStatus.errWeakSecret => 'The app secret must be at least $kZCodeMinSecretLen bytes.',
    ZCodeStatus.errPayloadTooBig => 'The data is larger than $kZCodeMaxDataLen bytes.',
    ZCodeStatus.errInvalidArgs =>
      'Invalid arguments (empty data, a PIN over 64 bytes, or a key id outside 0-255).',
    ZCodeStatus.errBadStyle => 'The style is invalid: a value is out of range, or the center image is not a valid PNG, JPEG, WebP or SVG.',
    ZCodeStatus.errLowContrast =>
      'A color in the style is too light to scan. Use darker ink colors, or a lighter background.',
    _ => 'Could not generate a zCode: ${status.name}.',
  };

  @override
  String toString() => 'ZCodeGenerateException: $message';
}

/// Where the detector found a zCode, in **pixels of the image you passed in**. Viewed at an angle the outline is an
/// ellipse: [centerX]/[centerY], semi-axes [axisA] >= [axisB], and [angle] (radians, major axis from +x, y down).
/// [radius] is sqrt(axisA * axisB) for callers who just want a circle. Reported only when something with a zCode's
/// structure was found - not merely a dark region - so a tracker doesn't wander onto scenery.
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

/// The decrypted contents. Present ONLY for a valid result: an expired code, one awaiting its PIN, or one that failed
/// authentication yields no payload at all.
class ZCodePayload {
  const ZCodePayload({
    required this.type,
    required this.data,
    required this.expiry,
    required this.hasPin,
    required this.keyId,
    required this.layout,
  });

  final ZCodeType type;

  /// The raw payload bytes.
  final Uint8List data;

  /// Unix seconds; 0 for permanent codes.
  final int expiry;
  final bool hasPin;
  final int keyId;

  /// Capacity tier the code used (0-5).
  final int layout;

  /// The payload as text (UTF-8).
  String get userId => utf8.decode(data, allowMalformed: true);

  DateTime? get expiresAt => type == ZCodeType.temporary
      ? DateTime.fromMillisecondsSinceEpoch(expiry * 1000, isUtc: true)
      : null;

  @override
  String toString() =>
      'ZCodePayload(type: $type, ${data.length} bytes, hasPin: $hasPin, keyId: $keyId, tier: $layout)';
}

/// The part of a code that is not secret, returned even when the result is not OK - so a UI can say "expired on ..." or
/// "needs a PIN". Nothing here lets anyone read the payload.
class ZCodeHeader {
  const ZCodeHeader({
    required this.type,
    required this.expiry,
    required this.hasPin,
    required this.keyId,
    required this.layout,
  });
  final ZCodeType type;
  final int expiry;
  final bool hasPin;
  final int keyId;
  final int layout;

  DateTime? get expiresAt => type == ZCodeType.temporary
      ? DateTime.fromMillisecondsSinceEpoch(expiry * 1000, isUtc: true)
      : null;
}

/// Result of verifying an image.
class ZCodeVerifyResult {
  const ZCodeVerifyResult(this.status, this.payload, {this.geometry, this.header});

  final ZCodeStatus status;

  /// Non-null only when [status] is [ZCodeStatus.ok].
  final ZCodePayload? payload;

  /// Non-null whenever a code with zCode structure was located, even if it could not be decoded.
  final ZCodeGeometry? geometry;

  /// The non-secret header, for non-OK results where a code was read (expired, needs a PIN, wrong PIN, ...).
  final ZCodeHeader? header;

  bool get isValid => status == ZCodeStatus.ok;
  bool get needsPin => status == ZCodeStatus.needsPin;

  @override
  String toString() => 'ZCodeVerifyResult(status: $status, payload: $payload, geometry: $geometry)';
}

class ZCode {
  ZCode._();

  /// Largest payload, in bytes.
  static int get maxDataLength => kZCodeMaxDataLen;

  /// The most data each capacity tier holds, smallest first. The generator picks the smallest tier that fits; larger
  /// tiers need the code to appear bigger in the camera frame to scan reliably - see the zcode-core README.
  static List<int> get tierCapacities => ZCodeCore.instance.layoutMaxData;

  /// Generates a permanent code as SVG. Provide [userId] (text) or [data] (raw bytes). A [pin] makes the code
  /// undecryptable without it. [keyId] (0-255) is recorded so an issuer can rotate secrets.
  ///
  /// [appSecret] must be at least 16 bytes. The result is deterministic: identical inputs give an identical code.
  static String generatePermanent({
    String? userId,
    Uint8List? data,
    String? pin,
    int keyId = 0,
    ZCodeStyle? style,
    required Uint8List appSecret,
  }) => _generate(
    temporary: false,
    expiry: 0,
    bytes: _resolve(userId, data),
    pin: pin,
    keyId: keyId,
    secret: appSecret,
    style: style,
  );

  /// Generates a code that expires at [expiry]. Expired codes are rejected before decryption and yield no data.
  /// [tempPin] is the older name for [pin] and still works.
  static String generateTemporary({
    String? userId,
    Uint8List? data,
    required DateTime expiry,
    String? pin,
    String? tempPin,
    int keyId = 0,
    ZCodeStyle? style,
    required Uint8List appSecret,
  }) {
    final seconds = expiry.toUtc().millisecondsSinceEpoch ~/ 1000;
    if (seconds < 0 || seconds > 0xFFFFFFFF) {
      throw ArgumentError.value(expiry, 'expiry', 'must be between 1970 and 2106');
    }
    return _generate(
      temporary: true,
      expiry: seconds,
      bytes: _resolve(userId, data),
      pin: pin ?? tempPin,
      keyId: keyId,
      secret: appSecret,
      style: style,
    );
  }

  static Uint8List _resolve(String? userId, Uint8List? data) {
    if ((userId == null) == (data == null)) {
      throw ArgumentError('Provide exactly one of userId or data.');
    }
    final bytes = data ?? Uint8List.fromList(utf8.encode(userId!));
    if (bytes.isEmpty) throw ArgumentError('The data must not be empty.');
    return bytes;
  }

  static String _generate({
    required bool temporary,
    required int expiry,
    required Uint8List bytes,
    required String? pin,
    required int keyId,
    required Uint8List secret,
    ZCodeStyle? style,
  }) {
    // Validate the style first: a bad value should fail here, with Dart's own message, not deep in native code.
    final styleJson = style?.toJson();
    final core = ZCodeCore.instance;
    final dataPtr = calloc<Uint8>(bytes.length);
    final secretPtr = calloc<Uint8>(secret.isEmpty ? 1 : secret.length);
    final outPtr = calloc<Uint8>(_svgCapacity);
    final lenPtr = calloc<Size>();
    final hasPin = pin != null && pin.isNotEmpty;
    final pinPtr = hasPin ? pin.toNativeUtf8() : nullptr.cast<Utf8>();
    final stylePtr = styleJson == null ? nullptr.cast<Utf8>() : styleJson.toNativeUtf8();
    try {
      dataPtr.asTypedList(bytes.length).setAll(0, bytes);
      secretPtr.asTypedList(secret.length).setAll(0, secret);
      lenPtr.value = _svgCapacity;
      final raw = temporary
          ? core.generateTemporaryStyled(
              dataPtr,
              bytes.length,
              expiry,
              pinPtr,
              keyId,
              secretPtr,
              secret.length,
              stylePtr,
              outPtr,
              lenPtr,
            )
          : core.generatePermanentStyled(
              dataPtr,
              bytes.length,
              pinPtr,
              keyId,
              secretPtr,
              secret.length,
              stylePtr,
              outPtr,
              lenPtr,
            );
      final status = ZCodeStatus.fromValue(raw);
      if (status != ZCodeStatus.ok) throw ZCodeGenerateException(status);
      return utf8.decode(outPtr.asTypedList(lenPtr.value));
    } finally {
      calloc.free(dataPtr);
      calloc.free(secretPtr);
      calloc.free(outPtr);
      calloc.free(lenPtr);
      if (hasPin) calloc.free(pinPtr);
      if (styleJson != null) calloc.free(stylePtr);
    }
  }

  /// Finds and decodes a zCode in an 8-bit grayscale image ([grayscalePixels] is `width * height` bytes, row-major).
  /// Handles viewing angle, rotation, and clutter; the code should span at least a quarter of the frame width.
  ///
  /// Order of checks: an expired code is rejected **before decryption**, and a PIN-protected code is not decrypted
  /// until [enteredPin] is supplied. For a PIN prompt, keep the frame that returned [ZCodeVerifyResult.needsPin] and
  /// verify that same frame again with the PIN - the person has usually lowered the phone by then.
  ///
  /// Synchronous (about 20-30 ms for a phone-sized frame on a desktop CPU, more on a phone). Prefer
  /// [verifyImageAsync] when scanning live.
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
        'grayscalePixels.length (${grayscalePixels.length}) must equal width * height (${width * height})',
      );
    }
    final core = ZCodeCore.instance;
    // int.clamp is typed `num`, but the native call needs an int.
    final now = ((currentTime ?? DateTime.now()).toUtc().millisecondsSinceEpoch ~/ 1000)
        .clamp(0, 0xFFFFFFFF)
        .toInt();

    final pixelsPtr = calloc<Uint8>(grayscalePixels.length);
    final secretPtr = calloc<Uint8>(appSecret.isEmpty ? 1 : appSecret.length);
    final payloadPtr = calloc<ZCodePayloadNative>();
    final geometryPtr = calloc<ZCodeGeometryNative>();
    final hasPin = enteredPin != null && enteredPin.isNotEmpty;
    final pinPtr = hasPin ? enteredPin.toNativeUtf8() : nullptr.cast<Utf8>();
    try {
      pixelsPtr.asTypedList(grayscalePixels.length).setAll(0, grayscalePixels);
      secretPtr.asTypedList(appSecret.length).setAll(0, appSecret);
      final status = ZCodeStatus.fromValue(
        core.verifyImage(
          pixelsPtr,
          width,
          height,
          secretPtr,
          appSecret.length,
          now,
          pinPtr,
          payloadPtr,
          geometryPtr,
        ),
      );

      final g = geometryPtr.ref;
      final geometry = g.found == 0
          ? null
          : ZCodeGeometry(
              centerX: g.centerX,
              centerY: g.centerY,
              radius: g.radius,
              axisA: g.axisA,
              axisB: g.axisB,
              angle: g.angle,
            );

      final p = payloadPtr.ref;
      final type = ZCodeType.fromValue(p.type);
      if (status == ZCodeStatus.ok) {
        final bytes = Uint8List(p.dataLen);
        for (var i = 0; i < p.dataLen; i++) {
          bytes[i] = p.data[i];
        }
        return ZCodeVerifyResult(
          status,
          ZCodePayload(
            type: type,
            data: bytes,
            expiry: p.expiry,
            hasPin: p.hasPin == 1,
            keyId: p.keyId,
            layout: p.layout,
          ),
          geometry: geometry,
        );
      }
      final hasHeader = p.layout != 0 || p.expiry != 0 || p.hasPin != 0;
      return ZCodeVerifyResult(
        status,
        null,
        geometry: geometry,
        header: hasHeader
            ? ZCodeHeader(
                type: type,
                expiry: p.expiry,
                hasPin: p.hasPin == 1,
                keyId: p.keyId,
                layout: p.layout,
              )
            : null,
      );
    } finally {
      calloc.free(pixelsPtr);
      calloc.free(secretPtr);
      calloc.free(payloadPtr);
      calloc.free(geometryPtr);
      if (hasPin) calloc.free(pinPtr);
    }
  }

  /// Same as [verifyImage], on a background isolate so a live preview doesn't stutter. Each call spawns a short-lived
  /// isolate (a few ms of overhead): simple, and not profiled on a device.
  static Future<ZCodeVerifyResult> verifyImageAsync({
    required Uint8List grayscalePixels,
    required int width,
    required int height,
    required Uint8List appSecret,
    DateTime? currentTime,
    String? enteredPin,
  }) {
    return Isolate.run(
      () => verifyImage(
        grayscalePixels: grayscalePixels,
        width: width,
        height: height,
        appSecret: appSecret,
        currentTime: currentTime,
        enteredPin: enteredPin,
      ),
    );
  }
}
