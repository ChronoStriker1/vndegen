#!/usr/bin/env bash
# Runs on a Mac. Drives one iOS simulator that belongs to the caller.
#   SIM_NAME=vn-runtime SIM_TYPE=iPhone-Duo scripts/sim.sh boot
#   scripts/sim.sh install                     installs build/sim's VNDegen.app
#   scripts/sim.sh add-game ~/Projects/vndegen/games/"No Socks RPG"
#   scripts/sim.sh launch -autolaunch "No Socks RPG"
#   scripts/sim.sh shot /tmp/x.png
#   scripts/sim.sh log 20                      last N seconds of the app's log
# SIM_NAME keeps parallel agents on separate simulators. SIM_TYPE is a CoreSimulator device type suffix,
# such as iPhone-18-Pro (default), iPhone-Duo, or iPad-Pro-13-inch-M5-12GB.
set -euo pipefail
cd "$(dirname "$0")/.."
name=${SIM_NAME:?set SIM_NAME to a name unique to you}
type=${SIM_TYPE:-iPhone-18-Pro}
bundle=com.chronostriker1.vndegen
full="$name ($type)"

udid() { xcrun simctl list devices -j | python3 -I -c "import json,sys; n=sys.argv[1]; print(next((d['udid'] for r in json.load(sys.stdin)['devices'].values() for d in r if d['name']==n and d.get('isAvailable', True)), ''))" "$full"; }
device() {
  local id
  id=$(udid)
  [ -n "$id" ] || { echo "error: no simulator named $full, run scripts/sim.sh boot with the same SIM_NAME and SIM_TYPE" >&2; exit 1; }
  echo "$id"
}

case "${1:?command}" in
  boot)
    id=$(udid)
    if [ -z "$id" ]; then
      id=$(xcrun simctl create "$full" "com.apple.CoreSimulator.SimDeviceType.$type")
      if command -v simslim >/dev/null; then simslim on "$id" --except search >&2; fi
    fi
    xcrun simctl bootstatus "$id" -b >/dev/null
    echo "$id" ;;
  install)
    id=$(device)
    xcrun simctl install "$id" build/sim/Build/Products/Debug-iphonesimulator/VNDegen.app ;;
  add-game)
    game=${2:?game folder}
    id=$(device)
    games="$(xcrun simctl get_app_container "$id" $bundle data)/Documents/Games"
    mkdir -p "$games"
    rsync -a "${game%/}" "$games/"
    echo "$games" ;;
  launch)
    shift
    id=$(device)
    xcrun simctl terminate "$id" $bundle 2>/dev/null || true
    xcrun simctl launch "$id" $bundle "$@" ;;
  shot)
    id=$(device)
    xcrun simctl io "$id" screenshot "${2:?output png}" >/dev/null && echo "$2" ;;
  video)
    id=$(device)
    xcrun simctl io "$id" recordVideo --codec h264 --force "${2:?output mp4}" ;;
  log)
    id=$(device)
    xcrun simctl spawn "$id" log show --last "${2:-30}s" --predicate 'process == "VNDegen"' --style compact | tail -80 ;;
  *) echo "unknown command $1" >&2; exit 2 ;;
esac
