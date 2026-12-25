#!/bin/sh
# Builds the mod's code with HellForge's compiler flags and runs its tests. Usage: tests/run.sh <HellForge>/native/mod-sdk
# ZIG: the zig command (HellForge pins 0.17.0), left out when it is not set.
set -e
cd "$(dirname "$0")/.."
out=$(mktemp -d)
flags="-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Werror -Isrc -I$1 -D__declspec(x)="
for upgrades in "" -DSHIP_UPGRADES=1 -DNO_VOICES -DNO_ACTIVATE; do
    gcc -g -fsanitize=address,undefined $flags $upgrades tests/host_test.c src/*.c -lm -o "$out/host"
    rm -rf "$out/data" && mkdir "$out/data"
    if [ "$upgrades" = -DNO_VOICES ]; then export NO_VOICE=1; else unset NO_VOICE; fi
    if [ "$upgrades" = -DNO_ACTIVATE ]; then export NO_ACTIVATE=1; else unset NO_ACTIVATE; fi
    LOCALAPPDATA="$out/data" ASAN_OPTIONS=detect_leaks=0 "$out/host" > "$out/log" || { cat "$out/log"; exit 1; }
    tail -1 "$out/log"
done
gcc $flags tests/arc_test.c src/arc.c -lm -o "$out/arc" && "$out/arc" | tail -1
if [ -n "$ZIG" ]; then
    $ZIG cc -std=c11 -target x86_64-windows-gnu -shared -O2 -Wall -Werror -Wno-unused-parameter -s -I "$1" -o "$out/mod.dll" src/*.c && echo "dll ok"
fi
rm -r "$out"
