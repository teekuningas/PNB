#!/usr/bin/env bash
# Play a scripted session of the real game on a headless X server and capture screenshots.
#
#   nix develop --command tools/visual/play.sh SCRIPT OUTDIR [-- GAME_ARGS...]
#
# Builds nothing: run `make main` first. The game runs from the repo root with software Mesa on Xvfb, under
# a throwaway HOME inside OUTDIR, so saves, edited clubs and controls never touch the real profile.
# GAME_ARGS go to ./main after `--windowed --no-sound` (for instance `--lang en`, or `--fixture
# super-inning --control1 0` to open straight into a match).
#
# SCRIPT is one command per line ('#' starts a comment):
#   key KEY...        press and release each key in turn (xdotool names: Return, Escape, Up, a, Shift_L+z)
#   hold KEY SECONDS  hold one key down, for running or a long press
#   type TEXT         type text through the keyboard
#   click X Y         left-click at window pixel X,Y
#   wait SECONDS      let the game run
#   shot NAME [SCREEN] save the game window as OUTDIR/NAME.png, optionally requiring its screen title
#   record NAME SECONDS  film the game window for SECONDS as OUTDIR/NAME.mp4, at 25 frames a second
#
# OUTDIR must be outside the repository. GEOMETRY (default 1600x900) sizes the virtual screen; the game
# opens its window at its own default size inside it.
set -euo pipefail
if [ "$#" -lt 2 ]; then
    echo "usage: play.sh SCRIPT OUTDIR [-- GAME_ARGS...]" >&2
    exit 2
fi
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
SCRIPT="$(cd "$(dirname "$1")" && pwd -P)/$(basename "$1")"
OUT="$2"
shift 2
[ "${1:-}" = "--" ] && shift
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)"
case "$OUT/" in "$REPO"/*) echo "play.sh: OUTDIR must be outside the repository" >&2; exit 2 ;; esac
[ -x "$REPO/main" ] || { echo "play.sh: build the game first (make main)" >&2; exit 2; }

# The tools come from the repo's pinned nixpkgs, so every machine draws with the same Mesa.
TOOLS="$(nix build --no-link --print-out-paths --inputs-from "$REPO" \
    nixpkgs#xorg.xorgserver nixpkgs#xdotool nixpkgs#imagemagick nixpkgs#mesa nixpkgs#ffmpeg-full)"
for p in $TOOLS; do
    export PATH="$p/bin:$PATH"
    [ -d "$p/lib/dri" ] && MESA="$p"
done
export LIBGL_DRIVERS_PATH="$MESA/lib/dri" LD_LIBRARY_PATH="$MESA/lib:${LD_LIBRARY_PATH:-}" LIBGL_ALWAYS_SOFTWARE=1
export HOME="$OUT/home" XDG_RUNTIME_DIR="$OUT/run"
mkdir -p "$HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"

DISPLAY_NUM=$((100 + RANDOM % 400))
export DISPLAY=":$DISPLAY_NUM"
Xvfb "$DISPLAY" -screen 0 "${GEOMETRY:-1600x900}x24" +extension GLX +iglx >"$OUT/xvfb.log" 2>&1 &
XVFB=$!
GAME=""
cleanup() {
    if [ -n "$GAME" ]; then
        kill "$GAME" 2>/dev/null || true
        wait "$GAME" 2>/dev/null || true
    fi
    kill "$XVFB" 2>/dev/null || true
    wait "$XVFB" 2>/dev/null || true
}
trap cleanup EXIT
sleep 1

cd "$REPO"
PNB_VISUAL_TRACE=1 ./main --windowed --no-sound "$@" >"$OUT/game.log" 2>&1 &
GAME=$!
if ! WINDOW="$(timeout 30s xdotool search --sync --onlyvisible --limit 1 --pid "$GAME")"; then
    echo "play.sh: no game window (see $OUT/game.log and $OUT/xvfb.log)" >&2
    exit 1
fi
xdotool windowactivate --sync "$WINDOW" >/dev/null 2>&1 || true
sleep 2

expect_screen() {
    local expected="$1" title
    for ((attempt=0; attempt<50; attempt++)); do
        title="$(xdotool getwindowname "$WINDOW")" || return 1
        [ "$title" = "PNB: $expected" ] && return 0
        sleep 0.1
    done
    echo "play.sh: expected '$expected', found '$title' (see $OUT/game.log)" >&2
    return 1
}

while IFS= read -r line || [ -n "$line" ]; do
    line="${line%%#*}"
    read -r cmd rest <<<"$line" || true
    case "${cmd:-}" in
        "") ;;
        key) for k in $rest; do xdotool keydown "$k"; sleep 0.08; xdotool keyup "$k"; sleep 0.12; done ;;
        hold) read -r k secs <<<"$rest"; xdotool keydown "$k"; sleep "$secs"; xdotool keyup "$k" ;;
        type) xdotool type --delay 80 "$rest" ;;
        click) read -r x y <<<"$rest"; xdotool mousemove --window "$WINDOW" "$x" "$y" click 1; sleep 0.2 ;;
        wait) sleep "$rest" ;;
        shot)
            read -r name screen <<<"$rest"
            [ -z "$screen" ] || expect_screen "$screen"
            import -window "$WINDOW" "$OUT/$name.png" ;;
        record)
            read -r name secs <<<"$rest"
            geometry="$(xdotool getwindowgeometry --shell "$WINDOW")"
            at_x="$(sed -n 's/^X=//p' <<<"$geometry")"; at_y="$(sed -n 's/^Y=//p' <<<"$geometry")"
            width="$(sed -n 's/^WIDTH=//p' <<<"$geometry")"; height="$(sed -n 's/^HEIGHT=//p' <<<"$geometry")"
            ffmpeg -nostdin -loglevel error -y -f x11grab -framerate 25 -video_size "${width}x${height}" -i "$DISPLAY+$at_x,$at_y" \
                -t "$secs" -vf "crop=trunc(iw/2)*2:trunc(ih/2)*2" -pix_fmt yuv420p "$OUT/$name.mp4" ;;
        tap) echo "play.sh: 'tap' presses a control by its words, which only the screen matrix can find (matrix.sh)" >&2; exit 2 ;;
        *) echo "play.sh: unknown command '$cmd'" >&2; exit 2 ;;
    esac
    kill -0 "$GAME" 2>/dev/null || { echo "play.sh: the game exited (see $OUT/game.log)" >&2; exit 1; }
done <"$SCRIPT"
echo "play.sh: screenshots in $OUT"
