#!/usr/bin/env bash
# Writes build/video/licenses/, the notices of vnvideo, the movie decoder in Engines/Shared that native engines compile:
# pl_mpeg for MPEG-1, and libogg, libtheora and libopus for Ogg Theora with Opus sound.
#   scripts/video-licenses.sh
set -euo pipefail
cd "$(dirname "$0")/.."
lib=Engines/Shared/third_party
out=build/video/licenses
part="$out.part.$$"
rm -rf "$part" && mkdir -p "$part"
cp "$lib/pl_mpeg/LICENSE.txt" "$part/pl_mpeg (movies).txt"
cp "$lib/dr_mp3/LICENSE.txt" "$part/dr_mp3 (movie MP3 sound).txt"
cp "$lib/ogg/COPYING" "$part/libogg 1.3.6 (movies).txt"
cat "$lib/theora/COPYING" "$lib/theora/LICENSE" > "$part/libtheora 1.2.0 (movies).txt"
cp "$lib/opus/COPYING" "$part/libopus 1.5.2 (movie sound).txt"
cat "$lib/libwebm/LICENSE.TXT" "$lib/libwebm/PATENTS.TXT" > "$part/libwebm 1.0.0.32 (alpha movies).txt"
cat "$lib/libvpx/LICENSE" "$lib/libvpx/PATENTS" > "$part/libvpx 1.15.2 (alpha movies).txt"
if diff -rq "$part" "$out" >/dev/null 2>&1; then
  rm -rf "$part"
else
  rm -rf "$out" && mv "$part" "$out"
fi
