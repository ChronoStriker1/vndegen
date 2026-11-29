#!/usr/bin/env bash
# Writes build/fonts/licenses/, the notices of the fonts the app bundles from Engines/Shared/fonts, one text file per
# font family. The Chinese and Korean fonts aren't bundled. Their package installs Adobe's LICENSE.txt beside them.
#   scripts/fonts-licenses.sh
set -euo pipefail
cd "$(dirname "$0")/.."
src=Engines/Shared/fonts/licenses
out=build/fonts/licenses
part="$out.part.$$"
rm -rf "$part" && mkdir -p "$part"
cp "$src/Liberation-2.1.5-LICENSE" "$part/Liberation fonts 2.1.5 (Arial, Times New Roman, Courier New).txt"
cp "$src/DejaVu-2.37-LICENSE" "$part/DejaVu fonts 2.37 (Tahoma).txt"
cp "$src/OpenSans-3.003-OFL.txt" "$part/Open Sans 3.003 (Lucida Sans Unicode).txt"
cp "$src/Carlito-1.104-OFL.txt" "$part/Carlito 1.104 (Calibri).txt"
# The Ume fonts' license is a web page. Its text, without the markup, is the notice.
sed -e 's/<[^>]*>//g' -e '/^[[:space:]]*$/d' "$src/umefont-670-license.html" >"$part/Ume fonts 670 (MS Gothic, MS Mincho).txt"
if diff -rq "$part" "$out" >/dev/null 2>&1; then
  rm -rf "$part"
else
  rm -rf "$out" && mv "$part" "$out"
fi
