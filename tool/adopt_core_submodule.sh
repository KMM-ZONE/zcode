#!/usr/bin/env bash
# One-time: track zcode-core as a git submodule at third_party/zcode-core and
# materialise it into the committed vendored copies.
#
# Why both a submodule AND committed copies? The submodule is your source of
# truth (a pinned commit of the zcode-core repo, updatable with one command).
# But the vendored copies in src/, ios/zcode/Sources/zcode and
# macos/zcode/Sources/zcode must STAY COMMITTED: to my knowledge pub does not
# fetch submodules for `git:` dependencies, so an app depending on this
# package by git URL would otherwise receive an empty core. (If you only ever
# consume this package as a local `path:` dependency from a recursive
# checkout, the submodule alone would be enough — but the copies are what make
# it work everywhere.)
#
# Usage (from the package root, inside the zcode git repo):
#   tool/adopt_core_submodule.sh [<zcode-core-repo-url>]
#
# The default URL is your repo. A private repo needs git credentials for
# whoever runs this (and for CI).

set -euo pipefail
URL="${1:-https://github.com/KMM-ZONE/zcode-core}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

if [ ! -d .git ] && ! git rev-parse --git-dir >/dev/null 2>&1; then
    echo "Run this inside the zcode package's git repository (git init first)." >&2
    exit 1
fi

if [ -e third_party/zcode-core ]; then
    echo "third_party/zcode-core already exists — nothing to adopt. To update it:"
    echo "  git submodule update --remote third_party/zcode-core && ./sync_core.sh third_party/zcode-core --apply"
    exit 0
fi

git submodule add "$URL" third_party/zcode-core
./sync_core.sh third_party/zcode-core --apply

echo
echo "Done. Review with 'git status' / 'git diff', then commit:"
echo "  git add .gitmodules third_party/zcode-core src ios macos"
echo "  git commit -m 'Track zcode-core as a submodule; resync vendored copies'"
echo
echo "To pick up a new zcode-core commit later:"
echo "  git submodule update --remote third_party/zcode-core"
echo "  ./sync_core.sh third_party/zcode-core --apply"
echo "  python3 tool/verify_abi.py"
echo
echo "Suggested CI step (fails the build if the committed copies drift):"
echo "  git submodule update --init && ./sync_core.sh third_party/zcode-core --check"
