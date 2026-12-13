#!/bin/sh
# Runs a game and watches its code. Started by `make live` from the game's folder.
# Saving C code builds it and starts the game again. If it does not build, the running game stays.
# Saving a shader compiles it; the game notices by itself.
# Usage: tools/live.sh <program>
set -u
MAKE=${MAKE:-make}
PROGRAM=$1
MARK=build/.live
GAME=

start_game() { "$PROGRAM" & GAME=$!; }
stop_game()  { [ -z "$GAME" ] || { kill "$GAME" 2>/dev/null; wait "$GAME" 2>/dev/null; GAME=; }; }
changed()    { [ $# -gt 0 ] && [ -n "$(find "$@" -newer "$MARK" 2>/dev/null | head -n 1)" ]; }
# A file saved while we build must count as changed, so the mark is set before building
build()      { touch "$MARK"; "$MAKE" --no-print-directory OPXIUM_DIR="$OPXIUM_DIR" "$1"; }

trap 'stop_game; rm -f "$MARK"; exit 0' INT TERM

touch "$MARK"
start_game
echo "[LIVE] Watching main.c, scripts/, ui/ and assets/shaders/. Close the game or press Ctrl+C to stop."
while kill -0 "$GAME" 2>/dev/null; do
    sleep 0.5
    if changed main.c $(find scripts ui -name '*.[ch]' 2>/dev/null); then
        if build all; then
            stop_game
            start_game
        else
            echo "[LIVE] That did not build. Fix it and save; the game before it is still running."
        fi
    elif changed $(find assets/shaders -type f 2>/dev/null); then
        build shaders || echo "[LIVE] That shader did not compile. The one before it stays."
    fi
done
wait "$GAME" 2>/dev/null
STATUS=$?
rm -f "$MARK"
exit $STATUS
