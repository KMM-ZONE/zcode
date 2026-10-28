#!/usr/bin/env bash
# Syncs zcode-core's source into this package's THREE vendored copies.
#
# There are three, not one, because Swift Package Manager requires source
# to physically live inside the package's own directory tree — it can't
# reference a sibling ../src the way CocoaPods could. So iOS/macOS each
# need their own copy (shared between their Package.swift and .podspec),
# separate from the one Android/Linux/Windows use via CMake:
#   src/                              (CMake: Android, Linux, Windows)
#   ios/zcode/Sources/zcode/           (SPM + CocoaPods: iOS)
#   macos/zcode/Sources/zcode/         (SPM + CocoaPods: macOS)
#
# A stopgap, not the recommended long-term setup — see README.md's
# "Architecture: where zcode-core comes from" for why a git submodule is
# better once zcode-core has its own git repo. Until then this makes the
# copy a deliberate, reviewable command with a diff shown first.
#
# Usage:
#   ./sync_core.sh /path/to/zcode-core          # shows a diff, asks before applying
#   ./sync_core.sh /path/to/zcode-core --apply  # applies without asking
#   ./sync_core.sh /path/to/zcode-core --check  # changes nothing; exits 1 if any
#                                               # vendored copy differs (for CI)
#
# With the core tracked as a git submodule (see README.md and
# tool/adopt_core_submodule.sh) the path is third_party/zcode-core.

set -euo pipefail

CORE_PATH="${1:-}"
APPLY="${2:-}"

if [ -z "$CORE_PATH" ] || [ ! -d "$CORE_PATH/src" ]; then
    echo "Usage: $0 /path/to/zcode-core [--apply|--check]"
    echo "  (expects a zcode-core checkout with a src/ directory in it)"
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
NESTED_DESTS=("$SCRIPT_DIR/ios/zcode/Sources/zcode" "$SCRIPT_DIR/macos/zcode/Sources/zcode")

ANY_CHANGES=0
DIFF_SUMMARY=""

# Compare .c/.h files in $1 against zcode-core/src, and the public header
# at $2/zcode.h against zcode-core/include/zcode.h.
check_dest() {
    local flat_dir="$1"
    local header_dir="$2"
    local out=""
    for f in "$CORE_PATH"/src/*; do
        [ -f "$f" ] || continue
        local base
        base=$(basename "$f")
        [ "$base" = "CMakeLists.txt" ] && continue
        if [ ! -f "$flat_dir/$base" ] || ! cmp -s "$f" "$flat_dir/$base"; then
            out="$out  differs or missing: $base"$'\n'
        fi
    done
    if [ ! -f "$header_dir/zcode.h" ] || ! cmp -s "$CORE_PATH/include/zcode.h" "$header_dir/zcode.h"; then
        out="$out  differs or missing: zcode.h (in $header_dir)"$'\n'
    fi
    if [ -n "$out" ]; then
        ANY_CHANGES=1
        DIFF_SUMMARY="$DIFF_SUMMARY--- $flat_dir ---"$'\n'"$out"
    fi
}

check_dest "$SCRIPT_DIR/src" "$SCRIPT_DIR/src/include"
for nested in "${NESTED_DESTS[@]}"; do
    check_dest "$nested" "$nested/include/zcode"
done

echo "Source: $CORE_PATH"
echo

if [ "$ANY_CHANGES" -eq 0 ]; then
    echo "Already in sync — nothing to do."
    exit 0
fi

echo "Changes found:"
echo "$DIFF_SUMMARY"

if [ "$APPLY" = "--check" ]; then
    echo "The vendored copies are OUT OF SYNC with $CORE_PATH."
    echo "Run: $0 $CORE_PATH --apply"
    exit 1
fi

if [ "$APPLY" != "--apply" ]; then
    read -p "Apply these changes to all three vendored copies? [y/N] " -n 1 -r
    echo
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        echo "Aborted — no files changed."
        exit 0
    fi
fi

apply_flat() {
    local dest="$1"
    for f in "$CORE_PATH"/src/*; do
        [ -f "$f" ] || continue
        [ "$(basename "$f")" = "CMakeLists.txt" ] && continue
        cp "$f" "$dest/"
    done
}

# root src/ (CMake: Android/Linux/Windows) — header nested at src/include/
mkdir -p "$SCRIPT_DIR/src/include"
apply_flat "$SCRIPT_DIR/src"
cp "$CORE_PATH/include/zcode.h" "$SCRIPT_DIR/src/include/zcode.h"

# ios/ and macos/ SPM copies — header nested at .../include/zcode/
for nested in "${NESTED_DESTS[@]}"; do
    mkdir -p "$nested/include/zcode"
    apply_flat "$nested"
    cp "$CORE_PATH/include/zcode.h" "$nested/include/zcode/zcode.h"
done

echo "Synced all three locations. Review with 'git diff' before committing,"
echo "and re-run this package's own build/tests (not just zcode-core's)"
echo "before trusting it."
