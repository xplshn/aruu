#!/bin/sh
# xargs.sh XARGS: where the arguments read go, each case with what it must print
xargs=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$xargs" ] || { echo "xargs.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check INPUT WANTED ARGS...
check() {
	in=$1 want=$2
	shift 2
	got=$(printf '%s\n' "$in" | "$xargs" "$@" 2>&1)
	[ "$got" = "$want" ] || { echo "xargs test: $*: wanted $want, got $got" >&2; failed=1; }
}

check 'a b c' 'x y a b c' echo x y
check 'a b c' 'x y a b c' -J % echo x y
check 'a b c' 'x a b c y' -J % echo x % y
check 'a b c' 'a b c x' -J % echo % x
check 'a b c' 'x% a b c' -J % echo x% %
check 'a b c' 'x a y
x b y
x c y' -n 1 -J % echo x % y
exit "$failed"
