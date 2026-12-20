#!/bin/sh
# Installs a released version of Opxium, or updates the installed one. Releases are the tags v1.2.3
# of the repository.
#   opxium update            the newest release, if it is newer than what is installed
#   opxium update 0.1.0      exactly this one, older or not
# It also works without an installed engine, as the first install:
#   curl -fsSL https://raw.githubusercontent.com/gbudjeakp/Opxium/main/tools/update.sh | sh
set -eu

REPO=${OPXIUM_REPO:-https://github.com/gbudjeakp/Opxium.git}
PREFIX=${OPXIUM_HOME:-$HOME/.opxium}
BINDIR=${OPXIUM_BINDIR:-$HOME/.local/bin}
WANTED=${1:-}
WANTED=${WANTED#v}

command -v git >/dev/null 2>&1 || { echo "git is needed to download Opxium." >&2; exit 1; }

in_order() { sort -t. -k1,1n -k2,2n -k3,3n; }

TAGS=$(git ls-remote --tags --refs "$REPO" 'v*') || { echo "Could not reach $REPO" >&2; exit 1; }
RELEASES=$(printf '%s\n' "$TAGS" | sed -n 's|.*refs/tags/v\([0-9]*\.[0-9]*\.[0-9]*\)$|\1|p' | in_order)
[ -n "$RELEASES" ] || { echo "There are no releases yet in $REPO" >&2; exit 1; }

HAVE=
[ ! -f "$PREFIX/opxium-version" ] || HAVE=$(cut -d' ' -f1 "$PREFIX/opxium-version")

if [ -n "$WANTED" ]; then
    printf '%s\n' "$RELEASES" | grep -qxF "$WANTED" || {
        echo "There is no release $WANTED. There are:" $RELEASES >&2; exit 1; }
else
    WANTED=$(printf '%s\n' "$RELEASES" | tail -n 1)
    if [ "$HAVE" = "$WANTED" ]; then echo "Opxium $HAVE is the newest release."; exit 0; fi
    if [ -n "$HAVE" ] && [ "$(printf '%s\n%s\n' "$HAVE" "$WANTED" | in_order | tail -n 1)" = "$HAVE" ]; then
        echo "You have Opxium $HAVE, which is newer than the newest release, $WANTED."
        exit 0
    fi
fi

# The old version stays until the new one has been built
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
trap 'exit 1' INT TERM
echo "Getting Opxium $WANTED${HAVE:+ (you have $HAVE)}"
git -c advice.detachedHead=false clone -q --depth 1 --branch "v$WANTED" "$REPO" "$WORK/Opxium"
if ! make -C "$WORK/Opxium" --no-print-directory install PREFIX="$PREFIX" BINDIR="$BINDIR" > "$WORK/log" 2>&1; then
    tail -n 30 "$WORK/log" >&2
    echo "Opxium $WANTED could not be installed.${HAVE:+ You still have $HAVE.}" >&2
    exit 1
fi
sed -n '/^Installed Opxium/,$p' "$WORK/log"
[ -z "$HAVE" ] || echo "Your games use it the next time they are built."
