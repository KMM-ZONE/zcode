// Minimal usage example for package:zcode.
//
// NOT run or built in the sandbox this was written in (no Flutter SDK
// available there) — please build and run this for real before trusting
// it, same caveat as the rest of this package. See ../README.md.
//
// Deliberately does not render the generated SVG (no flutter_svg
// dependency added, to keep this example's own dependency surface small
// and unverified-risk low) — it shows the raw SVG text instead. A real
// app would render it with flutter_svg, a WebView, or similar.

import 'dart:convert';
import 'dart:typed_data';

import 'package:material_ui/material_ui.dart';
import 'package:zcode/zcode.dart';

void main() => runApp(const ZCodeExampleApp());

class ZCodeExampleApp extends StatelessWidget {
  const ZCodeExampleApp({super.key});

  @override
  Widget build(BuildContext context) {
    return const MaterialApp(home: ZCodeExampleHome());
  }
}

class ZCodeExampleHome extends StatefulWidget {
  const ZCodeExampleHome({super.key});

  @override
  State<ZCodeExampleHome> createState() => _ZCodeExampleHomeState();
}

class _ZCodeExampleHomeState extends State<ZCodeExampleHome> {
  // In a real app, keep this out of source control (e.g. a build-time
  // secret / secure storage) — this is a placeholder for the demo only.
  final Uint8List _secret = Uint8List.fromList(utf8.encode('example-app-secret-change-me'));

  String? _svg;
  String? _error;

  void _generatePermanent() {
    try {
      final svg = ZCode.generatePermanent(userId: 'alice-123', appSecret: _secret);
      setState(() {
        _svg = svg;
        _error = null;
      });
    } catch (e) {
      setState(() {
        _error = '$e';
        _svg = null;
      });
    }
  }

  void _generateTemporary() {
    try {
      final svg = ZCode.generateTemporary(
        userId: 'bob-456',
        expiry: DateTime.now().add(const Duration(hours: 2)),
        tempPin: '4821',
        appSecret: _secret,
      );
      setState(() {
        _svg = svg;
        _error = null;
      });
    } catch (e) {
      setState(() {
        _error = '$e';
        _svg = null;
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('zcode example')),
      body: Padding(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceEvenly,
              children: [
                ElevatedButton(
                  onPressed: _generatePermanent,
                  child: const Text('Generate permanent'),
                ),
                ElevatedButton(
                  onPressed: _generateTemporary,
                  child: const Text('Generate temporary + PIN'),
                ),
              ],
            ),
            const SizedBox(height: 16),
            if (_error != null)
              Text('Error: $_error', style: const TextStyle(color: Colors.red)),
            if (_svg != null) ...[
              Text('${_svg!.length} bytes of SVG generated.'),
              const SizedBox(height: 8),
              const Text(
                'This example shows raw SVG text rather than rendering it — '
                'see ../README.md for why. Use flutter_svg or similar in a '
                'real app.',
                style: TextStyle(fontStyle: FontStyle.italic, fontSize: 12),
              ),
              Expanded(
                child: SingleChildScrollView(
                  child: SelectableText(_svg!, style: const TextStyle(fontFamily: 'monospace', fontSize: 10)),
                ),
              ),
            ],
          ],
        ),
      ),
    );
  }
}
