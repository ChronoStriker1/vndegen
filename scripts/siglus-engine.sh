#!/usr/bin/env bash
# Runs on a Mac. Builds the SiglusEngine and RealLive engine, siglus_rs in Engines/Siglus/siglus_rs behind VNDegen's
# C interface in Engines/Siglus/vnsiglus, as a dynamic framework:
#   <dest>/VNSiglus.xcframework   iOS device and simulator (arm64) and macOS (arm64 and x86_64)
#   <dest>/licenses/              siglus_rs's license and those of the crates it builds in, one text file each
#   scripts/siglus-engine.sh build/siglus
# A framework rather than a static library keeps its copy of Rust's standard library to itself: a second Rust static
# library beside the Artemis engine's would define the same symbols twice. The settings are the ones
# Engines/Siglus/UPSTREAM.md explains. Rust is pinned to the toolchain below, installed through rustup when missing. A
# build whose inputs have not changed since the last one is skipped.
set -euo pipefail
toolchain=1.99.1
targets=(aarch64-apple-ios aarch64-apple-ios-sim aarch64-apple-darwin x86_64-apple-darwin)
dest=${1:?destination folder, such as build/siglus}
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/lib/artifact-cache.sh"
. "$root/scripts/lib/rust-build.sh"
engines="$root/Engines/Siglus"
src="$engines/siglus_rs"
header="$root/Packages/VNDegenKit/Sources/CSiglus/include/vnsiglus.h"
mkdir -p "$dest"
dest=$(cd "$dest" && pwd)
if artifact_ready "$dest/.vndegen-engine" "$dest/VNSiglus.xcframework" "$dest/licenses"; then exit 0; fi
ios_target=$(sed -n '/^ *iOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")
mac_target=$(sed -n '/^ *macOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")

key=$( (cat "$0" "$root/scripts/lib/rust-build.sh" "$root/scripts/lib/rust_notices.py" "$header"; echo "$ios_target $mac_target"; cd "$engines" &&
  find siglus_rs vnsiglus wmv_stub licenses -name target -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 shasum -a 256) | artifact_key)
outputs=("$dest/VNSiglus.xcframework" "$dest/licenses")
if artifact_current "$dest/.vndegen-engine" "$key" "${outputs[@]}"; then
  echo "SiglusEngine and RealLive engine is up to date in $dest"
  exit 0
fi
artifact_begin siglus "$key"
if [ -z "$artifact_stage" ]; then
  artifact_materialize siglus "$key" "$dest/.vndegen-engine" "$dest/licenses" "VNSiglus.xcframework=$dest/VNSiglus.xcframework"
  echo "SiglusEngine and RealLive engine copied from the artifact cache into $dest"
  exit 0
fi

rust_ensure_toolchain

start=$(date +%s)
work="$dest/.build"
rust_build_cdylib_xcframework VNSiglus libvnsiglus.dylib --release --locked -p vnsiglus --features reallive

# Notices: siglus_rs's license, then each crate in the iOS build with its own license files, or, when a crate ships
# none, its license's text from Engines/Siglus/licenses under a header naming it. siglus_rs's own crates are under its
# license, and theora-rs, a rewrite of libtheora, carries libtheora's too.
(cd "$src" && rustup run "$toolchain" cargo metadata --locked --format-version 1 >"$work/metadata.json")
(cd "$src" && rustup run "$toolchain" cargo tree --locked -p vnsiglus --features reallive --target aarch64-apple-ios -e normal,build \
  --prefix none --format '{p}' >"$work/crates.txt")
PYTHONPATH="$root/scripts/lib" python3 - "$engines" "$work" "$artifact_stage/licenses" <<'PY'
import os, sys
from rust_notices import collect_crate_notices, write_notice
engines, work, out = sys.argv[1:]
src = os.path.join(engines, "siglus_rs")
texts = os.path.join(engines, "licenses")
write_notice(out, "SiglusEngine and RealLive - siglus_rs", "siglus_rs, https://github.com/xmoezzz/siglus_rs. Its source, with "
      "VNDegen's changes, is Engines/Siglus/siglus_rs in VNDegen's repository.\n\n"
      + open(os.path.join(src, "LICENSE-MPL-2.0")).read())
write_notice(out, "SiglusEngine and RealLive - libtheora", "theora-rs in siglus_rs is a rewrite of libtheora 1.2.0, "
      "https://gitlab.xiph.org/xiph/theora.\n\n" + open(os.path.join(texts, "libtheora.txt")).read())
collect_crate_notices(
    work, out, "SiglusEngine and RealLive", texts=texts,
    accepted=("MIT", "Zlib", "Apache-2.0", "MPL-2.0", "CC0-1.0"), exclude_prefix=engines,
)
print(f"{len(os.listdir(out))} notices")
PY
artifact_commit siglus "$key"
artifact_materialize siglus "$key" "$dest/.vndegen-engine" "$dest/licenses" "VNSiglus.xcframework=$dest/VNSiglus.xcframework"
echo "SiglusEngine and RealLive engine built in $dest in $(($(date +%s) - start)) s"
