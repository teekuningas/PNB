#!/usr/bin/env bash
# Package a self-contained Windows UCRT64 archive (PNB.exe + MSYS2 runtime DLLs + data + docs).
# Shared by ci.yml (verification without publishing) and windows-installable.yml (tag releases)
# so packaging regressions fail before a tag is cut.

set -euo pipefail

ARCHIVE="${1:-PNB-ci.zip}"

test -s ./PNB.exe

# No `rm -rf PNB` here: under MSYS2, a missing `PNB` resolves to `PNB.exe`
# and deletes the binary just built. The runner's checkout is always fresh.
mkdir -p PNB
cp ./PNB.exe PNB/
cp ./LICENSE ./COPYING ./README.md PNB/
cp -r ./data PNB/

if ldd ./PNB.exe | grep -qi "not found"; then
    echo "ERROR: Unresolved DLL dependency in PNB.exe:" >&2
    ldd ./PNB.exe >&2
    exit 1
fi

DLLS=$(ldd ./PNB.exe | awk -v prefix="$(printf '%s' "${MSYSTEM_PREFIX}/bin/" | tr '[:upper:]' '[:lower:]')" 'index(tolower($3), prefix) == 1 {print $3}')
if [ -z "$DLLS" ]; then
    echo "ERROR: No MSYS2 runtime DLLs detected by ldd for PNB.exe" >&2
    ldd ./PNB.exe >&2
    exit 1
fi

printf '%s\n' "$DLLS" | xargs -r cp -t PNB/

test -s PNB/PNB.exe
test -s PNB/LICENSE
test -s PNB/COPYING
test -s PNB/README.md
test -s PNB/data/teams.xml

ls -la PNB/
zip -r "$ARCHIVE" PNB
test -s "$ARCHIVE"
ls -lh "$ARCHIVE"
