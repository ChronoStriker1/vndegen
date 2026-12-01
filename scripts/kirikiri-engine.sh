#!/usr/bin/env bash
# Runs on a Mac. Builds the KiriKiri engine in Engines/KiriKiri:
#   <dest>/ios/KiriKiri.xcframework      the framework VNDegen embeds: iOS device and simulator (arm64), and
#                                        macOS (arm64 and x86_64, for the universal Release app)
#   <dest>/mac/KiriKiriHelper            macOS arm64 executable that runs one game, for testing, with its font in
#                                        <dest>/mac/Res/
#   <dest>/licenses/                     the engine's license, its fallback font's, and its dependencies', one text
#                                        file each
#   scripts/kirikiri-engine.sh build/kirikiri
# A second argument builds only the restart harness KiriKiriRestart, into <dest>/<argument>/:
#   restart        a release build
#   restart-asan   built with AddressSanitizer and UndefinedBehaviorSanitizer
# Dependencies come from vcpkg, a shared clone in ~/Library/Caches/VNDegen/vcpkg that this script
# clones and bootstraps when missing. vcpkg's binary cache keeps built dependencies across
# checkouts. A build whose inputs have not changed since the last one is skipped.
set -euo pipefail
dest=${1:?destination folder, such as build/kirikiri}
harness=${2:-}
case "$harness" in
  "" | restart | restart-asan) ;;
  *) echo "unknown build $harness, expected restart or restart-asan" >&2; exit 2 ;;
esac
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/lib/artifact-cache.sh"
src="$root/Engines/KiriKiri"
cache=${VNDEGEN_KIRIKIRI_CACHE:-$HOME/Library/Caches/VNDegen}
vcpkg="$cache/vcpkg"
baseline=$(sed -n 's/.*"builtin-baseline": *"\([0-9a-f]*\)".*/\1/p' "$src/vcpkg.json")
mkdir -p "$dest"
dest=$(cd "$dest" && pwd)

outputs=("$dest/ios" "$dest/mac" "$dest/licenses")
if [ -z "$harness" ]; then
  if artifact_ready "$dest/.vndegen-engine" "${outputs[@]}"; then exit 0; fi
  key=$( (cat "$0" "$root/Packages/VNDegenKit/Sources/CKiriKiri/include/vnkk.h"; cd "$root/Engines" && { find KiriKiri -path KiriKiri/test-host -prune -o -type f -print0; printf '%s\0' Shared/casepath.c Shared/casepath.h Shared/vnfont.c Shared/vnfont.h Shared/vnffmovie.cpp Shared/vnffmovie.h; } | LC_ALL=C sort -z | xargs -0 shasum -a 256) | artifact_key)
  if artifact_current "$dest/.vndegen-engine" "$key" "${outputs[@]}"; then
    echo "KiriKiri engine is up to date in $dest"
    exit 0
  fi
  artifact_begin kirikiri "$key"
  if [ -z "$artifact_stage" ]; then
    artifact_materialize kirikiri "$key" "$dest/.vndegen-engine" "$dest/licenses" "ios=$dest/ios" "mac=$dest/mac"
    echo "KiriKiri engine copied from the artifact cache into $dest"
    exit 0
  fi
fi

mkdir -p "$cache"
exec 9>"$vcpkg.lock"
lockf 9
if [ ! -x "$vcpkg/vcpkg" ]; then
  rm -rf "$vcpkg.part"
  git clone --quiet https://github.com/microsoft/vcpkg "$vcpkg.part"
  "$vcpkg.part/bootstrap-vcpkg.sh" -disableMetrics
  rm -rf "$vcpkg" && mv "$vcpkg.part" "$vcpkg"
fi
git -C "$vcpkg" cat-file -e "$baseline^{commit}" 2>/dev/null || git -C "$vcpkg" fetch --quiet origin
exec 9>&-

font="$cache/kirikiri-downloads/DroidSansFallback.ttf"
font_url=$(sed -n 's|^ *\(https://.*/DroidSansFallback\.ttf\)$|\1|p' "$src/CMakeLists.txt")
font_sum=$(sed -n 's/^ *EXPECTED_HASH SHA256=\([0-9a-f]*\))$/\1/p' "$src/CMakeLists.txt")
[ -n "$font_url" ] && [ -n "$font_sum" ] || { echo "error: no DroidSansFallback.ttf download in $src/CMakeLists.txt" >&2; exit 1; }
mkdir -p "$cache/kirikiri-downloads"
exec 8>"$font.lock"
lockf 8
if ! echo "$font_sum  $font" | shasum -a 256 -c --status 2>/dev/null; then
  curl -fsSL "$font_url" -o "$font.part"
  echo "$font_sum  $font.part" | shasum -a 256 -c --status || { echo "error: DroidSansFallback.ttf checksum mismatch" >&2; exit 1; }
  mv "$font.part" "$font"
fi
exec 8>&-

work="$dest/.build"
configure_and_build() { # <name> <triplet> <targets> [cmake args...]
  local name=$1 triplet=$2 targets=$3
  shift 3
  cmake -S "$src" -B "$work/$name" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$vcpkg/scripts/buildsystems/vcpkg.cmake" \
    -DVCPKG_TARGET_TRIPLET="$triplet" -DVCPKG_INSTALL_OPTIONS=--no-print-usage \
    -DKIRIKIRI_DOWNLOADS="$cache/kirikiri-downloads" "$@" >"$work/$name.configure.log" ||
    { tail -n 40 "$work/$name.configure.log" >&2; exit 1; }
  # shellcheck disable=SC2086 # one or more target names
  cmake --build "$work/$name" --target $targets
}

start=$(date +%s)
mkdir -p "$work"
if [ -n "$harness" ]; then
  sanitize=OFF
  [ "$harness" = restart-asan ] && sanitize=ON
  configure_and_build "$harness" arm64-osx KiriKiriRestart -DKIRIKIRI_SANITIZE=$sanitize
  rm -rf "${dest:?}/$harness"
  mkdir -p "$dest/$harness/Res"
  cp -p "$work/$harness/KiriKiriRestart" "$dest/$harness/"
  cp -p "$work/$harness/Res/DroidSansFallback.ttf" "$dest/$harness/Res/"
  echo "KiriKiriRestart built in $dest/$harness in $(($(date +%s) - start)) s"
  exit 0
fi
configure_and_build mac arm64-osx "KiriKiri KiriKiriHelper"
configure_and_build mac-x86_64 x64-osx KiriKiri -DCMAKE_OSX_ARCHITECTURES=x86_64
configure_and_build ios arm64-ios KiriKiri -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos
configure_and_build ios-sim arm64-ios-simulator KiriKiri -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator

# One macOS framework holding both architectures.
rm -rf "$work/mac-universal" && mkdir -p "$work/mac-universal"
for framework in KiriKiri FFmpeg; do
  ditto "$work/mac/$framework.framework" "$work/mac-universal/$framework.framework"
  lipo -create "$work/mac/$framework.framework/Versions/A/$framework" "$work/mac-x86_64/$framework.framework/Versions/A/$framework" \
    -output "$work/mac-universal/$framework.framework/Versions/A/$framework"
done

staged="$artifact_stage/outputs"
mkdir -p "$staged/mac/Res" "$staged/ios"
cp -p "$src/krkrsdl3/LICENSE" "$artifact_stage/licenses/KiriKiri - krkrsdl3.txt"
cp -p "$src/AOSP-LICENSE.txt" "$artifact_stage/licenses/KiriKiri - Android Open Source Project.txt"
cp -p "$src/GARBRO-LICENSE.txt" "$artifact_stage/licenses/KiriKiri - GARbro.txt"
for copyright in "$work/ios/vcpkg_installed/arm64-ios/share"/*/copyright; do
  cp -p "$copyright" "$artifact_stage/licenses/KiriKiri - $(basename "$(dirname "$copyright")").txt"
done
cp -p "$work/mac/KiriKiriHelper" "$staged/mac/"
cp -p "$work/mac/Res/DroidSansFallback.ttf" "$staged/mac/Res/"
for framework in KiriKiri FFmpeg; do
  xcodebuild -create-xcframework -framework "$work/ios/$framework.framework" -framework "$work/ios-sim/$framework.framework" \
    -framework "$work/mac-universal/$framework.framework" -output "$staged/ios/$framework.xcframework" >/dev/null
done
artifact_commit kirikiri "$key"
artifact_materialize kirikiri "$key" "$dest/.vndegen-engine" "$dest/licenses" "ios=$dest/ios" "mac=$dest/mac"
echo "KiriKiri engine built in $dest in $(($(date +%s) - start)) s"
