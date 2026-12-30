#!/bin/sh
# head.sh HEAD: the first lines and the first bytes, and that the last of -n and -c is what counts
head=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$head" ] || { echo "head.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED INPUT ARGS...: what head with ARGS writes of INPUT
check() {
	want=$1 in=$2
	shift 2
	# shellcheck disable=SC2059
	got=$(printf "$in" | "$head" "$@"; echo .)
	# shellcheck disable=SC2059
	[ "$got" = "$(printf "$want"; echo .)" ] || { echo "head test: $* of [$in]: wanted [$want], got [${got%.}]" >&2; failed=1; }
}

check 'a\nb\n' 'a\nb\nc\n' -n 2
check 'a\n' 'a\nb\nc\n' -1
check 'a\nb' 'a\nb\nc\n' -c 3
check 'a\nb\n' 'a\nb\n' -c 9
check '' 'a\n' -c 0
check 'a\n' 'a\nb\n' -c 9 -n 1
check 'a' 'a\nb\n' -n 2 -c 1
exit $failed
