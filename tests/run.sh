#!/usr/bin/env bash
#
# Phase 0 replay suite.
#
# Replays every recorded golden headless and diffs BOTH digest channels (the sim
# digest, which must never change during a refactor, and the frame digest). Exits
# non-zero on the first divergence in any golden, printing the tick where it
# happened. Set BIN to point at a specific binary (the asan target does this).
#
set -u

BIN="${BIN:-./bin/chopper258}"
here="$(cd "$(dirname "$0")" && pwd)"
golden_dir="$here/golden"

if [ ! -x "$BIN" ]; then
    echo "run.sh: binary not found or not executable: $BIN" >&2
    exit 2
fi

shopt -s nullglob
recs=("$golden_dir"/*.rec)

if [ ${#recs[@]} -eq 0 ]; then
    echo "make test: no goldens recorded yet in tests/golden/."
    echo
    echo "  Record one by playing a mission:"
    echo "      $BIN --record tests/golden/<name>.rec"
    echo "  Play the mission to its end (fly home + confirm, or crash), then quit"
    echo "  with Q/Esc. A <name>.rec and <name>.digest are written on exit; both"
    echo "  are the golden. This suite then verifies them on every build."
    echo
    echo "Nothing to verify yet -- OK."
    exit 0
fi

fail=0
errf="$(mktemp)"
trap 'rm -f "$errf"' EXIT

for rec in "${recs[@]}"; do
    name="$(basename "$rec")"
    digest="${rec%.rec}.digest"

    if [ ! -f "$digest" ]; then
        echo "MISS $name -- no $(basename "$digest") beside it (re-record it)"
        fail=1
        continue
    fi

    if "$BIN" --headless --replay "$rec" >/dev/null 2>"$errf"; then
        echo "PASS $name  ($(grep -oE '[0-9]+ ticks' "$errf" | head -1))"
    else
        echo "FAIL $name"
        sed 's/^/    /' "$errf"
        fail=1
    fi
done

if [ "$fail" -eq 0 ]; then
    echo "All ${#recs[@]} golden(s) matched."
fi
exit "$fail"
