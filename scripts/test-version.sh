#!/usr/bin/env bash
# Sets, or verifies, the version of the zcode packages.
#
#   scripts/test-version.sh --v=2.1.0                     set it for EVERY package, then verify
#   scripts/test-version.sh --package=flutter --v=2.1.0   set it for one package
#   scripts/test-version.sh                               verify only (what CI runs)
#
# Each package keeps its own version, so they can move independently; passing no --package moves them together.
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
python3 - "$@" <<'PY'
import json, os, re, sys

SEMVER = re.compile(r"^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?(\+[0-9A-Za-z.-]+)?$")
# package -> (version sites: (file, regex with the version as group 2), changelog)
PACKAGES = {
    "flutter": ([("packages/flutter/pubspec.yaml", r"(?m)^(version:\s*)(\S+)()")], "packages/flutter/CHANGELOG.md"),
    "node":    ([("packages/node/package.json", r'(?m)^(\s*"version":\s*")([^"]+)(")')], "packages/node/CHANGELOG.md"),
    # add new packages here: "python": ([("packages/python/pyproject.toml", r'(?m)^(version\s*=\s*")([^"]+)(")')], "packages/python/CHANGELOG.md"),
}
read = lambda p: open(p, encoding="utf-8").read()
def write(p, s): open(p, "w", encoding="utf-8").write(s)

new, only = None, None
for a in sys.argv[1:]:
    if a.startswith("--v="): new = a[4:]
    elif a.startswith("--package="): only = a[10:]
    else: sys.exit(f"unknown argument {a!r}  (usage: scripts/test-version.sh [--package=NAME] [--v=X.Y.Z])")
if new is not None and not SEMVER.match(new): sys.exit(f"'{new}' is not a semantic version (expected e.g. 2.1.0)")
if only is not None and only not in PACKAGES: sys.exit(f"unknown package {only!r}; known: {', '.join(PACKAGES)}")
targets = [only] if only else list(PACKAGES)

if new is not None:
    staged = {}
    for pkg in targets:
        sites, _ = PACKAGES[pkg]
        for path, rx in sites:
            if not os.path.exists(path): sys.exit(f"{path} does not exist - nothing was changed")
            s2, n = re.subn(rx, lambda m: m.group(1) + new + m.group(3), read(path), count=1)
            if n != 1: sys.exit(f"could not find the version in {path}; the script's pattern needs updating - nothing was changed")
            staged[path] = s2
    LOCKS = {"node": "packages/node/package-lock.json"}
    for pkg in targets:
        lp = LOCKS.get(pkg)
        if lp and os.path.exists(lp):
            try:
                lock = json.loads(read(lp)); lock["version"] = new; lock["packages"][""]["version"] = new
            except (KeyError, TypeError, json.JSONDecodeError): sys.exit(f"{lp} has an unexpected structure - nothing was changed")
            staged[lp] = json.dumps(lock, indent=2) + "\n"
    for path, content in staged.items(): write(path, content)           # only now: everything was found and patched in memory
    for pkg in targets:
        cl = PACKAGES[pkg][1]; s = read(cl) if os.path.exists(cl) else ""
        if not re.search(rf"(?m)^##\s+{re.escape(new)}\b", s):
            head = re.match(r"(# [^\n]*\n+)", s)
            stub = f"## {new}\n\n- Describe this release here.\n\n"
            write(cl, (head.group(1) + stub + s[head.end():]) if head else stub + s)
    print(f"set version {new} for: {', '.join(targets)}\n")

problems = []
for pkg, (sites, cl) in PACKAGES.items():
    vers = {}
    for path, rx in sites:
        m = re.search(rx, read(path)) if os.path.exists(path) else None
        if m: vers[path] = m.group(2)
        else: problems.append(f"{path}: " + ("missing" if not os.path.exists(path) else "no version found"))
    if len(set(vers.values())) > 1: problems.append(f"{pkg}: files disagree: {vers}")
    v = next(iter(vers.values()), None)
    lp = {"node": "packages/node/package-lock.json"}.get(pkg)
    if v and lp and os.path.exists(lp):
        try:
            lk = json.loads(read(lp))
            if lk.get("version") != v or lk.get("packages", {}).get("", {}).get("version") != v: problems.append(f"{lp}: lockfile version does not match {v}")
        except (KeyError, TypeError, json.JSONDecodeError): problems.append(f"{lp}: invalid npm lockfile")
    if v:
        if not os.path.exists(cl) or not re.search(rf"(?m)^##\s+{re.escape(v)}\b", read(cl)): problems.append(f"{cl}: no '## {v}' entry")
        print(f"  {pkg:10} {v}")
if problems:
    print("VERSION CHECK FAILED"); [print("  " + p) for p in problems]; sys.exit(1)
print("versions are consistent")
PY
