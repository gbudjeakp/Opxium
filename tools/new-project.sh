#!/bin/sh
# Create a new Opxium game project from templates/project.
# Usage: tools/new-project.sh <name> [parent-dir]
# The project is created in <parent-dir>/<name> (default: next to the engine directory).
set -eu

usage() {
    echo "Usage: tools/new-project.sh <name> [parent-dir]" >&2
    exit 1
}

NAME=${1:-}
PARENT=${2:-}
[ -n "$NAME" ] || usage

case "$NAME" in
    [A-Za-z]*) ;;
    *) echo "Project name must start with a letter" >&2; exit 1 ;;
esac
case "$NAME" in
    *[!A-Za-z0-9_-]*) echo "Project name may only contain letters, digits, '-' and '_'" >&2; exit 1 ;;
esac

ENGINE=$(cd "$(dirname "$0")/.." && pwd)
[ -n "$PARENT" ] || PARENT=$(dirname "$ENGINE")
[ -d "$PARENT" ] || { echo "Parent directory '$PARENT' does not exist" >&2; exit 1; }
TARGET=$(cd "$PARENT" && pwd)/$NAME

[ ! -e "$TARGET" ] || { echo "'$TARGET' already exists" >&2; exit 1; }

cp -R "$ENGINE/templates/project" "$TARGET"

for file in Makefile README.md config/game.json; do
    sed -e "s|__NAME__|$NAME|g" -e "s|__OPXIUM_DIR__|$ENGINE|g" "$TARGET/$file" > "$TARGET/$file.tmp"
    mv "$TARGET/$file.tmp" "$TARGET/$file"
done

echo "Created $TARGET"
echo "Next:"
echo "  (cd $ENGINE && make lib)   # once, builds the engine library and shaders"
echo "  cd $TARGET && make run"
