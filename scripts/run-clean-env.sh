#!/usr/bin/env bash
set -euo pipefail
forward=()
for name in DEVELOPER_DIR TMPDIR CARGO_HOME RUSTUP_HOME VNDEGEN_ENGINES_READY VNDEGEN_ARTIFACT_CACHE VNDEGEN_GODOT_SLICES VNDEGEN_GODOT_MAJORS VNDEGEN_GODOT_CACHE VNDEGEN_GODOT_JOBS VNDEGEN_KIRIKIRI_CACHE; do
  if [ -n "${!name:-}" ]; then forward+=("$name=${!name}"); fi
done
exec env -i HOME="$HOME" PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" \
  ${forward[@]+"${forward[@]}"} "$@"
