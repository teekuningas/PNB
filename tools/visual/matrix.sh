#!/usr/bin/env bash
# Play a tour on a frozen clock at every screen in the matrix and save exactly what each shows.
#
#   nix develop --command tools/visual/matrix.sh TOUR OUTDIR [-- GAME_ARGS...]
#
# Builds nothing: run `make screen_matrix` first. TOUR is play.sh's language (key, hold, wait, shot). Each screen's
# pictures land in OUTDIR/<screen>/NAME.png. The clock advances one tick a frame and the seed is fixed, so the same
# build and tour give the same pictures on every run, and two builds can be compared pixel for pixel:
#
#   tools/visual/matrix_compare.sh BEFORE AFTER
#
# SCREENS overrides the matrix: space-separated NAME=WxH@RATIO, the framebuffer and how many of its pixels make one
# reference pixel, with /L,T,R,B for what the device covers at each edge in reference pixels, and :touch for a screen
# held in the hand. The defaults are desktops, a wide and a squarer window, and a tablet and a phone (a Pixel 9a's CSS
# size times its devicePixelRatio, its camera hole at the edge) held both ways. The screens play side by side.
set -euo pipefail
if [ "$#" -lt 2 ]; then
    echo "usage: matrix.sh TOUR OUTDIR [-- GAME_ARGS...]" >&2
    exit 2
fi
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
TOUR="$(cd "$(dirname "$1")" && pwd -P)/$(basename "$1")"
OUT="$2"
shift 2
[ "${1:-}" = "--" ] && shift
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)"
case "$OUT/" in "$REPO"/*) echo "matrix.sh: OUTDIR must be outside the repository" >&2; exit 2 ;; esac
[ -x "$REPO/obj/screen_matrix" ] || { echo "matrix.sh: build the tool first (make screen_matrix)" >&2; exit 2; }

SCREENS="${SCREENS:-desktop=1920x1080@1 laptop=1366x768@1 hidpi-window=2560x1440@2 \
ultrawide=2560x1080@1 window-4x3=1024x768@1 \
tablet=2112x1320@1.65:touch tablet-upright=1320x2112@1.65:touch \
phone=2424x1080@2.625/40,0,0,0:touch phone-upright=1080x2424@2.625/0,40,0,0:touch}"

# The tools come from the repo's pinned nixpkgs, so every machine draws with the same Mesa.
TOOLS="$(nix build --no-link --print-out-paths --inputs-from "$REPO" \
    nixpkgs#xorg.xorgserver nixpkgs#imagemagick nixpkgs#mesa)"
for p in $TOOLS; do
    export PATH="$p/bin:$PATH"
    [ -d "$p/lib/dri" ] && MESA="$p"
done
export LIBGL_DRIVERS_PATH="$MESA/lib/dri" LD_LIBRARY_PATH="$MESA/lib:${LD_LIBRARY_PATH:-}" LIBGL_ALWAYS_SOFTWARE=1

DISPLAY_NUM=$((100 + RANDOM % 400))
export DISPLAY=":$DISPLAY_NUM"
Xvfb "$DISPLAY" -screen 0 4000x3000x24 +extension GLX +iglx >"$OUT/xvfb.log" 2>&1 &
XVFB=$!
trap 'kill "$XVFB" 2>/dev/null || true; wait "$XVFB" 2>/dev/null || true' EXIT
sleep 1

cd "$REPO"
play_screen() {
    local name="${1%%=*}" surface="${1#*=}" dir touch=()
    case "$surface" in *:touch) surface="${surface%:touch}"; touch=(--touch) ;; esac
    dir="$OUT/$name"
    rm -rf "$dir"
    mkdir -p "$dir/home"
    # A throwaway home per screen, so saves and the Hall of Fame never touch the real profile or each other.
    if ! HOME="$dir/home" XDG_RUNTIME_DIR="$dir/home" ./obj/screen_matrix --surface "$surface" "${touch[@]}" --script "$TOUR" \
        --out "$dir" "${@:2}" >"$dir/game.log" 2>&1; then
        echo "matrix.sh: $name failed (see $dir/game.log)" >&2
        return 1
    fi
    for ppm in "$dir"/*.ppm; do
        [ -e "$ppm" ] || continue
        magick "$ppm" "${ppm%.ppm}.png"
        rm "$ppm"
    done
    echo "matrix.sh: $name ($surface) in $dir"
}

PLAYING=()
for entry in $SCREENS; do
    play_screen "$entry" "$@" &
    PLAYING+=("$!")
done
failed=0
for pid in "${PLAYING[@]}"; do wait "$pid" || failed=1; done
exit "$failed"
