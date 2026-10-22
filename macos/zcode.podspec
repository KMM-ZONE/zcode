# Same pattern as ios/zcode.podspec — see its comments. NOT run/verified
# in the sandbox this project was built in.

# Points at zcode/Sources/zcode — the SAME source Package.swift (SPM) uses,
# not a separate copy — so there is exactly one location per platform to
# keep in sync (via ../sync_core.sh), whichever build system an app uses.
# Flutter plugins are expected to support both CocoaPods and SPM for now,
# so this stays rather than being superseded by adding SPM.

Pod::Spec.new do |s|
  s.name             = 'zcode'
  s.version          = '1.0.0'
  s.summary          = 'zCode core engine (C) — macOS static library.'
  s.description      = 'Native C engine for zCode generation/verification. See the zcode-core package for the engine itself and its test results.'
  s.homepage         = 'https://example.com/zcode'
  s.license          = { :type => 'MIT' } # placeholder
  s.author           = { 'zcode' => 'zcode@example.com' }

  s.source           = { :path => '.' }
  s.source_files     = 'zcode/Sources/zcode/**/*.{c,h}'
  s.public_header_files = 'zcode/Sources/zcode/include/zcode/zcode.h'

  s.dependency 'FlutterMacOS'
  s.platform = :osx, '10.14'

  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES',
    'HEADER_SEARCH_PATHS' => '$(PODS_TARGET_SRCROOT)/zcode/Sources/zcode $(PODS_TARGET_SRCROOT)/zcode/Sources/zcode/include/zcode',
  }
  s.swift_version = '5.0'
end
