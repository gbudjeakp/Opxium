#!/bin/sh
# Checks that everything needed to build and run Opxium is installed, and says how to fix what is not.
# Usage: tools/doctor.sh      (normally run as: make doctor)
set -u
problems=0

ok()   { printf '  ok       %s\n' "$1"; }
bad()  { printf '  MISSING  %s\n           %s\n' "$1" "$2"; problems=$((problems + 1)); }
note() { printf '  optional %s\n           %s\n' "$1" "$2"; }

[ "$(uname)" = Darwin ] && mac=1 || mac=0
if [ $mac = 1 ] && command -v brew >/dev/null 2>&1; then
    PKG_CONFIG_PATH="$(brew --prefix)/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
    export PKG_CONFIG_PATH
fi

echo "Checking what Opxium needs:"
if command -v "${CC:-gcc}" >/dev/null 2>&1; then ok "C compiler (${CC:-gcc})"
elif [ $mac = 1 ]; then bad "C compiler" "Run: xcode-select --install"
else bad "C compiler" "Run: sudo apt-get install build-essential"; fi

if [ $mac = 1 ] && ! command -v brew >/dev/null 2>&1; then bad "Homebrew" "Get it from https://brew.sh, then run: make deps"; fi

if command -v pkg-config >/dev/null 2>&1; then
    ok "pkg-config"
    for lib in glfw3 vulkan; do
        if pkg-config --exists "$lib"; then ok "$lib $(pkg-config --modversion "$lib")"
        else bad "$lib" "Run: make deps"; fi
    done
else
    if [ $mac = 1 ]; then bad "pkg-config" "Run: brew install pkgconf"
    else bad "pkg-config" "Run: sudo apt-get install pkg-config"; fi
fi

if command -v glslc >/dev/null 2>&1; then ok "glslc (compiles the shaders)"
else bad "glslc (compiles the shaders)" "Run: make deps"; fi

if command -v node >/dev/null 2>&1; then ok "node (only for the docs art and lessons page)"
else note "node" "Only needed to regenerate the docs art and lessons page."; fi

echo ""
if [ $problems -gt 0 ]; then
    echo "$problems thing(s) missing. Fix them from the top, then run 'make doctor' again."
    exit 1
fi
echo "All good. Next: make run"
