import 'dart:convert';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:zcode/zcode.dart';

// The style API builds the JSON the engine reads. These tests need no native library.
Map<String, Object?> decode(ZCodeStyle style) => jsonDecode(style.toJson()) as Map<String, Object?>;

void main() {
  group('fills', () {
    test('an empty style is an empty object (the standard code)', () {
      expect(const ZCodeStyle().toJson(), '{}');
    });

    test('a solid color', () {
      expect(decode(const ZCodeStyle(fill: ZCodeSolidFill(0x1a237e)))['fill'], '#1a237e');
    });

    test('the alpha byte is ignored', () {
      expect(decode(const ZCodeStyle(fill: ZCodeSolidFill(0xFF1A237E)))['fill'], '#1a237e');
    });

    test('small values are zero-padded', () {
      expect(decode(const ZCodeStyle(fill: ZCodeSolidFill(0x0000ff)))['fill'], '#0000ff');
    });

    test('a linear gradient', () {
      const style = ZCodeStyle(fill: ZCodeLinearGradient(colors: [0x1a237e, 0x7b1fa2], angle: 45));
      expect(decode(style)['fill'], {
        'type': 'linear',
        'angle': 45.0,
        'stops': ['#1a237e', '#7b1fa2'],
      });
    });

    test('gradient positions travel with their colors', () {
      const style = ZCodeStyle(
        fill: ZCodeLinearGradient(colors: [0x000000, 0xb71c1c], positions: [0, 0.7]),
      );
      final fill = decode(style)['fill']! as Map<String, Object?>;
      expect(fill['stops'], [
        {'color': '#000000', 'at': 0.0},
        {'color': '#b71c1c', 'at': 0.7},
      ]);
    });

    test('a radial gradient, with its center and reach', () {
      const style = ZCodeStyle(
        fill: ZCodeRadialGradient(
          colors: [0x000000, 0xb71c1c],
          centerX: 0.5,
          centerY: -0.25,
          radius: 0.8,
        ),
      );
      final fill = decode(style)['fill']! as Map<String, Object?>;
      expect(fill['type'], 'radial');
      expect(fill['center'], [0.5, -0.25]);
      expect(fill['radius'], 0.8);
    });
  });

  group('validation', () {
    test('a gradient needs two to eight colors', () {
      expect(
        () => const ZCodeStyle(fill: ZCodeLinearGradient(colors: [0x000000])).toJson(),
        throwsArgumentError,
      );
      expect(
        () =>
            const ZCodeStyle(fill: ZCodeLinearGradient(colors: [0, 1, 2, 3, 4, 5, 6, 7, 8]))
                .toJson(),
        throwsArgumentError,
      );
    });

    test('positions must match the colors and not go backwards', () {
      expect(
        () => const ZCodeStyle(
          fill: ZCodeLinearGradient(colors: [0, 1], positions: [0]),
        ).toJson(),
        throwsArgumentError,
      );
      expect(
        () => const ZCodeStyle(
          fill: ZCodeLinearGradient(colors: [0, 1], positions: [0.8, 0.2]),
        ).toJson(),
        throwsArgumentError,
      );
    });

    test('rounding and gap have limits', () {
      expect(() => const ZCodeStyle(rounding: 1.5).toJson(), throwsArgumentError);
      expect(() => const ZCodeStyle(rounding: -0.1).toJson(), throwsArgumentError);
      expect(() => const ZCodeStyle(gap: 0.5).toJson(), throwsArgumentError);
    });
  });

  group('shape and background', () {
    test('rounding and gap are written only when set', () {
      final json = decode(const ZCodeStyle(rounding: 0.5, gap: 0.1));
      expect(json['rounding'], 0.5);
      expect(json['gap'], 0.1);
      expect(
        decode(const ZCodeStyle(fill: ZCodeSolidFill(0x222222))).containsKey('rounding'),
        isFalse,
      );
    });

    test('a background color, or none', () {
      expect(decode(const ZCodeStyle(background: 0xfff8e1))['background'], '#fff8e1');
      expect(decode(const ZCodeStyle(transparentBackground: true))['background'], 'transparent');
    });
  });

  group('center image', () {
    final png = Uint8List.fromList([0x89, 0x50, 0x4e, 0x47]);

    test('is embedded as a base64 data URI', () {
      final style = ZCodeStyle(
        centerImage: ZCodeCenterImage(bytes: png, format: ZCodeImageFormat.png),
      );
      final image = decode(style)['centerImage']! as Map<String, Object?>;
      expect(image['href'], 'data:image/png;base64,${base64Encode(png)}');
      expect(image['radius'], 0.08);
    });

    test('knows every format', () {
      for (final format in ZCodeImageFormat.values) {
        final json = ZCodeStyle(
          centerImage: ZCodeCenterImage(bytes: png, format: format),
        ).toJson();
        expect(json, contains('data:${format.mimeType};base64,'));
      }
    });

    test('a plate color, or no plate', () {
      final withPlate = ZCodeStyle(
        centerImage: ZCodeCenterImage(bytes: png, format: ZCodeImageFormat.png, plate: 0xeeeeee),
      );
      expect((decode(withPlate)['centerImage']! as Map<String, Object?>)['plate'], '#eeeeee');
      final without = ZCodeStyle(
        centerImage: ZCodeCenterImage(bytes: png, format: ZCodeImageFormat.png, noPlate: true),
      );
      expect((decode(without)['centerImage']! as Map<String, Object?>)['plate'], 'none');
    });

    test('the radius is limited to the dark ring around it', () {
      expect(
        () => ZCodeStyle(
          centerImage: ZCodeCenterImage(bytes: png, format: ZCodeImageFormat.png, radius: 0.2),
        ).toJson(),
        throwsArgumentError,
      );
    });

    test('an oversized image is refused', () {
      final big = Uint8List(800000);
      expect(
        () => ZCodeStyle(
          centerImage: ZCodeCenterImage(bytes: big, format: ZCodeImageFormat.png),
        ).toJson(),
        throwsArgumentError,
      );
    });
  });

  test('style errors have readable messages', () {
    expect(const ZCodeGenerateException(ZCodeStatus.errLowContrast).message, contains('too light'));
    expect(const ZCodeGenerateException(ZCodeStatus.errBadStyle).message, contains('style'));
  });
}
