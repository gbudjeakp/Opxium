#!/bin/sh
# Create a new Opxium game project from templates/project and make it the active project.
# Usage: tools/new-project.sh <name> [parent-dir] [example]      (normally run as: make project <name>)
# The project is created in <parent-dir>/<name>, default: <engine>/projects/<name>.
set -eu

usage() {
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

ENGINE=$(cd "$(dirname "$0")/.." && pwd)
case "$FROM" in
    ""|tiny) ;;
    *) echo "FROM can only be tiny, not '$FROM'" >&2; exit 1 ;;
esac
[ -n "$PARENT" ] || PARENT="$ENGINE/projects"
mkdir -p "$PARENT"
TARGET=$(cd "$PARENT" && pwd)/$NAME

if [ -e "$TARGET" ]; then
    echo "'$TARGET' already exists. Pick another name, or use it with: make run PROJECT=$TARGET" >&2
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

for file in Makefile README.md config/game.json; do
    sed -e "s|__NAME__|$NAME|g" -e "s|__OPXIUM_DIR__|$ENGINE|g" "$TARGET/$file" > "$TARGET/$file.tmp"
    mv "$TARGET/$file.tmp" "$TARGET/$file"
done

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
