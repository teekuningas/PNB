#!/usr/bin/env bash
#
# dead_exports.sh — the exported surface of src/, measured by the linker.
#
# Run it with `make dead_exports` (and as the last step of `make check`).
#
# What it counts: functions defined in src/ that NO other translation unit
# references — in any of the builds we produce (the render build, the unit build,
# and the NO_RENDER build the four test tiers link). Two different defects share
# that one measurement, and the report says which is which:
#
#   no in-file caller  → dead code. Delete it.
#   file-local only    → the header exports an edge that does not exist. Make it
#                        static, and the include graph stops lying.
#
# Why this is a separate script from guardrails.sh. That sweep is the compiler
# front end alone (`gcc -fsyntax-only`, ~6 s, no objects) and it is deliberately the
# cheapest orientation there is. This question cannot be answered there: whether
# anything outside a file uses a symbol is a fact about the whole link, so the
# measurement needs real objects. `make` supplies them from the same object lists
# the five tiers link, so a stale obj/ can never be measured — but it does mean this
# row costs a build, which is why it rides with `make check` rather than with the
# six-second sweep.
#
# Why it exists at all: -Wmissing-prototypes already fails a function no header
# declares. This is the mirror defect — a header that declares a function nobody
# outside calls — and until this script nothing could see it. Both defects were
# found by hand before that, and late: `core/geometry.c` spent an unknown length of
# time four-fifths dead behind its own header, and three dead accessors survived the
# referee.c pilot audit. A signature that names a parameter it never reads
# over-claims its edges; a header that exports a function nothing imports
# over-claims its module's interface. Same principle, one level up.
#
# Usage: tools/dead_exports.sh <object files...>

set -u

cd "$(dirname "$0")/.." || exit 2

# The floor. Lower it in the same commit that improves the number — see guardrails.sh
# for why an improvement is also a failure.
#
# 3 -> 1 across the fielder-movement slice: move_controlled_player_to_location went with
# the AI's key puppeteering, and update_controlled_player_speed with the human's. The one
# that remains lives in a file a scheduled slice rewrites — catching_ai.c splits further
# along the law-5 seam at the controller-eviction slice — so making it static now is churn
# on code that is about to move, and it stays as the row's live example.
#
# 1 -> 0 at the controller-eviction slice: throw_ball_to_base became file-local. The split along the
# law-5 seam anticipated above was looked for and is not there — everything left in catching_ai.c is
# controller decision (the human steers the controlled fielder too); the engine behaviours were already
# the engine's.
FLOOR=0
TEST_ONLY_FLOOR=17

# `main` is referenced by the C runtime, not by any object we compile.
EXEMPT_SYMBOLS=" main "

if [ "$#" -eq 0 ]; then
    echo "dead_exports.sh: expected the object files as arguments (make passes them)" >&2
    exit 2
fi

prod_objs=()
for obj in "$@"; do
    case "$obj" in
        */tests/*) ;;
        *) prod_objs+=("$obj") ;;
    esac
done

# nm -A prefixes every line with its object file, so one pass over all objects can be
# parsed without tracking which file the reader is inside.
defined="$(nm -A --defined-only "$@" 2>/dev/null | awk -F: '{
    n = split($2, f, " ")
    if (n == 3 && f[2] == "T") print f[3] "\t" $1
}' | sort -u)"

referenced="$(nm -A --undefined-only "$@" 2>/dev/null | awk -F: '{
    n = split($2, f, " ")
    if (n == 2 && f[1] == "U") print f[2]
}' | sort -u)"

referenced_prod=""
if [ "${#prod_objs[@]}" -gt 0 ]; then
    referenced_prod="$(nm -A --undefined-only "${prod_objs[@]}" 2>/dev/null | awk -F: '{
        n = split($2, f, " ")
        if (n == 2 && f[1] == "U") print f[2]
    }' | sort -u)"
fi

# Map an object back to the source that produced it: obj/<build>/<path>.o, where
# <path> is relative to src/ for the game and to the repo root for the test tiers.
source_of() {
    local rel="${1#obj/*/}"
    rel="${rel%.o}.c"
    case "$rel" in
        tests/*) printf '%s\n' "$rel" ;;
        *) printf '%s\n' "src/$rel" ;;
    esac
}

report=""
count=0
test_only_report=""
test_only_count=0

while IFS=$'\t' read -r sym obj; do
    [ -n "$sym" ] || continue
    case "$EXEMPT_SYMBOLS" in *" $sym "*) continue ;; esac

    src="$(source_of "$obj")"
    # Only src/ is ours to hold to this standard; a helper local to a test tier is a
    # different question, and the tiers link their own runners.
    case "$src" in src/*) ;; *) continue ;; esac
    [ -f "$src" ] || continue

    # The amalgamated third-party headers (stb_image, miniaudio) define hundreds of
    # functions inside whatever .c includes them, and external/ is not ours to fix.
    # A symbol counts as ours only if the .c itself defines it at file scope.
    grep -qE "^[A-Za-z_].*[^A-Za-z0-9_]${sym}[[:space:]]*\(" "$src" || continue

    if printf '%s\n' "$referenced_prod" | grep -qx -- "$sym"; then
        continue
    fi
    if [ -f web/main_wasm.c ] && grep -qE "[^A-Za-z0-9_]${sym}[[:space:]]*\(" web/main_wasm.c; then
        continue
    fi

    in_file_hits="$(grep -cE "[^A-Za-z0-9_]?${sym}[[:space:]]*\(" "$src")"
    if printf '%s\n' "$referenced" | grep -qx -- "$sym"; then
        # Referenced only by tests: an in-file caller means it's a testable production seam;
        # no in-file caller means dead production code kept alive only by tests.
        if [ "$in_file_hits" -le 1 ]; then
            test_only_report="${test_only_report}$(printf '  %-42s %-38s %s' "$src" "$sym" "tests only, no prod caller")
"
            test_only_count=$((test_only_count + 1))
        fi
        continue
    fi

    # The definition line always matches, so a second match means an in-file caller —
    # which is the difference between "delete it" and "make it static".
    if [ "$in_file_hits" -gt 1 ]; then
        verdict="file-local only — make it static"
    else
        verdict="no in-file caller — delete it"
    fi

    report="${report}$(printf '  %-42s %-38s %s' "$src" "$sym" "$verdict")
"
    count=$((count + 1))
done <<< "$(printf '%s\n' "$defined" | awk -F'\t' '!seen[$1]++')"

echo
echo "  PNB exported surface — functions in src/ that nothing outside their own file uses"
echo
if [ -n "$report" ]; then
    printf '%s' "$report"
else
    echo "  none"
fi
echo
printf '  %-42s %6s   ' "exported but unused elsewhere" "$count"

status=0
if [ "$count" -gt "$FLOOR" ]; then
    echo "REGRESSED (floor $FLOOR)"
    echo
    echo "  A new export nothing imports. Either give it a caller, make it static, or delete it."
    status=1
elif [ "$count" -lt "$FLOOR" ]; then
    echo "IMPROVED — lower FLOOR to $count in this commit"
    status=1
else
    echo "ok"
fi

printf '  %-42s %6s   ' "test-only exports with no prod caller" "$test_only_count"
if [ "$test_only_count" -gt "$TEST_ONLY_FLOOR" ]; then
    echo "REGRESSED (floor $TEST_ONLY_FLOOR)"
    echo
    printf '%s' "$test_only_report"
    echo "  A new src/ function with no production caller — only tests call it."
    status=1
elif [ "$test_only_count" -lt "$TEST_ONLY_FLOOR" ]; then
    echo "IMPROVED — lower TEST_ONLY_FLOOR to $test_only_count in this commit"
    status=1
else
    echo "ok"
fi
echo
exit "$status"
