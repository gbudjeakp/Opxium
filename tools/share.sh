#!/bin/sh
# Packs a built game so that someone without Opxium can play it: one zip with the program, its files,
# the engine's files and the libraries they need. Run as `opxium share` or `make share`, which builds
# the game first. It is for the kind of computer it is made on: a Mac makes
# games for Macs, Windows for Windows.
# Usage: tools/share.sh <program> <compiled-shaders> <engine-folder> <engine-shaders> <pack_art>   (from the game's folder)
set -eu

PROGRAM=$1
SHADERS=$2
ENGINE=$3
ENGINE_SHADERS=$4
PACK_ART=$5
OS=$(uname)
CPU=$(uname -m)
case "$OS" in *_NT*) OS=Windows CPU=${MSYSTEM_CARCH:-$CPU} ;; esac

[ -f config/game.json ] || { echo "This is not a game's folder." >&2; exit 1; }
setting() { sed -n "s/.*\"$1\"[[:space:]]*:[[:space:]]*\"\([^\"]*\)\".*/\1/p" config/game.json | head -n 1; }

# The title names the files and the folder for saves, so only letters that are safe everywhere
NAME=$(setting title | LC_ALL=C tr -cd 'A-Za-z0-9 _-' | sed 's/^[ -]*//; s/ *$//')
[ -n "$NAME" ] || NAME=$(basename "$PROGRAM")
VERSION=$(setting version | LC_ALL=C tr -cd '0-9.')
[ -n "$VERSION" ] || VERSION=1.0
ID=$(printf %s "$NAME" | LC_ALL=C tr 'A-Z _' 'a-z--')

WORK=build/share/pack
rm -rf "$WORK"
mkdir -p "$WORK/$NAME"
TOP="$WORK/$NAME"

if [ "$OS" = Darwin ]; then
    APP="$TOP/$NAME.app/Contents"
    BIN="$APP/MacOS/$NAME" GAME="$APP/Resources/game" LIBS="$APP/Frameworks"
elif [ "$OS" = Windows ]; then
    BIN="$TOP/$NAME.exe" GAME="$TOP/game" LIBS="$TOP"   # Windows looks for libraries next to the program
else
    BIN="$TOP/$NAME" GAME="$TOP/game" LIBS="$TOP/lib"
fi
mkdir -p "$(dirname "$BIN")" "$GAME/build" "$GAME/engine/build/shaders" "$GAME/engine/resources" "$GAME/licenses" "$LIBS"

# ── The game's files ──────────────────────────────────────────────────────────

for part in assets audio input scenes config; do
    [ ! -d "$part" ] || cp -R "$part" "$GAME/"
done
# Folders of animation frames become one picture each, in this copy only
if [ -d "$GAME/assets" ] && ! grep -Eq '"packArt"[[:space:]]*:[[:space:]]*false' config/game.json; then
    "$PACK_ART" "$GAME/assets"
fi
[ ! -d "$SHADERS" ] || cp -R "$SHADERS" "$GAME/build/"
cp "$ENGINE_SHADERS"/*.spv "$GAME/engine/build/shaders/"
cp -R "$ENGINE/resources/fonts" "$GAME/engine/resources/"
cp "$ENGINE/CREDITS.md" "$GAME/licenses/Opxium.md"
find "$GAME" \( -name .gitkeep -o -name .DS_Store -o -name '*.d' \) -exec rm -f {} +
echo "$NAME" > "$GAME/opxium-share"

cp "$PROGRAM" "$BIN"
strip "$BIN" 2>/dev/null || strip -x "$BIN"

# Compilers write the folder of the source code into a program, and with it your user name
scrub() { LC_ALL=C HIDE="$1" perl -0pi -e 'BEGIN { $h = $ENV{HIDE} } s/\Q$h\E/"_" x length $h/ge' "$BIN"; }
scrub "$HOME"
[ "$OS" != Windows ] || scrub "$(cygpath -m "$HOME")"

license_of() {   # $1: a library. Homebrew and most others keep it next to lib/
    for text in "$(dirname "$1")"/../LICENSE*; do
        [ ! -f "$text" ] || cp "$text" "$GAME/licenses/$(basename "$1").txt"
    done
}

# ── Mac ───────────────────────────────────────────────────────────────────────

if [ "$OS" = Darwin ]; then
    needs() { otool -L "$1" | tail -n +2 | awk '{print $1}' | grep -vE '^(/usr/lib/|/System/|@)' || true; }
    oldest() { otool -l "$1" | awk '$1 == "minos" {print $2; exit}'; }
    MINOS=$(oldest "$BIN")

    # $1: a library, $2: the file that asked for it. Copies it, and what it needs itself
    bundle() {
        file=$(basename "$1")
        [ -z "$2" ] || install_name_tool -change "$1" "@rpath/$file" "$2" 2>/dev/null
        [ ! -f "$LIBS/$file" ] || return 0
        cp -L "$1" "$LIBS/$file"
        chmod u+w "$LIBS/$file"
        license_of "$(cd "$(dirname "$1")" && pwd -P)/$file"
        install_name_tool -id "@rpath/$file" "$LIBS/$file" 2>/dev/null
        MINOS=$(printf '%s\n%s\n' "$MINOS" "$(oldest "$LIBS/$file")" | sort -t. -k1,1n -k2,2n | tail -n 1)
        for deeper in $(needs "$LIBS/$file"); do
            [ "$(basename "$deeper")" = "$file" ] || bundle "$deeper" "$LIBS/$file"
            file=$(basename "$1")
        done
    }
    for lib in $(needs "$BIN"); do bundle "$lib" "$BIN"; done
    MOLTEN=$(brew --prefix molten-vk 2>/dev/null || true)/lib/libMoltenVK.dylib
    [ -f "$MOLTEN" ] || { echo "MoltenVK was not found. Run 'opxium doctor'." >&2; exit 1; }
    bundle "$MOLTEN" ""

    for old in $(otool -l "$BIN" | awk '$1 == "path" {print $2}'); do install_name_tool -delete_rpath "$old" "$BIN" 2>/dev/null; done
    install_name_tool -add_rpath "@executable_path/../Frameworks" "$BIN" 2>/dev/null

    # Where the Vulkan loader looks inside an app
    mkdir -p "$APP/Resources/vulkan/icd.d"
    cat > "$APP/Resources/vulkan/icd.d/MoltenVK_icd.json" <<END
{"file_format_version": "1.0.0", "ICD": {"library_path": "../../../Frameworks/libMoltenVK.dylib", "api_version": "1.2.0", "is_portability_driver": true}}
END

    ICON=
    if [ -f config/icon.png ]; then
        SET="$WORK/icon.iconset"
        mkdir -p "$SET"
        for size in 16 32 128 256 512; do
            sips -z $size $size config/icon.png --out "$SET/icon_${size}x$size.png" >/dev/null
            sips -z $((size * 2)) $((size * 2)) config/icon.png --out "$SET/icon_${size}x$size@2x.png" >/dev/null
        done
        iconutil -c icns "$SET" -o "$APP/Resources/icon.icns"
        rm -rf "$SET"
        ICON='<key>CFBundleIconFile</key><string>icon</string>'
    fi
    cat > "$APP/Info.plist" <<END
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>$NAME</string>
<key>CFBundleExecutable</key><string>$NAME</string>
<key>CFBundleIdentifier</key><string>game.opxium.$ID</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$VERSION</string>
<key>CFBundleVersion</key><string>$VERSION</string>
<key>LSMinimumSystemVersion</key><string>$MINOS</string>
<key>LSApplicationCategoryType</key><string>public.app-category.games</string>
<key>NSHighResolutionCapable</key><true/>
$ICON
</dict></plist>
END
    cat > "$TOP/Read me first.txt" <<END
$NAME

For Macs with macOS $MINOS or newer ($CPU).

The first time, macOS says it cannot check who made this game:
  1. Open $NAME. When macOS refuses, click Done.
  2. Open System Settings > Privacy & Security, scroll down, and click "Open Anyway".
After that it opens like any other app.
END
    for lib in "$LIBS"/*.dylib; do codesign --force -s - "$lib" 2>/dev/null; done
    codesign --force -s - "$TOP/$NAME.app" 2>/dev/null
    codesign --verify --deep --strict "$TOP/$NAME.app"

    OUT="build/$(printf %s "$NAME" | tr ' ' '-')-$VERSION-mac-$CPU.zip"
    rm -f "$OUT"
    ditto -c -k --norsrc --keepParent "$TOP" "$OUT"
    NOTE="For Macs with macOS $MINOS or newer ($CPU). The first start needs a click in System Settings; 'Read me first.txt' in the zip explains it."

# ── Windows ───────────────────────────────────────────────────────────────────

elif [ "$OS" = Windows ]; then
    # What the compiler's folder has goes along. Vulkan itself comes with the player's graphics driver
    bundle() {
        for file in $(objdump -p "$1" | sed -n 's/.*DLL Name: //p' | tr -d '\r'); do
            case "$file" in vulkan-1.dll|VULKAN-1.dll) continue ;; esac
            if [ -f "$MINGW_PREFIX/bin/$file" ] && [ ! -f "$LIBS/$file" ]; then
                cp "$MINGW_PREFIX/bin/$file" "$LIBS/"
                bundle "$LIBS/$file"
            fi
        done
    }
    bundle "$BIN"
    for part in glfw gcc-libs winpthreads libwinpthread; do
        [ ! -d "$MINGW_PREFIX/share/licenses/$part" ] || cp -R "$MINGW_PREFIX/share/licenses/$part" "$GAME/licenses/"
    done
    sed 's/$/\r/' > "$TOP/Read me first.txt" <<END
$NAME

For Windows 10 or 11, 64-bit ($CPU), with a graphics card that has Vulkan.

Unpack the whole folder first; the game does not run from inside the zip. Then open $NAME.exe.
The first time, Windows may say that it protected your PC, because it does not know who made this
game. Click "More info" and then "Run anyway".

If it says that vulkan-1.dll is missing, install the newest driver of your graphics card.
END
    OUT="build/$(printf %s "$NAME" | tr ' ' '-')-$VERSION-windows-$CPU.zip"
    rm -f "$OUT"
    bsdtar -a -C "$WORK" -cf "$OUT" "$NAME"
    NOTE="For Windows 10 or 11 ($CPU) with a Vulkan driver. 'Read me first.txt' in the zip explains the first start."

# ── Linux ─────────────────────────────────────────────────────────────────────

else
    # GLFW goes along. The C library, the display and the graphics driver belong to the player's system
    GLFW=$(ldd "$BIN" | awk '/libglfw/ {print $3}')
    if [ -n "$GLFW" ] && [ -f "$GLFW" ]; then
        cp -L "$GLFW" "$LIBS/$(basename "$GLFW")"
        for file in /usr/share/doc/libglfw3*/copyright; do [ ! -f "$file" ] || cp "$file" "$GAME/licenses/glfw.txt"; done
    fi
    GLIBC=$(ldd --version 2>/dev/null | sed -n '1s/.* //p')
    cat > "$TOP/README.txt" <<END
$NAME

Run ./"$NAME" in this folder. It needs a 64-bit Linux ($CPU) with glibc $GLIBC or newer and a Vulkan
driver: on Debian and Ubuntu, sudo apt install libvulkan1 mesa-vulkan-drivers
END
    OUT="build/$(printf %s "$NAME" | tr ' ' '-')-$VERSION-linux-$CPU.tar.gz"
    tar -C "$WORK" -czf "$OUT" "$NAME"
    NOTE="For Linux on $CPU with glibc $GLIBC or newer and a Vulkan driver."
fi

if LC_ALL=C grep -qF "$HOME" "$BIN"; then echo "Warning: the program still contains the path $HOME" >&2; fi
echo ""
echo "Packed $NAME $VERSION: $OUT ($(du -h "$OUT" | awk '{print $1}'))"
echo "$NOTE"
