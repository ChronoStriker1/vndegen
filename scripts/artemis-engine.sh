#!/usr/bin/env bash
# Runs on a Mac. Builds the Artemis engine, art3m1s-core in Engines/Artemis/art3m1s-core, as a static library:
#   <dest>/ios/Art3m1s.xcframework   iOS device and simulator (arm64) and macOS (arm64 and x86_64), with the C header
#   <dest>/licenses/                 art3m1s-core's license and those of the crates and C libraries it builds in, one
#                                    text file each
#   scripts/artemis-engine.sh build/artemis
# The settings here are the ones Engines/Artemis/UPSTREAM.md explains: the Metal renderer without the default GL one,
# the app's deployment targets, and a clean build of a target whose deployment target changed, since lua-src's build
# script doesn't notice. Rust is pinned to the toolchain below, installed through rustup when missing. A build whose
# inputs have not changed since the last one is skipped.
set -euo pipefail
toolchain=1.99.1
targets=(aarch64-apple-ios aarch64-apple-ios-sim aarch64-apple-darwin x86_64-apple-darwin)
dest=${1:?destination folder, such as build/artemis}
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/lib/artifact-cache.sh"
. "$root/scripts/lib/rust-build.sh"
src="$root/Engines/Artemis/art3m1s-core"
mkdir -p "$dest"
dest=$(cd "$dest" && pwd)
if artifact_ready "$dest/.vndegen-engine" "$dest/ios" "$dest/licenses"; then exit 0; fi
header="$root/Packages/VNDegenKit/Sources/CArtemis/include/art3m1s_api.h"
ios_target=$(sed -n '/^ *iOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")
mac_target=$(sed -n '/^ *macOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")

key=$( (cat "$0" "$root/scripts/lib/rust-build.sh" "$root/scripts/lib/rust_notices.py" "$header"; echo "$ios_target $mac_target"; cd "$root/Engines/Artemis" &&
  find art3m1s-core licenses \( -path art3m1s-core/target -o -path art3m1s-core/tests \) -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 shasum -a 256) | artifact_key)
outputs=("$dest/ios" "$dest/licenses")
if artifact_current "$dest/.vndegen-engine" "$key" "${outputs[@]}"; then
  echo "Artemis engine is up to date in $dest"
  exit 0
fi
artifact_begin artemis "$key"
if [ -z "$artifact_stage" ]; then
  artifact_materialize artemis "$key" "$dest/.vndegen-engine" "$dest/licenses" "ios=$dest/ios"
  echo "Artemis engine copied from the artifact cache into $dest"
  exit 0
fi

rust_ensure_toolchain

start=$(date +%s)
work="$dest/.build"
mkdir -p "$work"
for target in "${targets[@]}"; do
  case $target in
    *-ios | *-ios-sim) env=(IPHONEOS_DEPLOYMENT_TARGET="$ios_target") ;;
    *) env=(MACOSX_DEPLOYMENT_TARGET="$mac_target") ;;
  esac
  # A changed deployment target needs a clean build of that target.
  if [ "$(cat "$work/$target.deployment" 2>/dev/null)" != "${env[0]}" ]; then
    rm -rf "$work/target/$target"
    echo "${env[0]}" > "$work/$target.deployment"
  fi
  (cd "$src" && env "${env[@]}" CARGO_TARGET_DIR="$work/target" rustup run "$toolchain" cargo rustc --release --locked --lib \
    --crate-type staticlib --target "$target" --no-default-features --features metal-backend)
done

lib=libart3m1s_core.a
mkdir -p "$work/mac-universal" "$work/include"
lipo -create "$work/target/aarch64-apple-darwin/release/$lib" "$work/target/x86_64-apple-darwin/release/$lib" \
  -output "$work/mac-universal/$lib"
cp -p "$header" "$work/include/"
mkdir -p "$artifact_stage/outputs/ios"
xcodebuild -create-xcframework \
  -library "$work/target/aarch64-apple-ios/release/$lib" -headers "$work/include" \
  -library "$work/target/aarch64-apple-ios-sim/release/$lib" -headers "$work/include" \
  -library "$work/mac-universal/$lib" -headers "$work/include" \
  -output "$artifact_stage/outputs/ios/Art3m1s.xcframework" >/dev/null

# Notices: each crate in the iOS build with its own license files, or, when a crate ships none, its license's text
# from Engines/Artemis/licenses under a header naming it; then the C and C++ libraries shaderc and spirv-cross build in.
(cd "$src" && rustup run "$toolchain" cargo metadata --locked --format-version 1 >"$work/metadata.json")
(cd "$src" && rustup run "$toolchain" cargo tree --locked --target aarch64-apple-ios --no-default-features --features metal-backend \
  -e normal,build --prefix none --format '{p}' >"$work/crates.txt")
PYTHONPATH="$root/scripts/lib" python3 - "$src" "$root/Engines/Artemis/licenses" "$work" "$artifact_stage/licenses" <<'PY'
import os, sys
from rust_notices import collect_crate_notices, write_notice
src, texts, work, out = sys.argv[1:]
own = open(os.path.join(src, "LICENSE")).read()
write_notice(out, "Artemis - art3m1s-core", "art3m1s-core, https://github.com/Alphaly2K/art3m1s-core. Its source, with VNDegen's "
      "changes, is Engines/Artemis/art3m1s-core in VNDegen's repository.\n\n" + own)
meta = collect_crate_notices(
    work, out, "Artemis", texts=texts, accepted=("MIT", "Zlib", "Apache-2.0"), own_source=src,
)
registry = {p["name"]: os.path.dirname(p["manifest_path"]) for p in meta["packages"]}
bundled = {
    "shaderc": ["build/shaderc/LICENSE"],
    "glslang": ["build/glslang/LICENSE.txt"],
    "SPIRV-Tools": ["build/spirv-tools/LICENSE"],
    "SPIRV-Headers": ["build/spirv-headers/LICENSE"],
}
for name, paths in bundled.items():
    write_notice(out, f"Artemis - {name} (in shaderc)", "\n\n".join(open(os.path.join(registry["shaderc-sys"], p)).read() for p in paths))
cross = os.path.join(registry["spirv-cross-sys"], "native/SPIRV-Cross")
extra = sorted(os.listdir(os.path.join(cross, "LICENSES")))
write_notice(out, "Artemis - SPIRV-Cross", open(os.path.join(cross, "LICENSE")).read() + "".join(
    "\n\n" + open(os.path.join(cross, "LICENSES", f)).read() for f in extra))
print(f"{len(os.listdir(out))} notices")
PY
artifact_commit artemis "$key"
artifact_materialize artemis "$key" "$dest/.vndegen-engine" "$dest/licenses" "ios=$dest/ios"
echo "Artemis engine built in $dest in $(($(date +%s) - start)) s"
