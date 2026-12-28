#!/bin/sh
# wc.sh WC: bytes that are not whole utf-8, which must not hide a newline
wc=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$wc" ] || { echo "wc.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED INPUT ARGS...: what wc with ARGS says of INPUT, one space between the counts
check() {
	want=$1 in=$2
	shift 2
	# shellcheck disable=SC2046
	set -- $(printf "$in" | "$wc" "$@")
	got="$*"
	[ "$got" = "$want" ] || { echo "wc test: wanted [$want], got [$got] of [$in]" >&2; failed=1; }
}

check "2 2 5" 'a\303\nb\n'
check "1 2 4" 'ab\n\303'
check "2 6" 'a\342\200\nx\n' -l -c
check "1 2 6" 'ab cd\n'
check "1 1 5" '\303\251\303\251\n'
check "1 1 3" '\303\251\303\251\n' -m -l -w
exit $failed
