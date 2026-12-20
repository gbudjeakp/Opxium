#!/bin/sh
# Changes the version of the engine everywhere it is written. Merging that into main releases it:
# the CI workflow tags it and publishes it on GitHub once the tests have passed.
# Usage: tools/version.sh 0.4.0      (normally run as: make version V=0.4.0)
#        tools/version.sh            says which version this is
set -eu
cd "$(dirname "$0")/.."

HEADER=include/opxium/opxium.h
part() { sed -n "s/^#define OPXIUM_VERSION_$1 //p" "$HEADER"; }
OLD="$(part MAJOR).$(part MINOR).$(part PATCH)"
NEW=${1:-}
[ -n "$NEW" ] || { echo "$OLD"; exit 0; }

printf '%s\n' "$NEW" | grep -qE '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$' || { echo "A version looks like 1.2.3, not '$NEW'" >&2; exit 1; }
[ "$NEW" != "$OLD" ] || { echo "This is already version $OLD"; exit 0; }
NEWEST=$(printf '%s\n%s\n' "$OLD" "$NEW" | sort -t. -k1,1n -k2,2n -k3,3n | tail -n 1)
[ "$NEWEST" = "$NEW" ] || { echo "$NEW is older than $OLD" >&2; exit 1; }

edit() { sed "$1" "$2" > "$2.new" && cat "$2.new" > "$2" && rm "$2.new"; }
IFS=. read -r MAJOR MINOR PATCH <<END
$NEW
END
edit "s/^#define OPXIUM_VERSION_MAJOR .*/#define OPXIUM_VERSION_MAJOR $MAJOR/
s/^#define OPXIUM_VERSION_MINOR .*/#define OPXIUM_VERSION_MINOR $MINOR/
s/^#define OPXIUM_VERSION_PATCH .*/#define OPXIUM_VERSION_PATCH $PATCH/" "$HEADER"

# The first C lesson prints it
DOTS=$(printf %s "$OLD" | sed 's/\./\\./g')
edit "s/engine version $DOTS/engine version $NEW/" lessons/expected/01.txt
edit "s/engine version $DOTS/engine version $NEW/; s/version print as $DOTS/version print as $NEW/" docs/learn-c.html

echo "Version $OLD is now $NEW. Commit it; merging it into main releases it."
