#!/usr/bin/env bash
# Writes build/app/licenses/, the notices of the third-party code in VNDegen's own sources, one text file each. The
# runtimes write their own: see scripts/licenses/README.md. The app uses no Swift package from outside the repository,
# so a dependency added to Package.swift or project.yml fails here until it has a notice of its own.
#   scripts/app-licenses.sh
set -euo pipefail
cd "$(dirname "$0")/.."
kit=Packages/VNDegenKit
if grep -n -E '\.package\(|^ +url:' "$kit/Package.swift" project.yml; then
  echo "add the license of the Swift package above to scripts/app-licenses.sh" >&2
  exit 1
fi
out=build/app/licenses
part="$out.part.$$"
rm -rf "$part" && mkdir -p "$part"
# The rest of the bundled code is VNDegen's: the JavaScript shims and the Ren'Py launcher.
cp "$kit/Sources/WebRuntime/vorbis.wasm.LICENSE" "$part/Ogg Vorbis decoder (libvorbis, libogg).txt"
cp "$kit/Sources/ArchiveImport/CArchive/LICENSE-zlib.txt" "$part/zlib (Deflate64 decoder).txt"
cp "$kit/Sources/CArtemis/third_party/LICENSE-stb_vorbis.txt" "$part/stb_vorbis (Artemis audio decoder).txt"
cp "$kit/Sources/RuntimePackages/LICENSE-innoextract.txt" "$part/innoextract (Inno Setup reader).txt"
cp "$kit/Sources/RuntimePackages/LICENSE-LZMA-SDK.txt" "$part/LZMA SDK (installer decoder).txt"
cp "$kit/Sources/CNScripter/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (NScripter images, Ponscripter text and Ogg).txt"
cp "$kit/Sources/CNScripter/third_party/LICENSE-pl_mpeg.txt" "$part/pl_mpeg (NScripter movies).txt"
cp "$kit/Sources/CNScripter/third_party/LICENSE-dr_mp3.txt" "$part/dr_mp3 (NScripter MP3).txt"
cp "$kit/Sources/CNScripter/third_party/LICENSE-lua.txt" "$part/Lua (NScripter NSLua scripts).txt"
cp "$kit/Sources/CNScripter/third_party/LICENSE-bzip2.txt" "$part/bzip2 (NScripter NBZ sounds).txt"
cp "$kit/Sources/CWolfRPG/third_party/LICENSE-stb.txt" "$part/stb_image and stb_vorbis (Wolf RPG Editor images and Ogg).txt"
cp "$kit/Sources/CWolfRPG/third_party/LICENSE-dr_libs.txt" "$part/dr_mp3 and dr_wav (Wolf RPG Editor MP3 and WAV).txt"
cp "$kit/Sources/CSystem3/third_party/LICENSE-stb_truetype.txt" "$part/stb_truetype (AliceSoft System 3 text).txt"
cp "$kit/Sources/CSystem3/third_party/LICENSE-dr_mp3.txt" "$part/dr_mp3 (AliceSoft System 3 CD music).txt"
cp "$kit/Sources/CSystem4/third_party/LICENSE-stb.txt" "$part/stb_image and stb_vorbis (System 4 images and Ogg).txt"
cp "$kit/Sources/CSystem4/third_party/pl_mpeg/LICENSE" "$part/pl_mpeg (System 4 movies).txt"
cp "$kit/Sources/CNekoSDK/third_party/LICENSE-stb.txt" "$part/stb_image and stb_vorbis (NekoSDK images and Ogg).txt"
cp "$kit/Sources/CYuRIS/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (YU-RIS images, text and Ogg).txt"
cp "$kit/Sources/CN2System/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (N2System images, text and Ogg).txt"
cp "$kit/Sources/CTmrHiro/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (Tmr-Hiro text and Ogg).txt"
cp "$kit/Sources/CIPAC/third_party/LICENSE-stb.txt" "$part/stb_truetype (IPAC text).txt"
cp "$kit/Sources/CIPAC/third_party/LICENSE-dr_libs.txt" "$part/dr_wav (IPAC MS ADPCM sound).txt"
cp "$kit/Sources/CIkura/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (Ikura GDL images, text and Ogg).txt"
cp "$kit/Sources/CBSX/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (BISHOP BSX text and Ogg).txt"
cp "$kit/Sources/CANIM/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (ANIM images, text and Ogg).txt"
cp "$kit/Sources/CPJADV/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (PJADV text and Ogg).txt"
cp "$kit/Sources/CEAGLS/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (EAGLS text and Ogg).txt"
cp "$kit/Sources/CEAGLS/third_party/LICENSE-dr_libs.txt" "$part/dr_wav (EAGLS sound).txt"
cp "$kit/Sources/CEXHIBIT/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (ExHibit text and Ogg).txt"
cp "$kit/Sources/CEXHIBIT/third_party/LICENSE-dr_libs.txt" "$part/dr_wav (ExHibit sound).txt"
cp "$kit/Sources/CBRUNS/third_party/LICENSE-stb.txt" "$part/stb_image and stb_vorbis (Bruns images and Ogg).txt"
cp "$kit/Sources/CAGE/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (Eushully AGE text and Ogg).txt"
cp "$kit/Sources/CAGE/third_party/LICENSE-dr_libs.txt" "$part/dr_wav (Eushully AGE WAV).txt"
cp "$kit/Sources/CSmileGame/third_party/LICENSE-stb.txt" "$part/stb_image, stb_truetype and stb_vorbis (Smile Game Builder images, text and Ogg).txt"
cp "$kit/Sources/CSmileGame/third_party/LICENSE-ufbx.txt" "$part/ufbx (Smile Game Builder models).txt"
cp "$kit/Sources/CSystemAoi/third_party/LICENSE-stb.txt" "$part/stb_truetype and stb_vorbis (SystemAoi text and Ogg).txt"
if diff -rq "$part" "$out" >/dev/null 2>&1; then
  rm -rf "$part"
else
  rm -rf "$out" && mv "$part" "$out"
fi
