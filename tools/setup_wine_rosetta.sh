#!/bin/bash
# Clone only Wine's runtime files. Both launch modes use the existing game.
set -euo pipefail
base="$HOME/Library/Application Support/Wine"
src="$base/Wizardry8"
dst="$base/Wizardry8-Rosetta11"
game="Wizardry 8 Vanilla ZHTW"
module=${1:?Pass the wow64cpu.dll built by build_wow64cpu.sh}
[[ $(uname -m) == arm64 && $("$HOME/.local/bin/wine" --version) == wine-11.0 ]] || {
    echo 'Requires Apple Silicon and Wine 11.0' >&2
    exit 1
}
[[ -f "$module" && -f "$src/drive_c/Games/$game/Wiz8.exe" && ! -e "$dst" ]] || {
    echo "Missing module/game or prefix already exists: $dst" >&2
    exit 1
}
stage=$(mktemp -d "$base/.Wizardry8-Rosetta11.XXXXXXXX")
mkdir -p "$stage/drive_c/Games"
cp -cR "$src"/{*.reg,dosdevices,.update-timestamp} "$stage/"
cp -cR "$src"/drive_c/{windows,users,ProgramData,Program*Files*} "$stage/drive_c/"
ln -s "$src/drive_c/Games/$game" "$stage/drive_c/Games/$game"
cp "$module" "$stage/drive_c/windows/system32/wow64cpu.dll"
(cd "$stage" && shasum -a 256 drive_c/windows/system32/wow64cpu.dll > wizardry8.sha256)
mv "$stage" "$dst"
