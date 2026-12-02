import 'dart:convert';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:zcode/zcode.dart';

// These tests exercise argument handling and the result types. They stop before the native library is
// loaded, so they run anywhere `flutter test` does.
void main() {
  final secret = Uint8List.fromList(List<int>.filled(32, 7));

  group('generating', () {
    test('needs exactly one of userId or data', () {
      expect(() => ZCode.generatePermanent(appSecret: secret), throwsArgumentError);
      expect(
        () => ZCode.generatePermanent(userId: 'a', data: Uint8List(1), appSecret: secret),
        throwsArgumentError,
      );
    });

    test('rejects empty data', () {
      expect(() => ZCode.generatePermanent(userId: '', appSecret: secret), throwsArgumentError);
    });

    test('rejects an expiry outside 1970-2106', () {
      expect(
        () => ZCode.generateTemporary(userId: 'a', expiry: DateTime.utc(2200), appSecret: secret),
        throwsArgumentError,
      );
      expect(
        () => ZCode.generateTemporary(userId: 'a', expiry: DateTime.utc(1960), appSecret: secret),
        throwsArgumentError,
      );
    });
  });

  group('verifying', () {
    test('checks that the buffer matches width x height', () {
      expect(
        () => ZCode.verifyImage(
          grayscalePixels: Uint8List(10),
          width: 4,
          height: 4,
          appSecret: secret,
        ),
        throwsArgumentError,
      );
    });
  });

  group('ZCodeGenerateException', () {
    test('explains a weak secret', () {
      expect(const ZCodeGenerateException(ZCodeStatus.errWeakSecret).message, contains('16'));
    });

    test('explains an oversized payload', () {
      expect(
        const ZCodeGenerateException(ZCodeStatus.errPayloadTooBig).message,
        contains('3400'),
      );
    });
  });

  group('results', () {
    test('the payload decodes its bytes as text', () {
      final payload = ZCodePayload(
        type: ZCodeType.permanent,
        data: Uint8List.fromList(utf8.encode('héllo')),
        expiry: 0,
        hasPin: false,
        keyId: 0,
        layout: 0,
      );
      expect(payload.userId, 'héllo');
      expect(payload.expiresAt, isNull);
    });

    test('a temporary payload reports when it expires', () {
      final payload = ZCodePayload(
        type: ZCodeType.temporary,
        data: Uint8List(1),
        expiry: 1700000000,
        hasPin: true,
        keyId: 3,
        layout: 1,
      );
      expect(payload.expiresAt, DateTime.utc(2023, 11, 14, 22, 13, 20));
    });

    test('status helpers', () {
      expect(const ZCodeVerifyResult(ZCodeStatus.ok, null).isValid, isTrue);
      expect(const ZCodeVerifyResult(ZCodeStatus.needsPin, null).needsPin, isTrue);
      expect(const ZCodeVerifyResult(ZCodeStatus.errExpired, null).isValid, isFalse);
    });
  });
}
