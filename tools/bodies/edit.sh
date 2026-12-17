#!/usr/bin/env bash
# Edit the players' bodies in assets/bodies/bodies.blend by a script, in the Blender the repo's flake pins, and save it.
#
#   tools/bodies/edit.sh SCRIPT.py      # SCRIPT.py may `import clips` (tools/bodies/clips.py says how to use it)
#   tools/bodies/bake.sh                # then bake data/bodies from the edited source
#
# The source is the one place a clip is changed; a script is a way to change it reproducibly, and needs no keeping
# once its edit is in the source.
set -euo pipefail
if [ "$#" -ne 1 ]; then
    echo "usage: edit.sh SCRIPT.py" >&2
    exit 2
fi
REPO="$(cd "$(dirname "$0")/../.." && pwd -P)"
SCRIPT="$(realpath "$1")"
cd "$REPO"
exec nix shell --inputs-from "$REPO" nixpkgs#blender -c \
    blender --background --factory-startup --disable-autoexec assets/bodies/bodies.blend \
    --python-exit-code 1 --python-expr "import sys; sys.path.insert(0, 'tools/bodies')" \
    --python "$SCRIPT" \
    --python-expr "import clips; clips.save()"
