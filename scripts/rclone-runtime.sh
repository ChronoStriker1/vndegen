#!/usr/bin/env bash
#   scripts/rclone-runtime.sh
set -euo pipefail
self=$(cd "$(dirname "$0")" && pwd)/$(basename "$0")
cd "$(dirname "$0")/.."
. scripts/lib/artifact-cache.sh
src=Packages/VNDegenKit/Rclone
out=Packages/VNDegenKit/build/VNGo.xcframework
licenses=build/rclone/licenses
# go.mod and go.sum pin every module, and rclone.go's imports pick which ones link, so these decide the notices too.
scripts/doubletake-source.sh
doubletake=Packages/VNDegenKit/build/doubletake
key=$( { cat "$self" "$doubletake/.stamp"; go version; cd "$src" && find . -type f -print0 | LC_ALL=C sort -z | xargs -0 shasum -a 256; } | artifact_key)
targets=(ios/arm64 darwin/arm64 darwin/amd64)
if artifact_current "$out/.vndegen-runtime" "$key" "$licenses"; then exit 0; fi
artifact_begin rclone "$key"
if [ -z "$artifact_stage" ]; then
  artifact_materialize rclone "$key" "$out/.vndegen-runtime" "$licenses" "VNGo.xcframework=$out"
  exit 0
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

build() { # <name> <GOOS> <GOARCH> <sdk> <clang target>
  local sdk
  sdk=$(xcrun --sdk "$4" --show-sdk-path)
  (cd "$src" && CGO_ENABLED=1 GOOS=$2 GOARCH=$3 CC="$(xcrun --sdk "$4" -f clang) -isysroot $sdk -target $5" \
    go build -trimpath -ldflags='-s -w' -buildmode=c-archive -o "$work/$1/librclone.a" .)
  xcrun --sdk "$4" clang -isysroot "$sdk" -target "$5" -dynamiclib -o "$work/$1/VNGo" -install_name "$6" \
    -Wl,-force_load,"$work/$1/librclone.a" -exported_symbols_list "$work/exports" \
    -framework CoreFoundation -framework Security -framework AudioToolbox -lresolv
}

framework() { # <name> <platform>
  local framework=$work/$1/VNGo.framework contents resources item
  contents=$framework resources=$framework
  if [ "$2" = MacOSX ]; then
    contents=$framework/Versions/A resources=$contents/Resources
    mkdir -p "$resources"
    ln -s A "$framework/Versions/Current"
    for item in VNGo Headers Modules Resources; do ln -s "Versions/Current/$item" "$framework/$item"; done
  fi
  mkdir -p "$contents/Headers" "$contents/Modules"
  cp "$work/$1/VNGo" "$contents/VNGo"
  cp "$src"/include/*.h "$contents/Headers/"
  cp "$src/include/module.modulemap" "$contents/Modules/"
  sed "s/@PLATFORM@/$2/" "$src/Info.plist" > "$resources/Info.plist"
  if [ "$2" = MacOSX ]; then
    plutil -remove MinimumOSVersion "$resources/Info.plist"
    plutil -insert LSMinimumSystemVersion -string 15.0 "$resources/Info.plist"
  fi
}

build_framework() {
  echo "rclone -> $out"
  sed -n 's|^//export |_|p' "$src"/*.go > "$work/exports"
  local ios='@rpath/VNGo.framework/VNGo' mac='@rpath/VNGo.framework/Versions/A/VNGo'
  build ios ios arm64 iphoneos arm64-apple-ios18.0 "$ios"
  build sim ios arm64 iphonesimulator arm64-apple-ios18.0-simulator "$ios"
  build mac-arm64 darwin arm64 macosx arm64-apple-macos15.0 "$mac"
  build mac-x86_64 darwin amd64 macosx x86_64-apple-macos15.0 "$mac"
  mkdir -p "$work/mac"
  lipo -create "$work/mac-arm64/VNGo" "$work/mac-x86_64/VNGo" -output "$work/mac/VNGo"
  framework ios iPhoneOS
  framework sim iPhoneSimulator
  framework mac MacOSX
  xcodebuild -create-xcframework -output "$artifact_stage/outputs/VNGo.xcframework" \
    -framework "$work/ios/VNGo.framework" -framework "$work/sim/VNGo.framework" \
    -framework "$work/mac/VNGo.framework" >/dev/null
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
  {
    echo "doubletake, VNDegen's AirPlay sender: https://github.com/omarroth/doubletake at commit $(sed -n 's/^commit=//p' scripts/doubletake-source.sh)"
    echo "VNDegen adds the files in Packages/VNDegenKit/Rclone/doubletake and leaves out the parts it doesn't use."
    for file in LICENSE COPYING.GPL; do printf '\n\n-------- %s --------\n\n' "$file"; cat "$doubletake/$file"; done
  } > "$notices/doubletake.txt"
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
artifact_materialize rclone "$key" "$out/.vndegen-runtime" "$licenses" "VNGo.xcframework=$out"
