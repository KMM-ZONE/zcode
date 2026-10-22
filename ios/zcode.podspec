# Standard Flutter FFI plugin pattern: compiles the C sources directly
# into the app via CocoaPods (no separate .dylib — Dart loads symbols via
# DynamicLibrary.process() since they end up linked straight into the
# app binary). NOT run/verified in the sandbox this project was built in
# (no Xcode/CocoaPods there) — please build this for real before relying
# on it.

# Points at zcode/Sources/zcode — the SAME source Package.swift (SPM) uses,
# not a separate copy — so there is exactly one location per platform to
# keep in sync (via ../sync_core.sh), whichever build system an app uses.
# Flutter plugins are expected to support both CocoaPods and SPM for now,
# so this stays rather than being superseded by adding SPM.

Pod::Spec.new do |s|
  s.name             = 'zcode'
  s.version          = '1.0.0'
  s.summary          = 'zCode core engine (C) — iOS static library.'
  s.description      = 'Native C engine for zCode generation/verification. See the zcode-core package for the engine itself and its test results.'
  s.homepage         = 'https://example.com/zcode'
  s.license          = { :type => 'MIT' } # placeholder — set to whatever this project actually ships under
  s.author           = { 'zcode' => 'zcode@example.com' }

  s.source           = { :path => '.' }
  s.source_files     = 'zcode/Sources/zcode/**/*.{c,h}'
  s.public_header_files = 'zcode/Sources/zcode/include/zcode/zcode.h'

  s.dependency 'Flutter'
  s.platform = :ios, '12.0'

  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES',
    'HEADER_SEARCH_PATHS' => '$(PODS_TARGET_SRCROOT)/zcode/Sources/zcode $(PODS_TARGET_SRCROOT)/zcode/Sources/zcode/include/zcode',
  }
  s.swift_version = '5.0'
end
