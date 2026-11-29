#!/usr/bin/env bash
# Runs on a Mac. Mounts a case-sensitive APFS volume, as iPhones and iPads have, for the package tests and the case check:
#   scripts/case-volume.sh attach <image> <mount point>   makes <image>, a sparse disk image, if it is missing, and mounts it
#   scripts/case-volume.sh detach <mount point>
# The volume shows in no Finder window. A sparse image grows as files are written, up to 64 GB.
set -euo pipefail
case "${1:?attach, detach, or release}" in
  attach)
    image=${2:?image, such as build/case-sensitive.sparseimage} mount=${3:?mount point}
    if [ ! -f "$image" ]; then
      mkdir -p "$(dirname "$image")"
      part="${image%.sparseimage}.part.$$"
      rm -f "$part.sparseimage"
      hdiutil create -quiet -type SPARSE -size 64g -fs "Case-sensitive APFS" -volname VNDegenCase "$part"
      mv "$part.sparseimage" "$image"
    fi
    mkdir -p "$mount"
    hdiutil attach -quiet -nobrowse -owners on -mountpoint "$mount" "$image" ;;
  detach)
    mount=${2:?mount point}
    hdiutil detach -quiet "$mount" 2>/dev/null || hdiutil detach -quiet -force "$mount" ;;
  release)
    image=${2:?image}
    [ -f "$image" ] || exit 0
    hdiutil info -plist | python3 -I -c '
import os, plistlib, sys
image = os.path.realpath(sys.argv[1])
for attached in plistlib.loads(sys.stdin.buffer.read()).get("images", []):
    if os.path.realpath(attached.get("image-path", "")) == image:
        print(min((entity["dev-entry"] for entity in attached["system-entities"]), key=len))
' "$image" | while read -r device; do
      hdiutil detach -quiet "$device" 2>/dev/null || hdiutil detach -quiet -force "$device"
    done ;;
  *) echo "unknown command $1" >&2; exit 2 ;;
esac
