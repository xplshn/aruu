#!/bin/sh
# sh.sh SH: how the command line is read, each case with what it must print
sh=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$sh" ] || { echo "sh.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check WANTED ARGS...
check() {
	want=$1
	shift
	got=$("$sh" "$@" 2>&1)
	[ "$got" = "$want" ] || { echo "sh test: $*: wanted $want, got $got" >&2; failed=1; }
}

# the command is the first operand after the options, not the word after -c
check 'a' -c 'echo a'
check 'a' -c -- 'echo a'
check 'a' -c - 'echo a'
check 'a' -c -e 'echo a'
check 'a' -ec 'echo a'
check 'name one' -c -- 'echo $0 $1' name one
check '-e' -c -- 'printf "%s\n" "$1"' name -e
# a quoted expansion stays one word, quotes in its word or not
check '<a  b>' -c 'printf "<%s>" "${x:-"a  b"}"'
check '<a  b>' -c 'y="a  b"; printf "<%s>" "${x:-"$y"}"'
check '<a}b>' -c 'printf "<%s>" "${x:-"a}b"}"'
check '<a><b>' -c 'printf "<%s>" ${x:-a  b}'
# assignments with no command see the ones before them
check '2 2' -c 'a=1; a=2 b=$a; echo $a $b'
check '' -c 'set -n; echo never'

exit "$failed"
