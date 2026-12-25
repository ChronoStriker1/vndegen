#!/usr/bin/env bash

rust_installed() {
  local installed target
  installed=$(rustup toolchain list)
  grep -q "^$toolchain" <<<"$installed" || return 1
  installed=$(rustup +"$toolchain" target list --installed)
  for target in "${targets[@]}"; do
    grep -qx "$target" <<<"$installed" || return 1
  done
}

rust_ensure_toolchain() {
  PATH="/opt/homebrew/opt/rustup/bin:$HOME/.cargo/bin:$PATH"
  command -v rustup >/dev/null || { echo "error: install rustup (brew install rustup)" >&2; exit 1; }
  if ! rust_installed; then
    local installed target
    mkdir -p "$HOME/Library/Caches/VNDegen"
    exec 8>"$HOME/Library/Caches/VNDegen/rustup.lock"
    lockf 8
    installed=$(rustup toolchain list)
    grep -q "^$toolchain" <<<"$installed" || rustup toolchain install "$toolchain" --profile minimal
    installed=$(rustup +"$toolchain" target list --installed)
    for target in "${targets[@]}"; do
      grep -qx "$target" <<<"$installed" || rustup +"$toolchain" target add "$target"
    done
    exec 8>&-
  fi
}

rust_framework_plist() {
  local fw=$1 platform=$2 minimum=""
  [ "$platform" = MacOSX ] || minimum="<key>MinimumOSVersion</key><string>$ios_target</string>"
  cat <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleDevelopmentRegion</key><string>en</string>
<key>CFBundleExecutable</key><string>$fw</string>
<key>CFBundleIdentifier</key><string>com.chronostriker1.vndegen.$fw</string>
<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
<key>CFBundleName</key><string>$fw</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>$platform</string></array>
$minimum
</dict></plist>
EOF
}

rust_build_cdylib_xcframework() {
  local fw=$1 lib=$2
  shift 2
  local target env install_name slice platform framework link
  local frameworks="$work/frameworks"
  mkdir -p "$work"
  for target in "${targets[@]}"; do
    case $target in
      *-ios | *-ios-sim)
        env=(IPHONEOS_DEPLOYMENT_TARGET="$ios_target")
        install_name="@rpath/$fw.framework/$fw" ;;
      *)
        env=(MACOSX_DEPLOYMENT_TARGET="$mac_target")
        install_name="@rpath/$fw.framework/Versions/A/$fw" ;;
    esac
    if [ "$(cat "$work/$target.deployment" 2>/dev/null)" != "${env[0]}" ]; then
      rm -rf "$work/target/$target"
      echo "${env[0]}" > "$work/$target.deployment"
    fi
    (cd "$src" && env "${env[@]}" CARGO_TARGET_DIR="$work/target" rustup run "$toolchain" cargo rustc "$@" \
      --lib --crate-type cdylib --target "$target" -- -C link-arg=-Wl,-install_name,"$install_name")
  done

  rm -rf "$frameworks"
  for slice in aarch64-apple-ios:iPhoneOS aarch64-apple-ios-sim:iPhoneSimulator; do
    target=${slice%%:*} platform=${slice#*:}
    framework="$frameworks/$target/$fw.framework"
    mkdir -p "$framework/Headers"
    cp -p "$work/target/$target/release/$lib" "$framework/$fw"
    cp -p "$header" "$framework/Headers/"
    rust_framework_plist "$fw" "$platform" > "$framework/Info.plist"
  done
  framework="$frameworks/macos/$fw.framework"
  mkdir -p "$framework/Versions/A/Headers" "$framework/Versions/A/Resources"
  lipo -create "$work/target/aarch64-apple-darwin/release/$lib" "$work/target/x86_64-apple-darwin/release/$lib" \
    -output "$framework/Versions/A/$fw"
  cp -p "$header" "$framework/Versions/A/Headers/"
  rust_framework_plist "$fw" MacOSX > "$framework/Versions/A/Resources/Info.plist"
  ln -s A "$framework/Versions/Current"
  for link in "$fw" Headers Resources; do ln -s "Versions/Current/$link" "$framework/$link"; done

  xcodebuild -create-xcframework -framework "$frameworks/aarch64-apple-ios/$fw.framework" \
    -framework "$frameworks/aarch64-apple-ios-sim/$fw.framework" -framework "$framework" \
    -output "$artifact_stage/outputs/$fw.xcframework" >/dev/null
}
