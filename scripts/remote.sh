#!/usr/bin/env bash
# Syncs this checkout to a Mac and runs a command there from the synced copy.
#   scripts/remote.sh scripts/build.sh ios-sim
#   VNDEGEN_MAC=other-mac.local scripts/remote.sh scripts/build.sh mac
# The default Mac comes from ~/.config/vndegen/mac-host.
# Each checkout (worktree) syncs to its own folder, ~/Projects/vndegen/build/<checkout name>, so parallel agents never share one.
# Keep any other VNDegen files on the Mac under ~/Projects/vndegen too, such as games/ and work/<thread>/, never loose in the home folder.
set -euo pipefail
[ $# -ge 1 ] || { echo "usage: scripts/remote.sh <command> [arguments]" >&2; exit 2; }
host=${VNDEGEN_MAC:-$(cat ~/.config/vndegen/mac-host 2>/dev/null || true)}
[ -n "$host" ] || { echo "set VNDEGEN_MAC or write the Mac's hostname to ~/.config/vndegen/mac-host" >&2; exit 2; }
root=$(git rev-parse --show-toplevel)
name=${VNDEGEN_REMOTE_NAME:-$(basename "$root")}
case "$name" in
  "" | . | .. | *[!A-Za-z0-9._-]*) echo "error: the checkout name '$name' may hold only letters, digits, dots, dashes, and underscores" >&2; exit 2 ;;
esac
target="${VNDEGEN_MAC_USER:-chronostriker1}@$host"
dest="Projects/vndegen/build/$name"
options=(-o BatchMode=yes -o ControlMaster=auto -o "ControlPath=~/.ssh/cm-vndegen-%r@%h:%p" -o ControlPersist=120)
ssh "${options[@]}" "$target" "mkdir -p ~/'$dest'"
rsync -a --delete -e "ssh ${options[*]}" --include '/Engines/Shared/third_party/libvpx/build/***' --exclude .git --exclude build --exclude '*.xcodeproj' --exclude .audit \
  --exclude .build --exclude .swiftpm --exclude /App/Info.plist --exclude /Engines/Artemis/art3m1s-core/target \
  --exclude /Engines/Siglus/siglus_rs/target --exclude '/Engines/ANIM/**/target' "$root/" "$target:$dest/"
if [ $# -eq 1 ]; then command=$1; else command=$(printf '%q ' "$@"); fi
ssh "${options[@]}" "$target" "export PATH=/opt/homebrew/bin:\$PATH; cd ~/'$dest' && $command"
