#!/bin/sh
# The `opxium` command: makes and runs games with the installed engine. Put in place by `make install`.
set -eu
OPXIUM_HOME=

help() {
    cat <<END
Opxium $(cat "$OPXIUM_HOME/opxium-version")

  opxium new <name>        make a game in a folder of its own here (--tiny: start from a one-file game)

In a game's folder:
  opxium run               build and run it
  opxium live              the same, and start it again every time you save your code
  opxium build             only build it
  opxium art <file> [16x16]   show the frames in a picture, with their numbers
  opxium check             look for mistakes in its levels
  opxium share             pack the game in a zip, for people who do not have Opxium
  opxium clean             delete what was built

  opxium update            get the newest release of the engine (or one you name: opxium update 0.1.0)
  opxium doctor            check that everything needed is installed
  opxium version
  opxium where             the folder of the engine: headers, examples
END
}

in_game() {
    [ -f Makefile ] && [ -f config/game.json ] && return
    echo "This is not a game's folder. Go into one, or make one with: opxium new <name>" >&2
    exit 1
}

COMMAND=${1:-help}
[ $# -eq 0 ] || shift
case "$COMMAND" in
    new)
        FROM= NAME=
        for word in "$@"; do
            case "$word" in --tiny) FROM=tiny ;; *) NAME=$word ;; esac
        done
        exec "$OPXIUM_HOME/tools/new-project.sh" "$NAME" "" "$FROM" ;;
    run|live|check|share|clean) in_game; exec make --no-print-directory "$COMMAND" ;;
    build)          in_game; exec make --no-print-directory all ;;
    art)            in_game; exec make --no-print-directory art FILE="${1:-}" CELL="${2:-}" ;;
    update)
        OPXIUM_BINDIR=$(cd "$(dirname "$0")" && pwd)
        export OPXIUM_HOME OPXIUM_BINDIR
        exec "$OPXIUM_HOME/tools/update.sh" "$@" ;;
    doctor)         exec "$OPXIUM_HOME/tools/doctor.sh" ;;
    version)        cat "$OPXIUM_HOME/opxium-version" ;;
    where)          echo "$OPXIUM_HOME" ;;
    help|-h|--help) help ;;
    *) echo "There is no 'opxium $COMMAND'." >&2; help >&2; exit 1 ;;
esac
