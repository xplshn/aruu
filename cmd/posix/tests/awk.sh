#!/bin/sh
# awk.sh AWK: the forms the grammar must keep, and the ones it refuses. a regex literal is an operand
# like a string: a match, a concatenation and a chain of matches bind as they do for a string
awk=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$awk" ] || { echo "awk.sh: $1 is not a program" >&2; exit 2; }
t=$(mktemp -d) || exit 1
trap 'rm -rf "${t:?}"' EXIT
failed=0

# check WANTED INPUT PROGRAM: the program runs over INPUT on stdin; its output then rc=STATUS is compared
check() {
	want=$1 input=$2 prog=$3
	got=$(cd "$t" && printf "$input" | env -i PATH="$PATH" "$awk" "$prog" 2>/dev/null; echo "rc=$?")
	[ "$got" = "$want" ] || { echo "awk test: [$prog] wanted [$want], got [$got]" >&2; failed=1; }
}

check "$(printf '1 2\nrc=0')" '' 'BEGIN { print 1 " " 2 }'
check "$(printf 'b\nrc=0')" '' 'BEGIN { if (1) if (0) print "a"; else print "b" }'
check "$(printf 'c\nrc=0')" '' 'BEGIN { if (0) if (1) print "a"; else print "b"; print "c" }'
check "$(printf 'A\nE\nrc=0')" 'a\ne\n' '/a/ {print "A"} /e/ {print "E"}'
check "$(printf '1 0\nrc=0')" '' 'BEGIN { print "x" ~ /x/, "x" ~ /y/ }'
check "$(printf '0\nrc=0')" '' 'BEGIN { print "ab" ~ /a/ "c" }'
check "rc=2" '' 'BEGIN { print "a" ~ /a/ ~ 1 }'
check "$(printf '1\nrc=0')" '' 'BEGIN { print "a0c" ~ (/z/) }'
check "$(printf '1\nrc=0')" '' 'BEGIN { r = "b"; print "abc" ~ r }'
check "$(printf '1\nrc=0')" '' 'BEGIN { print "abc" ~ "b" }'
check "$(printf '1\nrc=0')" '' 'BEGIN { print 1 ~ /1/ }'
check "$(printf 'a\nrc=0')" 'a\nb\n' '$0 ~ /a/'
check "$(printf 'y\nn\nrc=0')" 'a\nb\n' '{ print /a/ ? "y" : "n" }'
check "$(printf '1\n0\nrc=0')" 'a\nb\n' 'function f(s) { return s ~ /a/ } { print f($0) }'
check "$(printf 'ae\na\nrc=0')" 'ae\na\n' '/a/ { if (/e/) print "ae"; else print "a" }'
check "rc=2" '' 'BEGIN { print 1==1 }'
exit $failed
