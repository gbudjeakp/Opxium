#!/bin/sh
# Create a new Opxium game project from templates/project and make it the active project.
# Usage: tools/new-project.sh <name> [parent-dir] [example]      (normally run as: make project <name>)
# The project is created in <parent-dir>/<name>, default: <engine>/projects/<name>.
# From an installed engine (run as: opxium new <name>) the default is the current folder.
set -eu

ENGINE=$(cd "$(dirname "$0")/.." && pwd)
[ -f "$ENGINE/Makefile" ] && INSTALLED= || INSTALLED=1

usage() {
    if [ -n "$INSTALLED" ]; then
        echo "Usage: opxium new <name> [--tiny]" >&2
        exit 1
    fi
    echo "Usage: make project <name>" >&2
    echo "       make project NAME=<name> [DIR=<parent folder>]" >&2
    echo "Add FROM=tiny to start from the one-file game in examples/tiny." >&2
    echo "Names start with a letter and may contain letters, digits, '-' and '_'." >&2
    exit 1
}

NAME=${1:-}
PARENT=${2:-}
FROM=${3:-}
[ -n "$NAME" ] || usage

case "$NAME" in
    [A-Za-z]*) ;;
    *) echo "Project name must start with a letter: '$NAME'" >&2; exit 1 ;;
esac
case "$NAME" in
    *[!A-Za-z0-9_-]*) echo "Project name may only contain letters, digits, '-' and '_': '$NAME'" >&2; exit 1 ;;
esac

case "$FROM" in
    ""|tiny) ;;
    *) echo "FROM can only be tiny, not '$FROM'" >&2; exit 1 ;;
esac
[ -n "$PARENT" ] || { [ -n "$INSTALLED" ] && PARENT=. || PARENT="$ENGINE/projects"; }
mkdir -p "$PARENT"
TARGET=$(cd "$PARENT" && pwd)/$NAME

if [ -e "$TARGET" ]; then
    echo "'$TARGET' already exists. Pick another name." >&2
    exit 1
fi

cp -R "$ENGINE/templates/project" "$TARGET"
rm -rf "$TARGET/build"
if [ "$FROM" = tiny ]; then
    # Everything is in main.c; the starter's own code goes
    rm "$TARGET/scripts/game.c" "$TARGET/scripts/game.h" "$TARGET/ui/hud.c" "$TARGET/ui/hud.h"
    : > "$TARGET/scripts/.gitkeep"
    : > "$TARGET/ui/.gitkeep"
    cp "$ENGINE/examples/tiny/main.c" "$TARGET/main.c"
    cp "$ENGINE/examples/tiny/input/controls.json" "$TARGET/input/controls.json"
    cp "$ENGINE"/examples/tiny/assets/shaders/*.frag "$TARGET/assets/shaders/"
fi

# $(HOME) instead of the path itself, so the game also builds for someone else who installed Opxium
case "$ENGINE" in
    "$HOME"/*) [ -n "$INSTALLED" ] && ENGINE_REF="\$(HOME)${ENGINE#"$HOME"}" || ENGINE_REF=$ENGINE ;;
    *) ENGINE_REF=$ENGINE ;;
esac
for file in Makefile README.md config/game.json; do
    sed -e "s|__NAME__|$NAME|g" -e "s|__OPXIUM_DIR__|$ENGINE_REF|g" "$TARGET/$file" > "$TARGET/$file.tmp"
    mv "$TARGET/$file.tmp" "$TARGET/$file"
done

if [ -n "$INSTALLED" ]; then
    # A game of its own gets its own history
    if command -v git >/dev/null 2>&1 && ! git -C "$TARGET" rev-parse --git-dir >/dev/null 2>&1; then
        git -C "$TARGET" init -q
    fi
    echo "Created $TARGET"
    echo ""
    echo "  cd $NAME"
    echo "  opxium run     build and run it"
    echo "  opxium live    the same, and start it again every time you save your code"
    exit 0
fi

# `make run` in the engine directory runs the most recently created project
printf '%s\n' "$TARGET" > "$ENGINE/.opxium-project"

echo "Created $TARGET"
echo ""
echo "  make run     run it (from the engine folder; it is now the active project)"
echo "  make live    run it, and start it again every time you save your code"
echo ""
if [ "$FROM" = tiny ]; then
    echo "Start editing: main.c. The whole game is in it."
else
    echo "Start editing: scripts/game.c (game logic), ui/hud.c (UI), input/controls.json, config/game.json"
fi
