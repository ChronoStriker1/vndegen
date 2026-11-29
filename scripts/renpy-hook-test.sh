#!/usr/bin/env bash
# Runs on a Mac. Checks these things zz_vndegen.rpy and launcher.py do, on both bundled runtimes, with a small Ren'Py
# project written to a temporary folder:
# - SIGTERM, which VNDegen sends when the player quits from the hub or quits VNDegen, quits the game without Ren'Py's
#   quit prompt, after an autosave and with the persistent data written;
# - a stick direction remapped to a key releases that key when the stick reverses straight to the other direction;
# - a button remapped to another Xbox button gets that button's Ren'Py bindings, and View keeps Ren'Py's own;
# - random.randrange takes a whole-number float, as Python 2 and 3.9 did and 3.12 doesn't;
# - os.startfile, which only Windows has, can be named and called, and does nothing.
# It also checks launcher.py's filecase.py: the project sits on a case-sensitive APFS disk image, in a Game/ folder, and
# the game reads and writes files in another case than they have on disk.
#   scripts/renpy-hook-test.sh [--keep]
# --keep leaves the project, logs, and screenshots in the temporary folder and prints its path.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/renpy-runtime.sh build/renpy >&2
work=$(mktemp -d)
if [ "${1:-}" != --keep ]; then
  trap 'scripts/case-volume.sh detach "$work/case" 2>/dev/null || true; rm -rf "$work"' EXIT
fi
scripts/case-volume.sh attach "$work/case.sparseimage" "$work/case"
if [ "${1:-}" = --keep ]; then
  echo "output in $work, on a disk image mounted at $work/case"
fi

base="$work/case/game"
mkdir -p "$base/Game/Images"
printf data > "$base/Game/Images/Data.TXT"
cat > "$base/Game/case.rpy" <<'EOF'
# Runs after Ren'Py indexed the game's files, so Runtime.txt is new to its loader.
init python:
    import os

    def hooktest_case():
        gamedir = config.gamedir
        results = [os.path.basename(gamedir) == "Game"]
        with open(os.path.join(gamedir, "images", "data.txt")) as f:
            results.append(f.read() == "data")
        results.append(renpy.loadable("IMAGES/DATA.txt"))
        with open(os.path.join(gamedir, "IMAGES", "Runtime.txt"), "w") as f:
            f.write("runtime")
        results.append(sorted(os.listdir(os.path.join(gamedir, "images"))) == ["Data.TXT", "Runtime.txt"])
        results.append(renpy.file("images/RUNTIME.TXT").read() == b"runtime")
        with open(os.path.join(os.environ["VNDEGEN_DATA"], "case.txt"), "w") as f:
            f.write("%r\n" % (all(results) or results,))

    hooktest_case()
EOF
cat > "$base/Game/script.rpy" <<'EOF'
init python:
    import os
    import pygame

    # Records the keys the hook posts.
    hooktest_post = pygame.event.post

    def hooktest_record(ev):
        if ev.type in (pygame.KEYDOWN, pygame.KEYUP):
            with open(os.path.join(os.environ["VNDEGEN_DATA"], "keys.txt"), "a") as f:
                name = {pygame.K_w: "w", pygame.K_s: "s"}.get(ev.key, str(ev.key))
                f.write("%s %s\n" % ("down" if ev.type == pygame.KEYDOWN else "up", name))
        hooktest_post(ev)

    pygame.event.post = hooktest_record

# The quit prompt a real game's screens.rpy defines.
screen confirm(message, yes_action, no_action):
    modal True
    vbox:
        text message
        textbutton "Yes" action yes_action
        textbutton "No" action no_action

label main_menu:
    return

label start:
    $ open(os.path.join(os.environ["VNDEGEN_DATA"], "randrange.txt"), "w").write("%r\n" % (renpy.random.Random(1).randrange(1081.0) < 1081 and __import__("random").randrange(1081.0) < 1081,))
    $ open(os.path.join(os.environ["VNDEGEN_DATA"], "startfile.txt"), "w").write("%r\n" % (os.startfile(".") is None,))
    $ bindings = config.pad_bindings
    $ open(os.path.join(os.environ["VNDEGEN_DATA"], "bindings.txt"), "w").write("%r\n" % (bindings["pad_b_press"] == bindings["pad_a_press"] and "vndegen_menu" not in bindings.get("pad_back_press", [])))
    "Line one."
    "Line two."
    return
EOF

failed=0
fail() { echo "FAIL Ren'Py $runtime: $*"; failed=1; }

for runtime in 8 7; do
  data="$work/data-$runtime" probe="$work/probe-$runtime"
  mkdir -p "$data" "$probe"
  python=$(echo "build/renpy/$runtime"/lib/py*-mac-universal/python)
  env -u PYTHONHOME -u PYTHONPATH PYTHONDONTWRITEBYTECODE=1 VNDEGEN_RENPY_RUNTIME="$PWD/build/renpy/$runtime" \
    VNDEGEN_DATA="$data" VNDEGEN_WINDOW=80,80,640,360 VNDEGEN_BUTTONS=leftStickUp=key:K_w,leftStickDown=key:K_s,b=pad:a VNDEGEN_PROBE="$probe" \
    VNDEGEN_PROBE_STEPS="wait:2 axis:lefty:neg axis:lefty:pos axis:lefty:zero wait:1 shot:ready" \
    "$python" Packages/VNDegenKit/Sources/EngineRenPy/Support/launcher.py "$base" > "$data/stdout.txt" 2>&1 &
  pid=$!

  for _ in $(seq 120); do [ -f "$probe/ready.png" ] || ! kill -0 "$pid" 2>/dev/null && break; sleep 0.5; done
  [ -f "$probe/ready.png" ] || { fail "the game did not reach its first line"; kill -KILL "$pid" 2>/dev/null || true; continue; }
  touch "$work/signal-$runtime"
  # Apple's /bin/bash compares times in whole seconds with -nt, so the quit waits for the next second. Otherwise data
  # written in the same second as the signal file would count as not written.
  sleep 1
  kill -TERM "$pid"
  for _ in $(seq 20); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
  if kill -0 "$pid" 2>/dev/null; then
    fail "still running 10 seconds after SIGTERM"
    kill -KILL "$pid" 2>/dev/null || true
  fi
  status=0
  wait "$pid" || status=$?
  [ "$status" = 0 ] || fail "exited with status $status"
  [ ! -f "$data/logs/traceback.txt" ] || fail "raised $(grep -m1 -E '(Error|Exception)' "$data/logs/traceback.txt")"
  ls "$data/saves"/auto-*.save > /dev/null 2>&1 || fail "no autosave in $data/saves"
  [ "$data/saves/persistent" -nt "$work/signal-$runtime" ] || fail "persistent data not written on quit"
  keys=$(tr '\n' ' ' < "$data/keys.txt" 2>/dev/null || true)
  [ "$keys" = "down w up w down s up s " ] || fail "stick reversal posted '$keys', expected 'down w up w down s up s '"
  [ "$(cat "$data/bindings.txt" 2>/dev/null)" = True ] || fail "B did not get A's bindings, or View opens the VNDegen menu"
  [ "$(cat "$data/randrange.txt" 2>/dev/null)" = True ] || fail "randrange rejected a whole-number float"
  [ "$(cat "$data/startfile.txt" 2>/dev/null)" = True ] || fail "os.startfile is missing or did something"
  [ "$(cat "$data/case.txt" 2>/dev/null)" = True ] || fail "file name case checks gave $(cat "$data/case.txt" 2>/dev/null)"
  rm -f "$base/Game/Images/Runtime.txt"
  echo "Ren'Py $runtime: exit $status, saves: $(ls "$data/saves" | tr '\n' ' '), keys: $keys"
done
[ "$failed" = 0 ] && echo PASS
exit "$failed"
