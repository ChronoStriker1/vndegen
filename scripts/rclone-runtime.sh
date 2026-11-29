#!/usr/bin/env bash
#   scripts/rclone-runtime.sh
set -euo pipefail
self=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
cd "$(dirname "$0")/.."
. scripts/lib/artifact-cache.sh
src=Packages/VNDegenKit/Rclone
out=Packages/VNDegenKit/build/CRclone.xcframework
licenses=build/rclone/licenses
# go.mod and go.sum pin every module, and rclone.go's imports pick which ones link, so these decide the notices too.
key=$( { cat "$self"; go version; cd "$src" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256; } | artifact_key)
targets=(ios/arm64 darwin/arm64 darwin/amd64)
if artifact_current "$out/.vndegen-runtime" "$key" "$licenses"; then exit 0; fi
artifact_begin rclone "$key"
if [ -z "$artifact_stage" ]; then
  artifact_materialize rclone "$key" "$out/.vndegen-runtime" "$licenses" "CRclone.xcframework=$out"
  exit 0
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

build() { # <name> <GOOS> <GOARCH> <sdk> <clang target>
  local sdk
  sdk=$(xcrun --sdk "$4" --show-sdk-path)
  (cd "$src" && CGO_ENABLED=1 GOOS=$2 GOARCH=$3 CC="$(xcrun --sdk "$4" -f clang) -isysroot $sdk -target $5" \
    go build -trimpath -ldflags='-s -w' -buildmode=c-archive -o "$work/$1/librclone.a" .)
}

build_framework() {
  echo "rclone -> $out"
  build ios ios arm64 iphoneos arm64-apple-ios18.0
  build sim ios arm64 iphonesimulator arm64-apple-ios18.0-simulator
  build mac-arm64 darwin arm64 macosx arm64-apple-macos15.0
  build mac-x86_64 darwin amd64 macosx x86_64-apple-macos15.0
  mkdir -p "$work/mac"
  lipo -create "$work/mac-arm64/librclone.a" "$work/mac-x86_64/librclone.a" -output "$work/mac/librclone.a"
  xcodebuild -create-xcframework -output "$artifact_stage/outputs/CRclone.xcframework" \
    -library "$work/ios/librclone.a" -headers "$src/include" \
    -library "$work/sim/librclone.a" -headers "$src/include" \
    -library "$work/mac/librclone.a" -headers "$src/include" >/dev/null
}

# A module links when the build compiles one of its packages, which go list -deps reports for each target with the
# build's own settings. The notices cover the union over every target in the framework.
write_licenses() {
  echo "rclone notices -> $licenses"
  local target module version dir file files name goroot notices="$artifact_stage/licenses"
  for target in "${targets[@]}"; do
    (cd "$src" && CGO_ENABLED=1 GOOS=${target%/*} GOARCH=${target#*/} \
      go list -deps -f '{{with .Module}}{{if not .Main}}{{.Path}}|{{.Version}}|{{.Dir}}|{{with .Replace}}{{if not .Version}}local{{end}}{{end}}{{end}}{{end}}' .)
  done | sort -u | grep -v '|local$' | sed 's/|$//' > "$work/modules"
  [ -s "$work/modules" ] || { echo "go list found no modules in $src" >&2; exit 1; }
  while IFS='|' read -r module version dir; do
    files=()
    for file in "$dir"/*; do
      case "$(basename "$file" | tr '[:upper:]' '[:lower:]')" in
        licen[cs]e*|copying*|notice*|patents*|unlicense*) if [ -f "$file" ]; then files+=("$file"); fi ;;
      esac
    done
    [ ${#files[@]} -gt 0 ] || { echo "Go module $module $version has no license file in $dir" >&2; exit 1; }
    if [ "$module" = github.com/rclone/rclone ]; then name=rclone; else name="rclone - ${module//\//-}"; fi
    {
      echo "$module $version"
      for file in "${files[@]}"; do printf '\n\n-------- %s --------\n\n' "$(basename "$file")"; cat "$file"; done
    } > "$notices/$name.txt"
  done < "$work/modules"
  # Homebrew moves Go's LICENSE out of GOROOT into the folder above it.
  goroot=$(go env GOROOT)
  file=$goroot/LICENSE
  [ -f "$file" ] || file=$goroot/../LICENSE
  [ -f "$file" ] || { echo "no LICENSE in or beside $goroot" >&2; exit 1; }
  {
    echo "The Go standard library and runtime, $(go env GOVERSION)"
    printf '\n\n-------- LICENSE --------\n\n'; cat "$file"
    if [ -f "$goroot/PATENTS" ]; then printf '\n\n-------- PATENTS --------\n\n'; cat "$goroot/PATENTS"; fi
  } > "$notices/rclone - Go standard library.txt"
}

build_framework
write_licenses
artifact_commit rclone "$key"
artifact_materialize rclone "$key" "$out/.vndegen-runtime" "$licenses" "CRclone.xcframework=$out"
