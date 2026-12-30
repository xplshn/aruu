#!/bin/sh
# sort.sh SORT: what the orders make of keys, which are compared where they lie in their lines
sort=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$sort" ] || { echo "sort.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED INPUT ARGS...: what sort with ARGS makes of INPUT, its lines joined by a space
check() {
	want=$1 in=$2
	shift 2
	# shellcheck disable=SC2046
	set -- $(printf "$in" | "$sort" "$@")
	got="$*"
	[ "$got" = "$want" ] || { echo "sort test: wanted [$want], got [$got] of [$in]" >&2; failed=1; }
}

check "a ab b" 'b\nab\na\n'
check "b ab a" 'b\nab\na\n' -r
check "a b" 'b\na\nb\n' -u
check "2 9 10" '10\n9\n2\n' -n
check "-1 x2 1.5" '1.5\nx2\n-1\n' -n -k 1.1
check "B:1 a:2" 'a:2\nB:1\n' -t : -k 2,2
check "a:9 b:10" 'b:10\na:9\n' -t : -k 2n
check "a B c" 'c\nB\na\n' -f
check "-a b -c" 'b\n-c\n-a\n' -d
exit $failed
