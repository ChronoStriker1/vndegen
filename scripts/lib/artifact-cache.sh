#!/usr/bin/env bash
artifact_cache_root=${VNDEGEN_ARTIFACT_CACHE:-$HOME/Library/Caches/VNDegen/artifacts}
artifact_stage=

artifact_key() {
  {
    cat &&
      xcrun --sdk iphoneos --show-sdk-version &&
      xcrun --sdk macosx --show-sdk-version &&
      clang --version | sed -n 1p
  } | shasum -a 256 | cut -c1-32
}

artifact_exists() {
  local path
  for path in "$@"; do
    [ -e "$path" ] || return 1
  done
}

artifact_ready() {
  [ "${VNDEGEN_ENGINES_READY:-}" = 1 ] && artifact_exists "$@"
}

artifact_current() {
  local stamp=$1 key=$2
  shift 2
  [ "$(cat "$stamp" 2>/dev/null)" = "$key" ] && artifact_exists "$@"
}

artifact_install() {
  local from=$1 to=$2
  local stage="$to.stage.$$" old="$to.old.$$"
  rm -rf "$stage" "$old"
  mkdir -p "$(dirname "$to")"
  cp -cRp "$from" "$stage" 2>/dev/null || { rm -rf "$stage"; cp -Rp "$from" "$stage"; }
  if [ -e "$to" ] || [ -L "$to" ]; then mv "$to" "$old"; fi
  mv "$stage" "$to"
  rm -rf "$old"
}

artifact_unpack() {
  local folder=$1 key=$2 stamp=$3 licenses=$4 pair
  shift 4
  for pair in "$@"; do
    artifact_install "$folder/outputs/${pair%%=*}" "${pair#*=}"
  done
  if [ -n "$licenses" ]; then artifact_install "$folder/licenses" "$licenses"; fi
  mkdir -p "$(dirname "$stamp")"
  echo "$key" > "$stamp"
}

artifact_materialize() {
  local component=$1
  shift
  artifact_unpack "$artifact_cache_root/$component/$1" "$@"
}

artifact_begin() {
  local entry="$artifact_cache_root/$1/$2"
  artifact_stage=
  if [ -f "$entry/.ready" ]; then return 0; fi
  mkdir -p "$artifact_cache_root/$1"
  exec 7>"$entry.lock"
  lockf 7
  if [ -f "$entry/.ready" ]; then
    exec 7>&-
    return 0
  fi
  rm -rf "$entry" "$entry".part.*
  artifact_stage="$entry.part.$$"
  mkdir -p "$artifact_stage/outputs" "$artifact_stage/licenses"
}

artifact_commit() {
  touch "$artifact_stage/.ready"
  mv "$artifact_stage" "$artifact_cache_root/$1/$2"
  exec 7>&-
  artifact_stage=
}

artifact_begin_uncached() {
  artifact_stage=$(mktemp -d "${TMPDIR:-/tmp}/vndegen-artifact.XXXXXX")
  mkdir -p "$artifact_stage/outputs" "$artifact_stage/licenses"
}

artifact_commit_uncached() {
  artifact_unpack "$artifact_stage" "$@"
  rm -rf "$artifact_stage"
  artifact_stage=
}

artifact_fetch() {
  local file=$1 sum=$2 url=$3 lock=${4:-$1.lock}
  local hash=(shasum -a 256)
  command -v shasum >/dev/null || hash=(sha256sum)
  mkdir -p "$(dirname "$file")" "$(dirname "$lock")"
  exec 8>"$lock"
  if command -v lockf >/dev/null; then lockf 8; else flock 8; fi
  if ! echo "$sum  $file" | "${hash[@]}" -c --status >/dev/null 2>&1; then
    curl -fsSL "$url" -o "$file.part"
    echo "$sum  $file.part" | "${hash[@]}" -c --status >/dev/null 2>&1 || {
      echo "error: $(basename "$file") checksum mismatch" >&2
      exec 8>&-
      exit 1
    }
    mv "$file.part" "$file"
  fi
  exec 8>&-
}
