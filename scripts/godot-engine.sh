#!/usr/bin/env bash
# Runs on a Mac. Builds the Godot engines from Engines/Godot:
#   <dest>/Godot4.xcframework   Godot 4.7 for every Godot 4 game
#   <dest>/Godot3.xcframework   Godot 3.6 for every Godot 3 game
#   <dest>/licenses/            Godot's license and its third-party notices, one text file each
#   scripts/godot-engine.sh build/godot
# Each framework holds iOS device and simulator and macOS slices, all arm64, of Godot built as static libraries with
# VNDegen's module (Engines/Godot/<major>/vndegen), and exports only the functions in vngd.h. Godot comes from the pinned
# commits below, with Engines/Godot/<major>/patches applied. SCons comes from PyPI into a venv. Sources, SCons, and the
# build folders are cached in ~/Library/Caches/VNDegen/godot, with one work folder per build folder, so a change rebuilds
# only what it touches. A build whose inputs have not changed since the last one is skipped. VNDEGEN_GODOT_SLICES picks
# slices, such as "ios-sim mac", and VNDEGEN_GODOT_MAJORS picks engines, such as "4", for a quicker build while testing.
set -Eeuo pipefail
# Builds have stopped here with no message, so a failed command names its line.
trap 'echo "godot-engine.sh: failed at line $LINENO" >&2' ERR
dest=${1:?destination folder, such as build/godot}
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/lib/artifact-cache.sh"
src="$root/Engines/Godot"
api="$root/Packages/VNDegenKit/Sources/CGodot/include"
cache=${VNDEGEN_GODOT_CACHE:-$HOME/Library/Caches/VNDegen/godot}
jobs=${VNDEGEN_GODOT_JOBS:-$(sysctl -n hw.ncpu)}
slices=${VNDEGEN_GODOT_SLICES:-ios ios-sim mac}
majors=${VNDEGEN_GODOT_MAJORS:-4 3}

godot_repo=https://github.com/godotengine/godot
godot4_commit=ed1daf0bf001b61586d9930840f2f1394092c079 # 4.7.2-stable
godot3_commit=a3378686f7196db78d7b3cc7947f72a13bc4864c # 3.6.3-stable
scons_version=4.10.1

mkdir -p "$dest" "$cache"
dest=$(cd "$dest" && pwd)
outputs=("$dest/.vndegen-licenses" "$dest/licenses")
for major in $majors; do outputs+=("$dest/.vndegen-godot$major" "$dest/Godot$major.xcframework"); done
if artifact_ready "${outputs[@]}"; then exit 0; fi
start=$(date +%s)

# Each build folder gets its own work folder in the cache, so builds of different branches never rebuild each other's
# objects or wait on each other. The Godot sources and SCons stay shared. One build per work folder holds this lock; a
# lock whose build has ended is taken over.
work="$cache/work/$(basename "$root")"
lock_work() {
  mkdir -p "$cache/work"
  if [ -d "$work.lock" ]; then rm -rf "$work.lock"; fi
  exec 6>"$work.lock"
  lockf 6
}

# fetch <repo> <commit> <folder>: a clean checkout of one commit, kept in the cache.
fetch() {
  mkdir -p "$(dirname "$3")"
  exec 8>"$3.lock"
  lockf 8
  if ! { [ -f "$3/.vndegen-commit" ] && [ "$(cat "$3/.vndegen-commit")" = "$2" ]; }; then
    rm -rf "$3.part" && mkdir -p "$3.part"
    git -C "$3.part" init --quiet
    git -C "$3.part" fetch --quiet --depth 1 "$1" "$2"
    git -C "$3.part" checkout --quiet FETCH_HEAD
    echo "$2" > "$3.part/.vndegen-commit"
    rm -rf "$3" && mv "$3.part" "$3"
  fi
  exec 8>&-
}

# SCons runs from a venv that every build folder shares, and builds run SCons without a lock. So a venv, once made, is
# never changed or removed (#69). Each is named after the SCons version and the Python that made it, so a new Python, as
# a Homebrew update brings, or a new SCons gets a venv of its own beside the old one, which stays. One build at a time
# makes one, under a lock on a file it holds open, which the system lets go of however the build ends.
venv="$cache/venvs/$( (echo "$scons_version"; python3 -c 'import sys; print(sys.version, sys.base_prefix)') | shasum -a 256 | cut -c1-16)"
mkdir -p "$cache/venvs"
exec 9>"$cache/venvs/.lock"
lockf 9
if [ ! -f "$venv/.vndegen-ready" ]; then
  # Without the mark, making this venv stopped partway, and no build has used it.
  rm -rf "$venv"
  python3 -m venv "$venv"
  "$venv/bin/pip" install --quiet "scons==$scons_version"
  touch "$venv/.vndegen-ready"
fi
exec 9>&-
scons="$venv/bin/scons"

# prepare <major> <commit>: the patched sources in $work/godot<major>. They are made fresh, then copied over the
# sources the builds use by content, so unchanged files keep their times and SCons rebuilds only what changed.
prepare() {
  local major=$1 commit=$2 patched
  patched=$( (echo "$commit"; find "$src/$major/patches" -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256) | shasum -a 256 | cut -c1-16)
  if [ "$(cat "$work/godot$major/.vndegen-patched" 2>/dev/null)" = "$patched" ]; then return; fi
  rm -f "$work/godot$major/.vndegen-patched"
  fetch "$godot_repo" "$commit" "$cache/src/godot-$commit"
  rm -rf "$work/fresh" && mkdir -p "$work/fresh" "$work/godot$major"
  rsync -a --exclude .git "$cache/src/godot-$commit/" "$work/fresh/godot/"
  for patch in "$src/$major"/patches/*.patch; do
    [ -f "$patch" ] && patch -s -p1 -d "$work/fresh/godot" < "$patch"
  done
  # --delete removes sources the patched tree doesn't have, such as another version's. Build outputs and the files
  # SCons generates are excluded, so they stay.
  rsync -a --checksum --delete --exclude bin --exclude '*.o' --exclude '*.a' --exclude '.sconsign*' --exclude '*.gen.*' "$work/fresh/godot/" "$work/godot$major/"
  rm -rf "$work/fresh"
  echo "$patched" > "$work/godot$major/.vndegen-patched"
}

# MetalANGLE, OpenGL ES on Metal, which the app already embeds for Ren'Py. Godot 3 draws through it on iPhone and
# iPad. Godot 4 does in the iOS Simulator, whose Metal device offers too little of Metal for Godot's renderer.
angle_framework() { # <slice>
  case "$1" in
    ios-sim) echo "$root/build/renpy/ios/MetalANGLE.xcframework/ios-arm64_i386_x86_64-simulator" ;;
    ios) echo "$root/build/renpy/ios/MetalANGLE.xcframework/ios-arm64_armv7" ;;
  esac
}
case " $slices " in
  *" ios"*) [ -d "$(angle_framework ios)" ] || "$root/scripts/renpy-runtime.sh" "$root/build/renpy" ios >/dev/null ;;
esac
angle_flags() { # <slice>: compiler flags that find MetalANGLE's headers
  echo "-DVNDEGEN_ANGLE -I$(angle_framework "$1")/MetalANGLE.framework/Headers -F$(angle_framework "$1")"
}

# build <major> <slice> <scons args...>: the static libraries.
build() {
  local major=$1 slice=$2
  shift 2
  echo "Building Godot $major for $slice"
  (cd "$work/godot$major" && "$scons" -j "$jobs" custom_modules="$src/$major" "$@") >"$work/godot$major-$slice.log" 2>&1 ||
    { grep -E 'error|ERROR' "$work/godot$major-$slice.log" | head -n 40; tail -n 20 "$work/godot$major-$slice.log"; exit 1; }
}

# link_framework <major> <slice> <library> [more libraries]: the framework, from a library it loads whole, or none
# when <library> is empty, and the libraries it takes what it needs from. vngd.h's functions are what it needs first.
link_framework() {
  local major=$1 slice=$2 library=$3 name="Godot$1"
  shift 3
  local framework="$work/framework-$major-$slice/$name.framework" binary resources sdk triple
  case "$slice" in
    ios-sim) sdk=iphonesimulator triple=arm64-apple-ios18.0-simulator ;;
    ios) sdk=iphoneos triple=arm64-apple-ios18.0 ;;
    mac) sdk=macosx triple=arm64-apple-macos15.0 ;;
  esac
  rm -rf "$framework" && mkdir -p "$framework"
  if [ "$sdk" = macosx ]; then
    # A macOS framework keeps its files in a version folder, with links at its top.
    mkdir -p "$framework/Versions/A/Resources"
    ln -s A "$framework/Versions/Current"
    ln -s "Versions/Current/$name" "$framework/$name"
    ln -s Versions/Current/Resources "$framework/Resources"
    binary="$framework/Versions/A/$name"
    resources="$framework/Versions/A/Resources"
  else
    binary="$framework/$name"
    resources="$framework"
  fi
  sed -n 's/^VNGD_API [^(]* \**\(vngd_[a-z0-9_]*\)(.*/_\1/p' "$api/vngd.h" > "$work/exports.txt"
  local frameworks=(Foundation CoreFoundation CoreGraphics CoreText CoreServices QuartzCore Metal IOSurface
    AudioToolbox AVFoundation CoreAudio CoreMedia CoreVideo GameController Security SystemConfiguration ImageIO
    UniformTypeIdentifiers)
  local extra=()
  if [ "$sdk" = macosx ]; then
    frameworks+=(AppKit Carbon IOKit CoreHaptics AudioUnit CoreMIDI OpenGL)
  else
    frameworks+=(UIKit CoreMotion CoreHaptics MediaPlayer)
  fi
  if [ "$major" = 4 ] && [ "$sdk" = iphonesimulator ]; then
    # MetalANGLE before OpenGLES, so the renderer's OpenGL calls bind to MetalANGLE. Godot's own iOS view, which VNDegen
    # doesn't use, still needs OpenGLES's EAGL classes. The simulator's Metal has neither MetalFX nor two error domains
    # that metal-cpp imports weakly and checks for null.
    extra=(-Wl,-U,_MTLIOErrorDomain -Wl,-U,_MTLTensorDomain -F"$(angle_framework "$slice")" -framework MetalANGLE -framework OpenGLES)
  elif [ "$major" = 4 ]; then
    # Godot 4 upscales with MetalFX where the system has it.
    frameworks+=(MetalFX)
  elif [ "$sdk" != macosx ]; then
    extra=(-F"$(angle_framework "$slice")" -framework MetalANGLE)
  fi
  local load=()
  [ -n "$library" ] && load=(-Wl,-force_load,"$library")
  xcrun -sdk "$sdk" clang++ -target "$triple" -dynamiclib -o "$binary" -install_name "@rpath/$name.framework/$name" \
    ${load[@]+"${load[@]}"} $(sed 's/^/-Wl,-u,/' "$work/exports.txt") "$@" \
    -Wl,-exported_symbols_list,"$work/exports.txt" -Wl,-dead_strip \
    $(printf -- '-framework %s ' "${frameworks[@]}") ${extra[@]+"${extra[@]}"} -lz \
    >"$work/link-$major-$slice.log" 2>&1 || { grep -v 'no longer supported' "$work/link-$major-$slice.log" | head -n 60 >&2; exit 1; }
  local platform=iPhoneOS
  case "$slice" in ios-sim) platform=iPhoneSimulator ;; mac) platform=MacOSX ;; esac
  sed -e "s/@PLATFORM@/$platform/" -e "s/@NAME@/$name/g" "$src/Info.plist" > "$resources/Info.plist"
  if [ "$sdk" = macosx ]; then
    plutil -remove MinimumOSVersion "$resources/Info.plist"
    plutil -insert LSMinimumSystemVersion -string 15.0 "$resources/Info.plist"
  fi
}

# Godot 4. What VNDegen's build leaves out: other renderers and input, the editor's and VR's modules, and the parts the
# permissive license choice drops (graphite). iOS builds are always a static library, which Godot builds without its
# library flag, so the restart support that the flag turns on is turned on by hand there.
godot4() {
  prepare 4 "$godot4_commit"
  local libraries library
  local common=(target=template_release disable_path_overrides=no sdl=no graphite=no vulkan=no opengl3=no accesskit=no
    module_openxr_enabled=no module_mono_enabled=no module_camera_enabled=no module_webxr_enabled=no
    module_mobile_vr_enabled=no debug_symbols=no)
  for slice in $slices; do
    case "$slice" in
      ios-sim)
        build 4 ios-sim "${common[@]}" platform=ios arch=arm64 simulator=yes opengl3=yes "ccflags=-DLIBGODOT_ENABLED $(angle_flags ios-sim)"
        link_framework 4 ios-sim "$work/godot4/bin/libgodot.ios.template_release.arm64.simulator.a" ;;
      ios)
        build 4 ios "${common[@]}" platform=ios arch=arm64 ccflags=-DLIBGODOT_ENABLED
        link_framework 4 ios "$work/godot4/bin/libgodot.ios.template_release.arm64.a" ;;
      mac)
        build 4 mac "${common[@]}" platform=macos arch=arm64 library_type=static_library
        # The macOS build leaves Godot in one library per part. VNDegen's module holds vngd.h's functions.
        libraries=()
        while IFS= read -r -d '' library; do libraries+=("$library"); done < <(
          find "$work/godot4/bin/obj" -name '*.macos.template_release.arm64.a' ! -name 'libmodule_vndegen.*' -print0)
        link_framework 4 mac "$work/godot4/bin/obj/modules/libmodule_vndegen.macos.template_release.arm64.a" \
          "$work/godot4/bin/libgodot.macos.template_release.arm64.a" "${libraries[@]}" ;;
      *) echo "unknown slice $slice" >&2; exit 2 ;;
    esac
  done
}

# Godot 3. It draws with OpenGL: OpenGL ES through MetalANGLE on iPhone and iPad, Apple's OpenGL on the Mac. Godot 3
# leaves each part in a library of its own folder. The framework takes what it needs from every one but the iOS and
# macOS platforms' own, whose OS and app VNDegen's module replaces.
godot3() {
  prepare 3 "$godot3_commit"
  local common=(target=release tools=no debug_symbols=no module_mono_enabled=no module_camera_enabled=no
    module_mobile_vr_enabled=no module_webxr_enabled=no module_upnp_enabled=no)
  local suffix libraries library
  for slice in $slices; do
    case "$slice" in
      ios-sim)
        build 3 ios-sim "${common[@]}" platform=iphone arch=arm64 ios_simulator=yes "CCFLAGS=$(angle_flags ios-sim)"
        suffix=iphone.opt.arm64.simulator ;;
      ios)
        build 3 ios "${common[@]}" platform=iphone arch=arm64 "CCFLAGS=$(angle_flags ios)"
        suffix=iphone.opt.arm64 ;;
      mac)
        build 3 mac "${common[@]}" platform=osx arch=arm64
        suffix=osx.opt.arm64 ;;
      *) echo "unknown slice $slice" >&2; exit 2 ;;
    esac
    libraries=()
    while IFS= read -r -d '' library; do libraries+=("$library"); done < <(
      find "$work/godot3" -name "*.$suffix.a" ! -path "$work/godot3/platform/iphone/*" ! -path "$work/godot3/platform/osx/*" \
        ! -path "$work/godot3/bin/*" -print0)
    link_framework 3 "$slice" "" "${libraries[@]}"
  done
}

major_key() {
  local major=$1 commit=godot${1}_commit slice
  (
    cat "$0" "$api/vngd.h" "$root/Engines/Shared/vnfont.c" "$root/Engines/Shared/vnfont.h" "$root/Engines/Shared/casepath.c" "$root/Engines/Shared/casepath.h"
    echo "$slices $major ${!commit} $scons_version"
    for slice in $slices; do
      case "$slice" in
        ios | ios-sim) (cd "$(angle_framework "$slice")/MetalANGLE.framework/Headers" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256) ;;
      esac
    done
    cd "$src"
    { find . -maxdepth 1 -type f ! -name '*.md' -print0; find "./$major" -type f ! -name '*.o' -print0; } | LC_ALL=C sort -z | xargs -0 shasum -a 256
  ) | artifact_key
}

build_major() {
  local stage=$1 args=() slice
  lock_work
  "godot$major"
  for slice in $slices; do args+=(-framework "$work/framework-$major-$slice/Godot$major.framework"); done
  xcodebuild -create-xcframework "${args[@]}" -output "$stage/outputs/Godot$major.xcframework" >/dev/null
  cp "$work/godot$major/LICENSE.txt" "$stage/licenses/Godot.txt"
  cp "$work/godot$major/COPYRIGHT.txt" "$stage/licenses/Godot $major third-party notices.txt"
  exec 6>&-
}

# The notices of the majors built. Both versions' LICENSE.txt is Godot's MIT license.
write_licenses() {
  rm -rf "$dest/licenses.stage.$$" && mkdir -p "$dest/licenses.stage.$$"
  for major in $majors; do cp "$dest/.licenses/$major"/* "$dest/licenses.stage.$$/"; done
  rm -rf "$dest/licenses" && mv "$dest/licenses.stage.$$" "$dest/licenses"
}

keys=
for major in $majors; do
  key=$(major_key "$major")
  keys="$keys $key"
  if artifact_current "$dest/.vndegen-godot$major" "$key" "$dest/Godot$major.xcframework" "$dest/.licenses/$major"; then continue; fi
  artifact_begin "godot$major" "$key"
  if [ -n "$artifact_stage" ]; then
    build_major "$artifact_stage"
    artifact_commit "godot$major" "$key"
  fi
  artifact_materialize "godot$major" "$key" "$dest/.vndegen-godot$major" "$dest/.licenses/$major" \
    "Godot$major.xcframework=$dest/Godot$major.xcframework"
done
if artifact_current "$dest/.vndegen-licenses" "$keys" "$dest/licenses"; then
  echo "Godot engines are up to date in $dest"
  exit 0
fi
write_licenses
echo "$keys" > "$dest/.vndegen-licenses"
echo "Godot engines ready in $dest in $(($(date +%s) - start)) s"
