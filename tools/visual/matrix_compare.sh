#!/usr/bin/env bash
# Compare two screen matrices picture by picture: identical, or how many pixels moved, with a mask of where.
#
#   nix develop --command tools/visual/matrix_compare.sh BEFORE AFTER
#
# Prints one line per picture that differs and writes AFTER/<screen>/NAME.diff.png (before | after | changed pixels).
# Exits 1 when any picture differs or is missing, 0 when every picture is identical.
set -euo pipefail
if [ "$#" -ne 2 ]; then
    echo "usage: matrix_compare.sh BEFORE AFTER" >&2
    exit 2
fi
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
BEFORE="$1"
AFTER="$2"
IM="$(nix build --no-link --print-out-paths --inputs-from "$REPO" nixpkgs#imagemagick)/bin/magick"

same=0
changed=0
for before in "$BEFORE"/*/*.png; do
    case "$before" in *.diff.png) continue ;; esac
    rel="${before#"$BEFORE"/}"
    after="$AFTER/$rel"
    if [ ! -f "$after" ]; then
        echo "  missing  $rel"
        changed=$((changed + 1))
        continue
    fi
    pixels="$("$IM" compare -metric AE "$before" "$after" null: 2>&1 || true)"
    pixels="${pixels%% *}"
    if [ "$pixels" = "0" ]; then
        same=$((same + 1))
    else
        echo "  changed  $rel  ($pixels pixels)"
        "$IM" "$before" "$after" \( "$before" "$after" -compose difference -composite -threshold 0 \) +append \
            "${after%.png}.diff.png"
        changed=$((changed + 1))
    fi
done
echo "matrix_compare: $same identical, $changed changed or missing"
[ "$changed" -eq 0 ]
