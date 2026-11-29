#!/usr/bin/env bash
# Runs on a Mac. Builds one destination into ./build.
#   scripts/build.sh test      swift test for the package
#   scripts/build.sh mac       macOS app at build/mac/Build/Products/Debug/VNDegen.app
#   scripts/build.sh ios-sim   iOS simulator app at build/sim/Build/Products/Debug-iphonesimulator/VNDegen.app
#   scripts/build.sh ipa       unsigned build/VNDegen.ipa for sideloading (Sideloadly or AltStore re-signs it)
#   scripts/build.sh release 0.1.0 42
#                              Release builds of both platforms in build/release/: the unsigned IPA and the
#                              ad-hoc signed macOS app, zipped. The second argument is the build number.
set -euo pipefail
cd "$(dirname "$0")/.."
destination=${1:?destination}
mkdir -p build
if [ "$destination" = test ] && [ -z "${VNDEGEN_TEST_LOCKED:-}" ]; then
  VNDEGEN_TEST_LOCKED=1 exec lockf -k build/case-sensitive.lock scripts/build.sh "$@"
fi
# What a test run leaves in the temporary folder, from the Swift toolchain and the build steps below too, goes in a
# folder of its own, removed when the run ends. The Swift tests ignore TMPDIR, as Foundation does on a Mac, and keep
# their fixtures in TestFolders. App builds keep the system's folder, which Xcode's long-lived build service may hold.
run_tmp=
if [ "$destination" = test ]; then
  run_tmp=$(mktemp -d "${TMPDIR:-/tmp}/vndegen-test.XXXXXX")
  export TMPDIR="$run_tmp/"
  trap 'rm -rf "$run_tmp"' EXIT
else
  project_stamp=$( { xcodegen --version; cat project.yml; find App -type f ! -path App/Info.plist | LC_ALL=C sort; } | shasum -a 256 | cut -c1-16)
  if [ "$(cat build/.xcodegen-stamp 2>/dev/null)" != "$project_stamp" ] || [ ! -d VNDegen.xcodeproj ] || [ ! -f App/Info.plist ]; then
    xcodegen generate --quiet
    echo "$project_stamp" > build/.xcodegen-stamp
  fi
fi
# Each xcodegen run leaves an empty <UUID>-<pid>-<hex> folder in the system's temporary folder, where TMPDIR doesn't reach
# (#57). Empty ones older than 10 minutes go, so a parallel build's folder that is still in use is never touched.
find -E "$(getconf DARWIN_USER_TEMP_DIR)" -mindepth 1 -maxdepth 1 -type d -empty -mmin +10 \
  -regex '.*/[0-9A-F]{8}-([0-9A-F]{4}-){3}[0-9A-F]{12}-[0-9]+-[0-9A-F]{16}' -delete 2>/dev/null || true
# Save sync's rclone library, which the package links on every platform.
scripts/rclone-runtime.sh
scripts/alpha-video.sh bundle
# The Ruby interpreter VNDegen's RGSS runtime links, for RPG Maker XP, VX and VX Ace.
scripts/rgss-ruby.sh build/rgss >build/rgss-ruby.log 2>&1 || { tail -n 40 build/rgss-ruby.log; exit 1; }
if [ "$destination" != test ]; then
  scripts/app-licenses.sh
  scripts/fonts-licenses.sh
  scripts/midi-licenses.sh
  scripts/video-licenses.sh
  scripts/ruffle-runtime.sh build/ruffle
fi
# The iOS app links Ren'Py's libraries, which Xcode must find before it builds.
case "$destination" in ios-sim|ipa|release) scripts/renpy-runtime.sh build/renpy ios ;; esac

licensed=(rclone renpy rgss kirikiri ruffle godot artemis siglus anim app fonts midi video)
require_licenses() {
  local runtime platform folder folders
  for runtime in "${licensed[@]}"; do
    folders=("build/$runtime/licenses")
    if [ "$runtime" = renpy ]; then
      folders=()
      for platform in "$@"; do folders+=("build/renpy/licenses-$platform"); done
    fi
    for folder in "${folders[@]}"; do
      ls "$folder/"*.txt >/dev/null 2>&1 || { echo "error: $folder/ has no notices" >&2; exit 1; }
    done
  done
}

# xcodebuild prints every warning and compiler command. Errors and the final status are what matter here. The
# KiriKiri, Godot, Artemis, and SiglusEngine engines build first, so a failure shows its log. The app's own build phases then find
# them up to date.
xcb() {
  printf '%s\n' kirikiri-engine:kirikiri godot-engine:godot artemis-engine:artemis siglus-engine:siglus anim-emote:anim |
    xargs -P "${VNDEGEN_ENGINE_JOBS:-2}" -n 1 bash -c '
      script=${1%%:*}
      "scripts/$script.sh" "build/${1#*:}" >"build/$script.log" 2>&1 || { tail -n 40 "build/$script.log"; exit 1; }' _ || return 1
  VNDEGEN_ENGINES_READY=1 xcodebuild -project VNDegen.xcodeproj -scheme VNDegen "$@" 2>&1 | tee build/xcodebuild.log |
    filter 'error:|Undefined symbols|ld: |referenced from:|BUILD (SUCCEEDED|FAILED)|\*\* '
}

# Prints the first 60 lines matching <pattern>. The command's own exit status is the pipeline's, through pipefail. The
# filter reads all of its input, so a long log cannot stop the command with SIGPIPE, and no match is no failure.
filter() {
  { grep -E "$1" | grep -v "^/Applications" || true; } | awk 'NR <= 60'
}

# Prints every failing test of a swift test run, with its whole message, and each test target's summary (#67). Swift
# Testing prints ✘ before each issue and failing test and ↳ before an issue's details, and a message's later lines start
# with two spaces. XCTest's later lines follow its error line, up to the next test event. The tests' own logging and the
# version, platform, and XCTest count of no tests that each target prints are left out.
swift_test_failures() {
  awk '
    /↳ (Testing Library Version|Target Platform):/ { next }
    swift && /^(↳|  )/ { print; next }
    xctest && !/^Test (Case|Suite) / && !/^\t Executed/ { print; next }
    { swift = 0; xctest = 0 }
    /✘ .* recorded an issue/ { swift = 1 }
    /: error: -\[/ { xctest = 1 }
    /error:|✘|↳|Test run with|Executed [1-9]|failed/ { print }
  '
}

case "$destination" in
  test)
    shift
    python3 Engines/RGSSRuntime/tools/embed.py --check
    # The shared font lookup the native engines compile, against the bundled table.
    mkdir -p build && fonts_run=$(mktemp -d "${TMPDIR:-/tmp}/vndegen-fonts.XXXXXX")
    cc -std=c11 -Wall -Wextra -Werror -o build/vnfont_test Engines/Shared/vnfont.c Engines/Shared/vnfont_test.c
    build/vnfont_test Engines/Shared/fonts "$fonts_run" && rm -rf "$fonts_run"
    # The shared MIDI player the native engines compile, with the bundled SoundFont.
    cc -std=c11 -O2 -Wall -Wextra -Werror -o build/vnmidi_test Engines/Shared/vnmidi.c Engines/Shared/vnmidi_test.c -lm -lpthread
    build/vnmidi_test Engines/Shared/soundfonts/FluidR3Mono_GM.sf3 | filter 'FAIL|passed|failures'
    # The shared movie decoder, with its libraries compiled as the package compiles them, on small generated movies.
    lib=$PWD/Engines/Shared/third_party
    video_flags=(-std=c11 -O2 -w -c -DHAVE_CONFIG_H -I"$lib/ogg/include" -I"$lib/theora/include" -I"$lib/opus"
      -I"$lib/opus/include" -I"$lib/opus/celt" -I"$lib/opus/silk")
    video_stamp=$( { cc --version; printf '%s\n' "${video_flags[@]}"
      cd "$lib" && find ogg theora opus -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256; } | shasum -a 256 | cut -c1-16)
    if [ "$(cat build/vnvideo/.stamp 2>/dev/null)" != "$video_stamp" ] || [ ! -f build/vnvideo/libvnvideo_deps.a ]; then
      rm -rf build/vnvideo && mkdir -p build/vnvideo/objects
      (cd build/vnvideo/objects && printf '%s\0' "$lib"/ogg/src/*.c "$lib"/theora/lib/*.c "$lib"/opus/celt/*.c \
        "$lib"/opus/silk/*.c "$lib"/opus/src/*.c | xargs -0 -P "$(sysctl -n hw.ncpu)" -n 1 cc "${video_flags[@]}")
      ar rcs build/vnvideo/libvnvideo_deps.a build/vnvideo/objects/*.o
      echo "$video_stamp" > build/vnvideo/.stamp
    fi
    cc -std=c11 -O2 -Wall -Wextra -Werror -I"$lib/ogg/include" -I"$lib/theora/include" -I"$lib/opus/include" \
      -o build/vnvideo_test Engines/Shared/vnvideo.c Engines/Shared/vnvideo_test.c build/vnvideo/libvnvideo_deps.a -lm -lpthread
    build/vnvideo_test Engines/Shared/testdata | filter 'FAIL|passed|failures'
    # Lookups that ignore case are tested on a case-sensitive volume, as iPhones and iPads have, through
    # VNDEGEN_TEST_DIR. The shared C lookup the RGSS and KiriKiri engines use is tested there first.
    # The image keeps what a run leaves, so each run works in a folder of its own and removes it. The run's temporary
    # folder, which holds the mount point, goes only once nothing is mounted there: a mounted volume is another device.
    case_volume=$(mktemp -d "${TMPDIR:-/tmp}/vndegen-case.XXXXXX")
    case_run=
    case_cleanup() {
      rm -rf "${case_run:-/nonexistent}"
      if [ "$(stat -f %d "$case_volume")" != "$(stat -f %d "$run_tmp")" ]; then
        scripts/case-volume.sh detach "$case_volume" || return
      fi
      rmdir "$case_volume" && rm -rf "$run_tmp"
    }
    trap case_cleanup EXIT
    scripts/case-volume.sh release build/case-sensitive.sparseimage
    scripts/case-volume.sh attach build/case-sensitive.sparseimage "$case_volume"
    case_run=$(mktemp -d "$case_volume/run.XXXXXX")
    mkdir "$case_run/casepath"
    cc -std=c11 -Wall -Wextra -Werror -o build/casepath_test Engines/Shared/casepath.c Engines/Shared/casepath_test.c
    build/casepath_test "$case_run/casepath"
    # On a Mac, Swift Testing marks a failure with an SF Symbols glyph that no pattern here can name, so it prints the
    # plain symbols swift_test_failures reads. The whole output stays in build/swift-test.log.
    modules=Packages/VNDegenKit/.build/out/Intermediates.noindex/SwiftExplicitPrecompiledModules
    if [ -d "$modules" ]; then
      oldest=$(find "$modules" -name '*.pcm' -exec stat -f '%m %N' {} + | sort -n | sed -n '1s/^[0-9]* //p')
      if [ -n "$oldest" ] && [ -n "$(find Packages/VNDegenKit/Sources/*/include Engines/Shared/*.h -name '*.h' -newer "$oldest" | sed -n 1p)" ]; then
        rm -rf "$modules"
      fi
    fi
    swift_status=0
    (cd Packages/VNDegenKit && VNDEGEN_TEST_DIR="$case_run" SWT_SF_SYMBOLS_ENABLED=0 swift test ${1+"$@"} 2>&1) | tee build/swift-test.log |
      swift_test_failures || swift_status=$?
    if [ "$swift_status" != 0 ] || grep -qE '^✘ Test run with .* failed after|Executed [0-9]+ tests?, with [1-9][0-9]* failures?' build/swift-test.log; then
      echo "error: tests failed, see build/swift-test.log" >&2
      exit 1
    fi ;;
  mac)
    xcb -destination 'platform=macOS' -derivedDataPath build/mac build
    require_licenses mac ;;
  ios-sim)
    xcb -destination 'generic/platform=iOS Simulator' -derivedDataPath build/sim build
    require_licenses ios ;;
  ipa)
    # Xcode keeps files in a built app that the project no longer makes, such as a framework it dropped, so packaged
    # builds start from a fresh app. The compiled objects stay cached.
    rm -rf build/device/Build/Products
    xcb -configuration Release -destination 'generic/platform=iOS' -derivedDataPath build/device CODE_SIGNING_ALLOWED=NO build
    rm -rf build/Payload && mkdir -p build/Payload
    cp -R build/device/Build/Products/Release-iphoneos/VNDegen.app build/Payload/
    (cd build && rm -f VNDegen.ipa && zip -qry VNDegen.ipa Payload)
    echo "built $(pwd)/build/VNDegen.ipa"
    require_licenses ios ;;
  release)
    version=${2:?version} number=${3:?build number}
    stamp=(MARKETING_VERSION="$version" CURRENT_PROJECT_VERSION="$number")
    rm -rf build/release build/Payload build/device/Build/Products build/macrelease/Build/Products
    mkdir -p build/release build/Payload
    xcb -configuration Release -destination 'generic/platform=iOS' -derivedDataPath build/device CODE_SIGNING_ALLOWED=NO "${stamp[@]}" build
    cp -R build/device/Build/Products/Release-iphoneos/VNDegen.app build/Payload/
    (cd build && zip -qry "release/VNDegen-$version.ipa" Payload)
    xcb -configuration Release -destination 'generic/platform=macOS' -derivedDataPath build/macrelease "${stamp[@]}" build
    app=build/macrelease/Build/Products/Release/VNDegen.app
    codesign --verify --deep "$app"
    ditto -c -k --keepParent "$app" "build/release/VNDegen-$version-macOS.zip"
    ls -la build/release
    require_licenses ios mac ;;
  *) echo "unknown destination $destination" >&2; exit 2 ;;
esac
