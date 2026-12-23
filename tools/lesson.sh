#!/bin/sh
# Build and run one of the C lessons (or all of them).
#   tools/lesson.sh 3            build and run lessons/03-*.c
#   tools/lesson.sh all          build and run every lesson
#   tools/lesson.sh 3 --check    also compare the output with lessons/expected/03.txt
#   tools/lesson.sh all --check  (this is what `make test` runs)
# Normally started through make:  make lesson N=3   /   make lessons
# make passes the compiler settings in CC, CFLAGS, LIB and LDLIBS. SANITIZE=1 adds
# -fsanitize=address,undefined.
set -eu

ENGINE=$(cd "$(dirname "$0")/.." && pwd)
cd "$ENGINE"

WHICH=${1:-}
CHECK=${2:-}
[ -n "$WHICH" ] || { echo "Usage: make lesson N=<number>   (or: make lessons)" >&2; exit 1; }
: "${CC:=cc}" "${LIB:=build/lib/libopxium.a}"
OUT=build/bin/lessons
mkdir -p "$OUT"

EXTRA=""
[ "${SANITIZE:-}" = "1" ] && EXTRA="-g -fsanitize=address,undefined -fno-omit-frame-pointer"

# Lessons live in lessons/NN-name.c, or lessons/NN-name/ (a folder of .c files)
# Plain POSIX sh (dash on Linux has no 10#NN arithmetic): strip leading zeros with sed.
two_digits() {
    printf '%02d' "$(printf '%s' "$1" | sed 's/^0*//; s/^$/0/')"
}

find_lesson() {
    num=$(two_digits "$1")
    for f in lessons/"$num"-*; do
        [ -e "$f" ] && { echo "$f"; return 0; }
    done
    return 1
}

run_one() {
    src=$(find_lesson "$1") || { echo "No lesson number $1" >&2; return 1; }
    num=$(two_digits "$1")
    name=$(basename "$src" .c)
    if [ -d "$src" ]; then files="$src"/*.c; includes="-I$src"; else files="$src"; includes=""; fi

    echo "== Lesson $(printf '%s' "$num" | sed 's/^0//'): $name"
    # shellcheck disable=SC2086
    $CC ${CFLAGS:-} $EXTRA $includes $files "$LIB" -o "$OUT/$name" ${LDLIBS:-} || return 1

    if [ "$CHECK" = "--check" ]; then
        if ./"$OUT/$name" > "$OUT/$name.raw" 2>&1 && tr -d '\r' < "$OUT/$name.raw" > "$OUT/$name.out" &&   # Windows ends lines with \r\n
            diff -u "lessons/expected/$num.txt" "$OUT/$name.out" > "$OUT/$name.diff"; then
            echo "   output matches lessons/expected/$num.txt"
        else
            echo "FAIL: lesson $num output differs (or it crashed):" >&2
            cat "$OUT/$name.diff" >&2 2>/dev/null || cat "$OUT/$name.raw" >&2
            return 1
        fi
    else
        ./"$OUT/$name"
    fi
}

if [ "$WHICH" = "all" ]; then
    status=0
    for f in lessons/[0-9][0-9]-*; do
        num=$(basename "$f" | cut -c1-2)
        run_one "$num" || status=1
    done
    exit $status
fi
run_one "$WHICH"
