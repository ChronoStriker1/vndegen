#!/usr/bin/env bash
# Writes build/midi/licenses/, the notices of vnmidi, the MIDI player in Engines/Shared that native engines compile:
# the General MIDI SoundFont the app bundles from Engines/Shared/soundfonts, and the libraries vnmidi.c compiles in.
#   scripts/midi-licenses.sh
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib/licenses.sh
shared=Engines/Shared
license_stage build/midi/licenses
cp "$shared/soundfonts/FluidR3Mono_License.md" "$part/FluidR3Mono General MIDI SoundFont 2.312 (MIDI music).txt"
cp "$shared/third_party/tsf/LICENSE.txt" "$part/TinySoundFont and TinyMidiLoader (MIDI music).txt"
cp "$shared/third_party/stb_vorbis/LICENSE.txt" "$part/stb_vorbis (MIDI SoundFont samples).txt"
license_publish
