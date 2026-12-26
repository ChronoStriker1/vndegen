#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
commit=3c768321b21e56b6a2581a498f1be56a98670e4d
ours=Packages/VNDegenKit/Rclone/doubletake
out=Packages/VNDegenKit/build/doubletake
stamp=$( { echo "$commit"; cat "$0" "$ours"/*; } | shasum -a 256 | cut -d' ' -f1)
if [ "$(cat "$out/.stamp" 2>/dev/null)" = "$stamp" ]; then exit 0; fi
mkdir -p Packages/VNDegenKit/build
work=$(mktemp -d Packages/VNDegenKit/build/doubletake.XXXXXX)
trap 'rm -rf "$work"' EXIT
git init -q "$work/git"
git -C "$work/git" fetch -q --depth 1 https://github.com/omarroth/doubletake "$commit"
git -C "$work/git" archive FETCH_HEAD LICENSE COPYING.GPL internal/airplay | tar -x -C "$work"
mkdir -p "$work/module/airplay"
mv "$work/LICENSE" "$work/COPYING.GPL" "$work/module/"
for file in "$work"/internal/airplay/*.go; do
  case "$(basename "$file")" in
    *_test.go|*_windows.go|*_linux.go|*_linked.go|*_nogst_darwin.go|*_fdk.go|aac_eld_stub.go|system_audio_*|capture_portal_fd_*|credentials_keyring.go) ;;
    *_stub.go) grep -v '^//go:build' "$file" > "$work/module/airplay/$(basename "$file")" ;;
    *) mv "$file" "$work/module/airplay/" ;;
  esac
done
sed -i '' -e 's/hostname, _ := os.Hostname()/hostname := "VNDegen"/' -e '/^	"os"$/d' "$work/module/airplay/pairing.go"
grep -q 'hostname := "VNDegen"' "$work/module/airplay/pairing.go"
sed -i '' 's/^\(	*binary.BigEndian.PutUint64(request\)\[24:32\], clock())/\1[16:24], clock())\
&/' "$work/module/airplay/mirror.go"
grep -q 'request\[16:24\], clock()' "$work/module/airplay/mirror.go"
cp "$ours"/*.go "$work/module/airplay/"
cp "$ours/go.mod" "$work/module/"
echo "$stamp" > "$work/module/.stamp"
rm -rf "${out:?}"
mv "$work/module" "$out"
