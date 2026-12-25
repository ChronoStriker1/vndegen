#!/usr/bin/env bash
# Runs on a Mac. Builds the ANIM engine's E-mote library, eluna behind VNDegen's C interface in Engines/ANIM/vnemote,
# as a dynamic framework:
#   <dest>/VNEmote.xcframework   iOS device and simulator (arm64) and macOS (arm64 and x86_64)
#   <dest>/licenses/             eluna's license and those of the crates it builds in, one text file each
#   scripts/anim-emote.sh build/anim
# A framework rather than a static library, as scripts/siglus-engine.sh explains: a second Rust static library beside
# the Artemis engine's would define the same symbols twice. The crates come from Engines/ANIM/vendor, so the build
# never fetches. Rust is pinned to the toolchain below, installed through rustup when missing. A build whose inputs
# have not changed since the last one is skipped.
set -euo pipefail
toolchain=1.99.1
targets=(aarch64-apple-ios aarch64-apple-ios-sim aarch64-apple-darwin x86_64-apple-darwin)
dest=${1:?destination folder, such as build/anim}
root=$(cd "$(dirname "$0")/.." && pwd)
. "$root/scripts/lib/artifact-cache.sh"
. "$root/scripts/lib/rust-build.sh"
engine="$root/Engines/ANIM"
src="$engine/vnemote"
header="$root/Packages/VNDegenKit/Sources/CANIM/include/vnemote.h"
mkdir -p "$dest"
dest=$(cd "$dest" && pwd)
if artifact_ready "$dest/.vndegen-engine" "$dest/VNEmote.xcframework" "$dest/licenses"; then exit 0; fi
ios_target=$(sed -n '/^ *iOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")
mac_target=$(sed -n '/^ *macOS: *"\([0-9.]*\)".*/{s//\1/p;q;}' "$root/project.yml")

key=$( (cat "$0" "$root/scripts/lib/rust-build.sh" "$header"; echo "$ios_target $mac_target"; cd "$engine" &&
  find vnemote third_party vendor -name target -prune -o -type f -print0 |
  LC_ALL=C sort -z | xargs -0 shasum -a 256) | artifact_key)
outputs=("$dest/VNEmote.xcframework" "$dest/licenses")
if artifact_current "$dest/.vndegen-engine" "$key" "${outputs[@]}"; then
  echo "E-mote library is up to date in $dest"
  exit 0
fi
artifact_begin anim "$key"
if [ -z "$artifact_stage" ]; then
  artifact_materialize anim "$key" "$dest/.vndegen-engine" "$dest/licenses" "VNEmote.xcframework=$dest/VNEmote.xcframework"
  echo "E-mote library copied from the artifact cache into $dest"
  exit 0
fi

rust_ensure_toolchain

start=$(date +%s)
work="$dest/.build"
rust_build_cdylib_xcframework VNEmote libvnemote.dylib --release --offline --locked

# Notices: eluna's licenses, then each crate in the iOS build with its own license files.
(cd "$src" && rustup run "$toolchain" cargo metadata --offline --locked --format-version 1 >"$work/metadata.json")
(cd "$src" && rustup run "$toolchain" cargo tree --offline --locked --target aarch64-apple-ios -e normal,build \
  --prefix none --format '{p}' >"$work/crates.txt")
python3 - "$engine" "$work" "$artifact_stage/licenses" <<'PY'
import json, os, re, sys
engine, work, out = sys.argv[1:]
eluna = os.path.join(engine, "third_party", "eluna_rs")
meta = json.load(open(os.path.join(work, "metadata.json")))
packages = {(p["name"], p["version"]): p for p in meta["packages"]}
license_file = re.compile(r"(?i)^(licen[cs]e|copying|notice|unlicense|copyright)")
def write(name, text):
    with open(os.path.join(out, name + ".txt"), "w") as f:
        f.write(text)
write("ANIM E-mote - eluna", "eluna, https://github.com/xmoezzz/eluna. Its library's source is "
      "Engines/ANIM/third_party/eluna_rs in VNDegen's repository.\n\n" + open(os.path.join(eluna, "LICENSE-MPL-2.0")).read())
write("ANIM E-mote - eluna player", "The ANIM runtime's E-mote drawing follows eluna's player, "
      "https://github.com/xmoezzz/eluna, under the MIT license.\n\n" + open(os.path.join(eluna, "LICENSE-MIT.txt")).read())
missing = []
seen = set()
for line in open(os.path.join(work, "crates.txt")):
    parts = line.split()
    if len(parts) < 2 or (parts[0], parts[1]) in seen:
        continue
    seen.add((parts[0], parts[1]))
    package = packages[(parts[0], parts[1].lstrip("v"))]
    folder = os.path.dirname(os.path.realpath(package["manifest_path"]))
    if not folder.startswith(os.path.join(os.path.realpath(engine), "vendor") + os.sep):
        continue
    files = sorted(f for f in os.listdir(folder) if license_file.match(f) and os.path.isfile(os.path.join(folder, f)))
    title = f"{package['name']} {package['version']}"
    if not files:
        missing.append(title)
        continue
    header = f"{title}, {package.get('repository') or package.get('homepage') or 'crates.io'}\n"
    body = "\n\n".join(open(os.path.join(folder, f), errors="replace").read() for f in files)
    write(f"ANIM E-mote - {title}", header + "\n" + body)
if missing:
    sys.exit("error: no license text for " + ", ".join(missing))
print(f"{len(os.listdir(out))} notices")
PY
artifact_commit anim "$key"
artifact_materialize anim "$key" "$dest/.vndegen-engine" "$dest/licenses" "VNEmote.xcframework=$dest/VNEmote.xcframework"
echo "E-mote library built in $dest in $(($(date +%s) - start)) s"
