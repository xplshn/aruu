#!/bin/sh
# dd.sh DD: the sizes an operand may be written as, each with the bytes it comes to
dd=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$dd" ] || { echo "dd.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED SIZE: one block of SIZE is WANTED bytes
check() {
	got=$("$dd" if=/dev/zero bs="$2" count=1 2>/dev/null | wc -c | tr -d ' ')
	[ "$got" = "$1" ] || { echo "dd test: bs=$2: wanted $1 bytes, got $got" >&2; failed=1; }
}

check 512 1b
check 1024 1k
check 1024 1K
check 1048576 1m
check 1048576 1M
check 2097152 2x1024k
exit "$failed"
