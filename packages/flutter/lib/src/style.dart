import 'dart:convert';
import 'dart:typed_data';

/// How a zCode is drawn. Styling changes only the picture, never what the code holds: a styled code scans with the
/// same app secret, PIN and expiry rules as the standard black-and-white one.
///
/// Colors are `0xRRGGBB` integers (the alpha byte, as in Flutter's `Color.value`, is ignored).
///
/// A scanner sees grayscale, so every ink color must be clearly darker than the background. Lighter inks are
/// rejected with [ZCodeStatus.errLowContrast] instead of producing a code that won't scan.
class ZCodeStyle {
  const ZCodeStyle({
    this.fill,
    this.rounding = 0,
    this.gap = 0,
    this.background,
    this.transparentBackground = false,
    this.centerImage,
  });

  /// Ink color or gradient. Defaults to black.
  final ZCodeFill? fill;

  /// 0 to 1: how rounded each module's corners are. 1 gives round dots.
  final double rounding;

  /// 0 to 0.4: the space between modules, as a fraction of a module.
  final double gap;

  /// A light background color. Defaults to white.
  final int? background;

  /// Leave the background out, so the code can sit on whatever it is placed on.
  final bool transparentBackground;

  /// A logo or icon in the middle of the code.
  final ZCodeCenterImage? centerImage;

  /// The JSON description the engine reads. Throws [ArgumentError] for values out of range.
  String toJson() {
    if (rounding < 0 || rounding > 1) {
      throw ArgumentError.value(rounding, 'rounding', 'must be from 0 to 1');
    }
    if (gap < 0 || gap > 0.4) throw ArgumentError.value(gap, 'gap', 'must be from 0 to 0.4');
    final map = <String, Object?>{
      if (fill != null) 'fill': fill!.toJsonValue(),
      if (rounding != 0) 'rounding': rounding,
      if (gap != 0) 'gap': gap,
      if (transparentBackground)
        'background': 'transparent'
      else if (background != null)
        'background': _hex(background!),
      if (centerImage != null) 'centerImage': centerImage!.toJsonValue(),
    };
    return jsonEncode(map);
  }
}

String _hex(int color) => '#${(color & 0xFFFFFF).toRadixString(16).padLeft(6, '0')}';

/// What the ink is made of: a [ZCodeSolidFill], a [ZCodeLinearGradient] or a [ZCodeRadialGradient].
sealed class ZCodeFill {
  const ZCodeFill();

  /// The value the engine reads for this fill.
  Object toJsonValue();
}

/// One color.
final class ZCodeSolidFill extends ZCodeFill {
  const ZCodeSolidFill(this.color);
  final int color;

  @override
  Object toJsonValue() => _hex(color);
}

List<Object> _stops(List<int> colors, List<double>? positions) {
  if (colors.length < 2 || colors.length > 8) {
    throw ArgumentError.value(colors.length, 'colors', 'a gradient needs 2 to 8 colors');
  }
  if (positions != null) {
    if (positions.length != colors.length) {
      throw ArgumentError.value(positions.length, 'positions', 'must have one position per color');
    }
    for (var i = 0; i < positions.length; i++) {
      if (positions[i] < 0 || positions[i] > 1 || (i > 0 && positions[i] < positions[i - 1])) {
        throw ArgumentError.value(positions, 'positions', 'must be from 0 to 1 and not decrease');
      }
    }
  }
  return [
    for (var i = 0; i < colors.length; i++)
      positions == null ? _hex(colors[i]) : {'color': _hex(colors[i]), 'at': positions[i]},
  ];
}

/// A gradient along a line across the whole code. [angle] is in degrees: 0 runs left to right, 90 top to bottom.
final class ZCodeLinearGradient extends ZCodeFill {
  const ZCodeLinearGradient({required this.colors, this.positions, this.angle = 0});
  final List<int> colors;

  /// Where each color sits, 0 to 1. Omit to space them evenly.
  final List<double>? positions;
  final double angle;

  @override
  Object toJsonValue() => {'type': 'linear', 'angle': angle, 'stops': _stops(colors, positions)};
}

/// A gradient radiating from a point. [centerX] and [centerY] are in units of the code's radius (0, 0 is the middle);
/// [radius] is how far the gradient reaches, where 1 is the rim of the code.
final class ZCodeRadialGradient extends ZCodeFill {
  const ZCodeRadialGradient({
    required this.colors,
    this.positions,
    this.centerX = 0,
    this.centerY = 0,
    this.radius = 1,
  });
  final List<int> colors;
  final List<double>? positions;
  final double centerX;
  final double centerY;
  final double radius;

  @override
  Object toJsonValue() => {
    'type': 'radial',
    'stops': _stops(colors, positions),
    'center': [centerX, centerY],
    'radius': radius,
  };
}

/// The image formats a center image can be in.
enum ZCodeImageFormat {
  png('image/png'),
  jpeg('image/jpeg'),
  webp('image/webp'),
  svg('image/svg+xml');

  const ZCodeImageFormat(this.mimeType);
  final String mimeType;
}

/// A logo or icon drawn in the middle of the code, clipped to a circle.
///
/// It sits inside the code's dark center disc, so it is limited to a [radius] of 0.09 (the disc is 0.18): the dark
/// ring around it is what lets a scanner find the code.
class ZCodeCenterImage {
  const ZCodeCenterImage({
    required this.bytes,
    required this.format,
    this.radius = 0.08,
    this.plate,
    this.noPlate = false,
  });

  /// The encoded image (not decoded pixels). At most about 750 KB.
  final Uint8List bytes;
  final ZCodeImageFormat format;

  /// As a fraction of the code's radius, up to 0.09.
  final double radius;

  /// The color shown behind a transparent image. White by default.
  final int? plate;

  /// Show no plate: a transparent image then sits directly on the dark disc.
  final bool noPlate;

  /// The value the engine reads for this image.
  Object toJsonValue() {
    if (radius <= 0 || radius > 0.09) {
      throw ArgumentError.value(radius, 'radius', 'must be above 0 and at most 0.09');
    }
    final href = 'data:${format.mimeType};base64,${base64Encode(bytes)}';
    if (href.length > 1000000) {
      throw ArgumentError.value(
        bytes.length,
        'bytes',
        'the image is too large (about 750 KB at most)',
      );
    }
    return {
      'href': href,
      'radius': radius,
      if (noPlate) 'plate': 'none' else if (plate != null) 'plate': _hex(plate!),
    };
  }
}
