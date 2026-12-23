#!/usr/bin/env bash
# Every check of the repository in one command (the same list CI runs, .github/workflows/ci.yml).
#
#   bash tools/release_check.sh                 run every step; exit code 0 only when all passed
#   bash tools/release_check.sh --skip-build    leave out the PlatformIO builds and the two checks that need
#                                               them (quick run while editing; NOT a release check)
#   bash tools/release_check.sh --binaries DIR  also scan the images in DIR for private data
#                                               (release.yml passes its dist/ directory)
#
# Steps (run from the repository root; every step runs even after a failure, a summary is printed at the end):
#   firmware/  host tests (tools/run_host_tests.sh; compiler from CXX, default zig through uvx)
#              can_diff self test on the synthetic capture
#              build of the nine environments (six for prototype v1, three for board v2), check_no_can_tx.sh, check_tx_profile_lock.sh
#              check_layering.py, check_i18n.py (all six panel languages)
#   root       set_project_name.py --check, scan_private.py, recordings of the reference car untracked, check_excluded.py, strip_exif.py --check,
#              check_provenance.py, check_doc_links.py, check_translations.py, make_screenshots.py --list,
#              screenshot files against docs/assets/screenshots/manifest.json (size, sha256),
#              make_logo_animation.py --check, mkdocs build --strict (into a temporary directory),
#              actionlint on .github/workflows/,
#              test_release_sign.py, test_check_tools.py, docs_smoke.sh --skip-build (Quick start commands)
#   optional   SCREENSHOTS=1: every panel picture made again into a temporary directory (needs uv and
#              Edge or Chrome); a failure is reported but does not fail the check. The new pictures are
#              not compared with the committed ones: counters and times in them differ from run to run.
#
# Variables: PIO (default "uvx platformio"), PYTHON (default "python"), CXX (host tests),
#            MKDOCS (default: mkdocs-material with mkdocs-static-i18n through uvx),
#            ACTIONLINT (default: actionlint-py through uvx, with shellcheck for the run: scripts).
# Uploads nothing and opens no serial port. Needs network the first time (uvx packages, PlatformIO platform).
# Exit code: 0 = all steps passed, 1 = at least one step failed, 2 = wrong usage.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2

PIO=${PIO:-uvx platformio}
PYTHON=${PYTHON:-python}
MKDOCS=${MKDOCS:-uvx --from mkdocs-material==9.8.1 --with mkdocs-static-i18n==1.3.1 mkdocs}
ACTIONLINT=${ACTIONLINT:-uvx --from actionlint-py==1.7.12.25 --with shellcheck-py==0.11.0.1 actionlint}
ENVS="listen decoder listen_wifi decoder_wifi decoder_tx_wifi listen_generic_wifi listen_wifi_v2 decoder_wifi_v2 decoder_tx_wifi_v2"
LANGS="en,pl,de,es,ru,uk"
export PIO

SKIP_BUILD=0
BIN_DIR=""
while [ $# -gt 0 ]; do
    case "$1" in
        --skip-build) SKIP_BUILD=1 ;;
        --binaries)
            [ $# -ge 2 ] || { echo "--binaries needs a directory" >&2; exit 2; }
            BIN_DIR=$2
            shift
            ;;
        *) echo "unknown parameter: $1" >&2; exit 2 ;;
    esac
    shift
done

TMP=$(mktemp -d 2> /dev/null || echo "${TMPDIR:-/tmp}/release_check_$$")
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT

PASSED=""
FAILED=""
SKIPPED=""
# step NAME DIRECTORY COMMAND...: runs the command in DIRECTORY (relative to the root), output to the console
step() {
    local name=$1 dir=$2
    shift 2
    echo
    echo "=== $name"
    if (cd "$ROOT/$dir" && "$@" < /dev/null); then
        PASSED="$PASSED $name"
    else
        echo "FAIL   step $name"
        FAILED="$FAILED $name"
    fi
}
skip() {
    echo
    echo "=== $1: SKIPPED (--skip-build)"
    SKIPPED="$SKIPPED $1"
}

# Wrappers for commands that consist of several words in a variable.
# shellcheck disable=SC2086,SC2329  # called through step()
pio_build() { local args=""; for e in $ENVS; do args="$args -e $e"; done; $PIO run $args; }
# shellcheck disable=SC2086,SC2329  # called through step()
mkdocs_build() { $MKDOCS build --strict --site-dir "$TMP/site"; }
# shellcheck disable=SC2086,SC2329  # called through step()
actionlint_run() { $ACTIONLINT .github/workflows/*.yml; }
# The recordings of the reference car (names in .gitignore) must never be committed again.
# shellcheck disable=SC2329  # called through step()
captures_untracked() {
    local t
    # Any tracked file there except the README, whatever its name or date; a failing git is a failure too.
    t=$(git ls-files firmware/test_data/captures) || { echo "git ls-files failed"; return 1; }
    t=$(printf '%s\n' "$t" | tr -d '\r' | grep -v -x -e 'firmware/test_data/captures/README.md' -e '')
    if [ -n "$t" ]; then echo "tracked files in firmware/test_data/captures (only README.md may be there): $t"; return 1; fi
    echo "no recording of the reference car tracked by git"
}
# Every file of the screenshot manifest exists with the recorded size and sha256, and no PNG is left out.
# shellcheck disable=SC2329  # called through step()
screenshots_manifest() {
    "$PYTHON" -I -c '
import hashlib, json, os, sys
d = "docs/assets/screenshots"
m = json.load(open(os.path.join(d, "manifest.json"), encoding="utf-8"))
bad, listed = [], set()
for e in m["files"]:
    p = os.path.join(d, e["file"]); listed.add(e["file"])
    if not os.path.isfile(p):
        bad.append("missing " + e["file"]); continue
    b = open(p, "rb").read()
    if len(b) != e["bytes"] or hashlib.sha256(b).hexdigest() != e["sha256"]:
        bad.append("changed without the manifest " + e["file"])
for r, _, fs in os.walk(d):
    for f in fs:
        rel = os.path.relpath(os.path.join(r, f), d).replace(os.sep, "/")
        if f.endswith(".png") and rel not in listed:
            bad.append("not in the manifest " + rel)
print("; ".join(bad) or "screenshots: %d files match manifest.json" % len(listed))
sys.exit(1 if bad else 0)'
}

# --- firmware/ ---
# The car recordings are only on the maintainer's computer (not in the repository): there the full run is
# required (REQUIRE_CAPTURES=1); on CI (variable CI set) the runs on recordings are skipped.
if [ -n "${CI:-}" ]; then
    step host_tests firmware env REQUIRE_NODE=1 bash tools/run_host_tests.sh
else
    step host_tests firmware env REQUIRE_CAPTURES="${REQUIRE_CAPTURES:-1}" REQUIRE_NODE=1 bash tools/run_host_tests.sh
fi
step can_diff_selftest firmware "$PYTHON" -I tools/can_diff.py test_data/synthetic/marker_demo.log --selftest
if [ $SKIP_BUILD -eq 0 ]; then
    step build_envs firmware pio_build
    step check_no_can_tx firmware bash tools/check_no_can_tx.sh
    step check_tx_profile_lock firmware bash tools/check_tx_profile_lock.sh
else
    skip build_envs
    skip check_no_can_tx
    skip check_tx_profile_lock
fi
step check_layering firmware "$PYTHON" -I tools/check_layering.py
step check_i18n firmware "$PYTHON" -I tools/check_i18n.py --langs "$LANGS"

# --- repository root ---
step project_identity . "$PYTHON" -I tools/set_project_name.py --check
step scan_private . "$PYTHON" -I tools/scan_private.py .
step captures_untracked . captures_untracked
if [ -n "$BIN_DIR" ]; then
    step scan_private_binaries . "$PYTHON" -I tools/scan_private.py "$BIN_DIR"
fi
step check_excluded . "$PYTHON" -I tools/check_excluded.py .
step strip_exif . "$PYTHON" -I tools/strip_exif.py --check .
step check_provenance . "$PYTHON" -I tools/check_provenance.py --root .
step release_sign_test . "$PYTHON" -I tools/test_release_sign.py
step check_tools_test . "$PYTHON" -I tools/test_check_tools.py
# The commands of the Quick start pages in a clean copy of firmware/ (without the build, done above).
step docs_smoke . bash tools/docs_smoke.sh --skip-build
step check_doc_links . "$PYTHON" -I tools/check_doc_links.py
step check_translations . "$PYTHON" -I tools/check_translations.py
step screenshots_list . "$PYTHON" -I -B tools/make_screenshots.py --list
step screenshots_manifest . screenshots_manifest
step logo_animation . "$PYTHON" -I tools/make_logo_animation.py --check
# Optional, non-blocking: SCREENSHOTS=1 bash tools/release_check.sh makes every panel picture into a
# temporary directory (needs uv and Edge or Chrome); a failure is reported but does not fail the check.
if [ "${SCREENSHOTS:-0}" = 1 ]; then
    echo
    echo "=== screenshots (optional)"
    if uvx --with playwright==1.65.2 --with pillow==13.0.0 python -I tools/make_screenshots.py \
            --out "$TMP/screenshots" --keep-going > "$TMP/screenshots.log" 2>&1; then
        echo "screenshots: ok (made into a temporary directory, removed at the end)"
    else
        echo "screenshots: WARNING, see the end of the log:"; tail -n 5 "$TMP/screenshots.log"
    fi
fi
step mkdocs_strict . mkdocs_build
step actionlint . actionlint_run

echo
echo "=== summary"
echo "passed: ${PASSED:- none}"
[ -n "$SKIPPED" ] && echo "skipped:$SKIPPED (not a full release check)"
if [ -n "$FAILED" ]; then
    echo "FAILED:$FAILED"
    exit 1
fi
echo "All steps passed."
exit 0
