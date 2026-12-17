#!/usr/bin/env bash
# Bake the players' bodies from assets/bodies/bodies.blend, in the Blender the repo's flake pins.
#
#   tools/bodies/bake.sh                    # writes data/bodies/ and tests/unit/data/body_reference.txt
#   tools/bodies/bake.sh OUTDIR REFERENCE   # writes elsewhere
#
# Blender is a large download and only needed when the source changes, so it is not part of the dev shell or
# `make check`; what it bakes is committed beside the source it comes from. The source is changed in Blender by hand, or
# by a script through tools/bodies/edit.sh.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
OUT="$(realpath -m "${1:-$REPO/data/bodies}")"
REFERENCE="$(realpath -m "${2:-$REPO/tests/unit/data/body_reference.txt}")"
cd "$REPO"
exec nix shell --inputs-from "$REPO" nixpkgs#blender -c \
    blender --background --factory-startup --disable-autoexec assets/bodies/bodies.blend \
    --python tools/bodies/bake.py -- "$OUT" "$REFERENCE"
