#!/bin/sh
# Copies a built engine to its own folder and puts the `opxium` command on the path.
# Usage: tools/install.sh check|install|uninstall <prefix> <bindir> [package-dir]
#        (normally run as: make install, make uninstall)
set -eu

ACTION=$1
PREFIX=$2
BINDIR=$3
PACKAGE=${4:-}
MARK=opxium-version   # the file that says a folder is ours to replace
PARTS="include vendor mk templates tools shaders resources examples build"

cd "$(dirname "$0")/.."

case "$PREFIX" in
    /*[!A-Za-z0-9_./-]*) echo "PREFIX may not contain spaces or special characters: '$PREFIX'" >&2; exit 1 ;;
    /?*) ;;
    *) echo "PREFIX must be a full path: '$PREFIX'" >&2; exit 1 ;;
esac

# Never touch a folder, or a command, that something else put there
if [ -d "$PREFIX" ] && [ ! -f "$PREFIX/$MARK" ] && [ -n "$(ls -A "$PREFIX")" ]; then
    echo "$PREFIX is not empty and is not an Opxium install. Pick another place: make install PREFIX=<folder>" >&2
    exit 1
fi
if [ -e "$BINDIR/opxium" ] && ! grep -q "^OPXIUM_HOME=" "$BINDIR/opxium"; then
    echo "$BINDIR/opxium already exists and is something else. Pick another place: make install BINDIR=<folder>" >&2
    exit 1
fi

remove_parts() { for part in $PARTS "$MARK" CREDITS.md; do rm -rf "${PREFIX:?}/$part"; done; }

case "$ACTION" in
    check) exit 0 ;;
    uninstall)
        if [ ! -f "$PREFIX/$MARK" ]; then echo "There is no Opxium in $PREFIX"; exit 0; fi
        remove_parts
        rmdir "$PREFIX" 2>/dev/null || true
        rm -f "$BINDIR/opxium"
        echo "Removed Opxium from $PREFIX. Your games are untouched."
        exit 0 ;;
    install) ;;
    *) echo "Unknown action: $ACTION" >&2; exit 1 ;;
esac

part() { sed -n "s/^#define OPXIUM_VERSION_$1 //p" include/opxium/opxium.h; }
VERSION="$(part MAJOR).$(part MINOR).$(part PATCH)"
COMMIT=$(git rev-parse --short HEAD 2>/dev/null || true)
[ -z "$COMMIT" ] || VERSION="$VERSION ($COMMIT)"

mkdir -p "$PREFIX" "$BINDIR"
echo "$VERSION" > "$PREFIX/$MARK"   # first, so an install that was cut short can be repeated
remove_parts
mkdir -p "$PREFIX/build/lib" "$PREFIX/build/bin" "$PREFIX/build/shaders" "$PREFIX/tools" \
         "$PREFIX/shaders" "$PREFIX/templates" "$PREFIX/examples"
echo "$VERSION" > "$PREFIX/$MARK"

cp -R include vendor mk resources "$PREFIX/"
cp -R shaders/include "$PREFIX/shaders/"
cp -R templates/project "$PREFIX/templates/"
cp -R examples/tiny "$PREFIX/examples/"
rm -rf "$PREFIX/templates/project/build" "$PREFIX/templates/project/saves" \
       "$PREFIX/examples/tiny/build" "$PREFIX/examples/tiny/saves"
cp tools/new-project.sh tools/live.sh tools/doctor.sh tools/update.sh tools/share.sh tools/icon.c "$PREFIX/tools/"
cp "$PACKAGE/lib/libopxium.a" "$PREFIX/build/lib/"
cp "$PACKAGE/bin/art_info" "$PACKAGE/bin/pack_art" "$PREFIX/build/bin/"
cp "$PACKAGE"/shaders/*.spv "$PREFIX/build/shaders/"
cp CREDITS.md "$PREFIX/"
sed "s|^OPXIUM_HOME=.*|OPXIUM_HOME=$PREFIX|" tools/opxium.sh > "$BINDIR/opxium"
chmod +x "$BINDIR/opxium"

echo ""
echo "Installed Opxium $VERSION in $PREFIX"
case ":$PATH:" in
    *":$BINDIR:"*) echo "Start a game anywhere: opxium new my-game" ;;
    *) echo "Add this line to your shell's startup file (~/.zshrc or ~/.bashrc), then open a new terminal:"
       echo "  export PATH=\"$BINDIR:\$PATH\""
       echo "Then start a game anywhere: opxium new my-game" ;;
esac
