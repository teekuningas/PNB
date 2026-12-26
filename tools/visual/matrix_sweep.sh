#!/usr/bin/env bash
# Every tour at every screen, in both languages, and the audit of all of it: what a release is checked against.
#
#   nix develop --command tools/visual/matrix_sweep.sh OUTDIR
#
# Builds the tool first, so the pictures are never of an older game than the tree.
# Plays the menu tours, a Season in full swing and one played to its end, the cards over the field and the match in
# the hand on the matrix's own screens, and the menus, the Season and the match again on the hardest sizes (a phone in
# a browser's bars both ways, a small phone both ways, a narrow and a low window). Then it prints the verdict of
# tools/visual/matrix_audit.py on each: no text under the caption floor, no target under its pointer's floor, nothing
# cut short but a player's or a device's own name, and nothing off the picture or over anything else. Each run lands in
# OUTDIR/<run>/<screen>/, for matrix_compare.sh and for looking at. The runs take a few minutes each and play one after
# another; the browser tests are run apart from it.
set -uo pipefail
if [ "$#" -ne 1 ]; then
    echo "usage: matrix_sweep.sh OUTDIR" >&2
    exit 2
fi
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
OUT="$1"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)"
V="$REPO/tools/visual"
make -C "$REPO" --no-print-directory screen_matrix >"$OUT/build.log" 2>&1 || {
    echo "matrix_sweep.sh: the tool did not build (see $OUT/build.log)" >&2
    exit 2
}
HARD="phone-bars=2280x930@3:touch upright-bars=1080x1800@3:touch small=1334x750@2:touch \
small-upright=750x1334@2:touch narrow=700x1000@1 low=800x500@1"

failed=()
run() {
    local name="$1" screens="$2"
    shift 2
    echo "matrix_sweep.sh: $name"
    if ! SCREENS="$screens" "$V/matrix.sh" "$@" >"$OUT/$name.log" 2>&1; then
        failed+=("$name")
    fi
}
# An empty SCREENS keeps the matrix's own.
run menu_fi "" "$V/menu_tour.txt" "$OUT/menu_fi"
run menu_en "" "$V/menu_tour.txt" "$OUT/menu_en" -- --lang en
run deep_fi "" "$V/menu_deep_tour.txt" "$OUT/deep_fi"
run deep_en "" "$V/menu_deep_tour.txt" "$OUT/deep_en" -- --lang en
run played_fi "" "$V/season_played_tour.txt" "$OUT/played_fi" -- --fixture season-final-end
run played_en "" "$V/season_played_tour.txt" "$OUT/played_en" -- --fixture season-final-end --lang en
run tables_fi "" "$V/season_tables_tour.txt" "$OUT/tables_fi" -- --fixture season-playoffs
run tables_en "" "$V/season_tables_tour.txt" "$OUT/tables_en" -- --fixture season-playoffs --lang en
run period "" "$V/period_tour.txt" "$OUT/period" -- --fixture period-end
run match_end "" "$V/match_end_tour.txt" "$OUT/match_end" -- --fixture match-end --lang en
run match "" "$V/match_tour.txt" "$OUT/match" -- --fixture super-inning
run hand "" "$V/hand_tour.txt" "$OUT/hand" -- --fixture super-inning --control1 0 --control2 2
run field "" "$V/field_tour.txt" "$OUT/field" -- --fixture super-inning --control1 2 --control2 0
run hard_menu_fi "$HARD" "$V/menu_tour.txt" "$OUT/hard_menu_fi"
run hard_menu_en "$HARD" "$V/menu_tour.txt" "$OUT/hard_menu_en" -- --lang en
run hard_deep_fi "$HARD" "$V/menu_deep_tour.txt" "$OUT/hard_deep_fi"
run hard_deep_en "$HARD" "$V/menu_deep_tour.txt" "$OUT/hard_deep_en" -- --lang en
run hard_played_fi "$HARD" "$V/season_played_tour.txt" "$OUT/hard_played_fi" -- --fixture season-final-end
run hard_played_en "$HARD" "$V/season_played_tour.txt" "$OUT/hard_played_en" -- --fixture season-final-end --lang en
run hard_tables_fi "$HARD" "$V/season_tables_tour.txt" "$OUT/hard_tables_fi" -- --fixture season-playoffs
run hard_tables_en "$HARD" "$V/season_tables_tour.txt" "$OUT/hard_tables_en" -- --fixture season-playoffs --lang en
run hard_period_fi "$HARD" "$V/period_tour.txt" "$OUT/hard_period_fi" -- --fixture period-end
run hard_match_end_en "$HARD" "$V/match_end_tour.txt" "$OUT/hard_match_end_en" -- --fixture match-end --lang en
run hard_match_en "$HARD" "$V/match_tour.txt" "$OUT/hard_match_en" -- --fixture super-inning --lang en
run hard_hand_fi "$HARD" "$V/hand_tour.txt" "$OUT/hard_hand_fi" -- --fixture super-inning --control1 0 --control2 2
run hard_field_en "$HARD" "$V/field_tour.txt" "$OUT/hard_field_en" -- --fixture super-inning --control1 2 --control2 0 --lang en

audit_failed=()
for dir in "$OUT"/*/; do
    echo
    echo "=== $(basename "$dir")"
    if ! python3 "$V/matrix_audit.py" --fail-on-issues "$dir" |
        grep -E "pictures under|^Texts cut|^  |^[0-9a-z_]+ +[a-z-]+ +[0-9]+, the first|^nothing|^Geometry"; then
        audit_failed+=("$(basename "$dir")")
    fi
done
if [ "${#failed[@]}" -gt 0 ] || [ "${#audit_failed[@]}" -gt 0 ]; then
    echo
    [ "${#failed[@]}" -gt 0 ] && echo "matrix_sweep.sh: these runs failed (see OUTDIR/<run>.log and each screen's game.log): ${failed[*]}" >&2
    [ "${#audit_failed[@]}" -gt 0 ] && echo "matrix_sweep.sh: these audits found faults: ${audit_failed[*]}" >&2
    exit 1
fi
