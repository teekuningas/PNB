#!/usr/bin/env bash
# trial.sh — "what if this number were another?", answered without a dial in the game.
#
#   tools/balance/trial.sh [NAME=VALUE ...] [-- balance_report options]
#
# Copies the working tree, gives each named #define in src/ its trial value there, builds balance_report from the copy
# and runs it. The repository is never touched, so nothing tried here can ship by accident. Run it inside the dev shell:
#
#   nix develop --command tools/balance/trial.sh FIELDERS_REACTION_TICKS=12 CATCH_DISTANCE=1.5f -- --matches 160
set -euo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
trial=$(mktemp -d)
trap 'rm -rf "$trial"' EXIT

defines=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do
    [[ "$1" == *=* ]] || { echo "trial.sh: expected NAME=VALUE, got '$1'" >&2; exit 2; }
    defines+=("$1")
    shift
done
[ $# -eq 0 ] || shift

(cd "$root" && cp -r --parents Makefile objects.mk src tests tools data external "$trial/")

for define in "${defines[@]}"; do
    name=${define%%=*}
    value=${define#*=}
    mapfile -t homes < <(grep -rlE "^#define $name[[:space:]]" "$trial/src")
    [ ${#homes[@]} -eq 1 ] || { echo "trial.sh: $name is defined in ${#homes[@]} files, not one" >&2; exit 2; }
    sed -i -E "s|^(#define $name[[:space:]]+)[^/]*|\1$value |" "${homes[0]}"
    echo "trial: $(grep -hE "^#define $name[[:space:]]" "${homes[0]}")"
done

cd "$trial"
make --no-print-directory -s -j"$(nproc)" balance_report >/dev/null
./obj/balance_report "$@"
