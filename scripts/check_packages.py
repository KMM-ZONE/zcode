#!/usr/bin/env python3
"""Checks each package in packages/ is ready to publish: structure and metadata always; the real Flutter tooling
(pub get, format, analyze, test, publish --dry-run) whenever a Flutter SDK is on PATH.

Until zcode_core is on pub.dev, point at a local checkout so `pub get` can resolve it:
    ZCODE_CORE_PATH=../zcode-core/packages/flutter scripts/test-packages.sh
"""
import os, re, shutil, subprocess, sys
import yaml
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FL = f"{ROOT}/packages/flutter"
def dry_run_only_complains_about_git(out):
    """`pub publish --dry-run` exits non-zero when the working tree has uncommitted changes. That is a statement about
    your checkout, not the package (the release workflow publishes from a clean checkout), so it must not fail the
    check - but ONLY when it is the single warning; any other warning or error is still a failure."""
    return bool(re.search(r"Package has 1 warning", out)) and "clean git state" in out

problems, notes = [], []
bad = lambda m: problems.append(m)
read = lambda p: open(p, encoding="utf-8").read()

# ---------------------------------------------------------------- flutter package: structure
ps = yaml.safe_load(read(f"{FL}/pubspec.yaml"))
env = ps.get("environment", {})
if env.get("sdk") != "^3.14.0": bad(f"pubspec: environment.sdk is {env.get('sdk')!r}, expected '^3.14.0'")
if env.get("flutter") != ">=1.17.0": bad(f"pubspec: environment.flutter is {env.get('flutter')!r}, expected '>=1.17.0'")
for f in ("name", "version", "description", "homepage"):
    if f not in ps: bad(f"pubspec: missing {f}")
if not 60 <= len(ps.get("description", "")) <= 180: bad(f"pubspec: description is {len(ps.get('description', ''))} chars; pub.dev wants 60-180")
if "publish_to" in ps: bad("pubspec: publish_to is set, so it cannot be published to pub.dev")
if "zcode_core" not in ps.get("dependencies", {}): bad("pubspec: depends on no zcode_core (the native engine)")
for dep in ("flutter_lints", "flutter_test"):
    if dep not in ps.get("dev_dependencies", {}): bad(f"pubspec: dev_dependencies lacks {dep}")
for f in ("README.md", "CHANGELOG.md", "LICENSE", "analysis_options.yaml", "assets/z-code.svg"):
    if not os.path.exists(f"{FL}/{f}"): bad(f"missing {f}")
tests = [f for f in os.listdir(f"{FL}/test")] if os.path.isdir(f"{FL}/test") else []
if not any(f.endswith("_test.dart") for f in tests): bad("test/ is missing or empty: `flutter test` fails without it")
native = [os.path.relpath(os.path.join(d, f), FL) for d, _, fs in os.walk(FL) for f in fs if f.endswith((".c", ".h", ".so", ".dll", ".dylib", ".a"))]
if native: bad(f"native code or binaries in the wrapper (they belong in zcode_core): {native[:3]}")
ex = f"{FL}/example"
if os.path.isdir(ex):
    if "material_ui" not in read(f"{ex}/pubspec.yaml"): bad("example/pubspec.yaml does not depend on material_ui")
    m = f"{ex}/lib/main.dart"
    if os.path.exists(m):
        src = read(m)
        if "package:material_ui/material_ui.dart" not in src: bad("example/lib/main.dart does not import package:material_ui/material_ui.dart")
        if "package:flutter/material.dart" in src: bad("example/lib/main.dart still imports package:flutter/material.dart")
try:
    import tree_sitter_dart
    from tree_sitter import Language, Parser
    parser = Parser(Language(tree_sitter_dart.language()))

    def broken(node):                       # any syntax-error node, anywhere in the tree
        return node.type == "ERROR" or node.is_missing or any(broken(c) for c in node.children)

    checked = 0
    for sub in ("lib", "test"):
        for d, _, fs in os.walk(f"{FL}/{sub}"):
            for f in fs:
                if f.endswith(".dart"):
                    checked += 1
                    if broken(parser.parse(open(os.path.join(d, f), "rb").read()).root_node): bad(f"{os.path.join(d, f)} does not parse")
    notes.append(f"parsed {checked} Dart files")
except ImportError:
    notes.append("SKIPPED the Dart syntax parse (tree-sitter-dart not installed); `flutter analyze` below covers it")
sz = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(FL) for f in fs)
notes.append(f"flutter package: {sz / 1024:.0f} KB on disk")

# ---------------------------------------------------------------- flutter package: the real tooling
if shutil.which("flutter"):
    override = os.environ.get("ZCODE_CORE_PATH")
    ov_file = f"{FL}/pubspec_overrides.yaml"
    if override:
        open(ov_file, "w").write(f"dependency_overrides:\n  zcode_core:\n    path: {override}\n")
    try:
        for label, cmd in (("pub get", ["flutter", "pub", "get"]),
                           ("format (page width from analysis_options.yaml)", ["dart", "format", "--output=none", "--set-exit-if-changed", "lib", "test"]),
                           ("analyze", ["flutter", "analyze", "lib", "test"]),
                           ("test", ["flutter", "test"]),
                           ("publish --dry-run", ["flutter", "pub", "publish", "--dry-run"])):
            r = subprocess.run(cmd, cwd=FL, capture_output=True, text=True)
            out = r.stdout + r.stderr
            if r.returncode and "--dry-run" in cmd and dry_run_only_complains_about_git(out):
                notes.append("flutter publish --dry-run: only the uncommitted-changes warning (expected until you commit; the pipeline publishes a clean checkout)")
            elif r.returncode: bad(f"flutter {label} failed:\n" + out[-900:])
            else: notes.append(f"flutter {label}: passed")
    finally:
        if override and os.path.exists(ov_file): os.remove(ov_file)
else:
    notes.append("SKIPPED pub get / format / analyze / test / publish --dry-run (no Flutter SDK on PATH); the pipeline runs them")


# ---------------------------------------------------------------- node package
import json
ND = f"{ROOT}/packages/node"
if os.path.isdir(ND):
    pj = json.load(open(f"{ND}/package.json"))
    if pj.get("name") != "@kmm-zone/zcode": bad(f"node: package name is {pj.get('name')!r}, expected '@kmm-zone/zcode'")
    if "@kmm-zone/zcode_core" not in pj.get("dependencies", {}): bad("node: does not depend on @kmm-zone/zcode_core (the engine)")
    if pj.get("publishConfig", {}).get("access") != "public": bad("node: publishConfig.access must be 'public'")
    if pj.get("engines", {}).get("node") is None: bad("node: no engines.node")
    for f in ("README.md", "CHANGELOG.md", "LICENSE", "assets/z-code.svg", "lib/index.js", "lib/index.mjs", "lib/index.d.ts"):
        if not os.path.exists(f"{ND}/{f}"): bad(f"node: missing {f}")
    if os.path.exists(f"{ND}/package-lock.json"):
        lk = json.load(open(f"{ND}/package-lock.json"))
        if lk.get("name") != pj["name"]: bad(f"node: package-lock.json is for {lk.get('name')!r}, not {pj['name']!r}")
    r = subprocess.run(["npm", "pack", "--dry-run", "--json"], cwd=ND, capture_output=True, text=True)
    if r.returncode: bad("node: npm pack failed: " + r.stderr[-300:])
    else:
        pack = json.loads(r.stdout)[0]; files = {f["path"] for f in pack["files"]}
        for must in ("lib/index.js", "lib/index.mjs", "lib/index.d.ts", "package.json", "README.md", "LICENSE"):
            if must not in files: bad(f"node: tarball is missing {must}")
        stray = [f for f in files if f.startswith(("test/", "scripts/", "node_modules/"))]
        if stray: bad(f"node: tarball contains files that shouldn't ship: {stray[:3]}")
        notes.append(f"node tarball: {len(files)} files, {pack['size'] / 1024:.0f} KB packed")
    # tests need the engine: from npm once it is published, or a local checkout (ZCODE_CORE_NODE_PATH=../zcode-core/packages/node)
    local = os.environ.get("ZCODE_CORE_NODE_PATH")
    if local:
        subprocess.run(["npm", "install", "--no-save", "--no-package-lock", local], cwd=ND, capture_output=True, text=True)
    if os.path.isdir(f"{ND}/node_modules/@kmm-zone/zcode_core"):
        r = subprocess.run(["npm", "test", "--silent"], cwd=ND, capture_output=True, text=True)
        if r.returncode: bad("node: tests failed:\n" + (r.stdout + r.stderr)[-700:])
        else: notes.append("node tests: " + (r.stdout.strip().splitlines() or ["passed"])[-1])
    else:
        notes.append("SKIPPED node tests (@kmm-zone/zcode_core is not installed; set ZCODE_CORE_NODE_PATH=../zcode-core/packages/node, or publish it first)")

for n in notes: print("  -", n)
if problems: print("\nPROBLEMS:"); [print("  *", p) for p in problems]
sys.exit(1 if problems else 0)
