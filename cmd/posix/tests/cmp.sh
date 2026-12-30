#!/bin/sh
# cmp.sh CMP: where two files first differ, far enough in that they are read in more than one block
cmp=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$cmp" ] || { echo "cmp.sh: $1 is not a program" >&2; exit 2; }
failed=0
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2

# check WANTED STATUS ARGS...: what cmp with ARGS writes, on either output, and how it ends
check() {
	want=$1 status=$2
	shift 2
	got=$("$cmp" "$@" 2>&1)
	rc=$?
	got=${got#*cmp: }
	[ "$got" = "$want" ] && [ $rc = "$status" ] || { echo "cmp test $*: wanted [$want] $status, got [$got] $rc" >&2; failed=1; }
}

# 20000 lines of 10 bytes
awk 'BEGIN { for (i = 0; i < 20000; i++) printf "%09d\n", i }' >a
cp a same
{ head -c 150003 a; printf 'X'; tail -c +150005 a; } >b
head -c 100000 a >short

check "" 0 a same
check "a b differ: byte 150004, line 15001" 1 a b
check "150004 60 130" 1 -l a b
check "" 1 -s a b
check "EOF on short" 1 a short
check "EOF on short" 1 short a

# a difference is said while the pipe that carries it stays open
mkfifo pipe || exit 2
exec 3<>pipe
printf 'ab' >&3
printf 'ac' >two
got=$(timeout 10 "$cmp" pipe two 2>&1)
rc=$?
[ "$got" = "pipe two differ: byte 2, line 1" ] && [ $rc = 1 ] || { echo "cmp test: an open pipe, got [$got] $rc" >&2; failed=1; }
exec 3>&-
exit $failed
