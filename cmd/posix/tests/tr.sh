#!/bin/sh
# tr.sh TR: sets it has misread, each with the bytes it must write, as od -b prints them
tr=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$tr" ] || { echo "tr.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED INPUT ARGS...: INPUT is printed through tr with ARGS, and the bytes it writes are WANTED, in octal
check() {
	want=$1 in=$2
	shift 2
	# shellcheck disable=SC2046
	set -- $(printf "$in" | "$tr" "$@" | od -An -b)
	got="$*"
	[ "$got" = "$want" ] || { echo "tr test: wanted [$want], got [$got]" >&2; failed=1; }
}

check "141 012 142 012" 'a\0b\0' '\0' '\n'
check "141 012 142 012" 'a\0b\0' '\000' '\n'
check "141 000 142 000" 'a\nb\n' '\n' '\0'
check "141 170 170" 'a\0\0' '\0' 'x'
# a byte that breaks a utf-8 sequence is read again, so it is not lost
check "357 277 275 012" '\303\n' 'a' 'b'
check "141 040 142" 'a  \040b' -s ' '
exit $failed
