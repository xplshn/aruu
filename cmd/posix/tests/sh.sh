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
# a value is written over the one before it, whatever their lengths
check 'x xyz_and_more_than_the_room_a_short_value_is_given' -c 'v=long; v=x; echo $v "${v}yz_and_more_than_the_room_a_short_value_is_given"'
check 'b' -c 'export v=aaaaaaaa; v=b; "$0" -c "echo \$v"' "$sh"
# a local is gone with its function, whether it had a value or none
check '1 unset 1 unset' -c 'f() { local v; v=1; echo $v; }; printf "%s " $(f) ${v-unset} $(f); echo ${v-unset}'
check '1 unset 1 unset ' -c 'f() { local v; v=1; printf "%s " $v; }; f; printf "%s " ${v-unset}; f; printf "%s " ${v-unset}'
check 'unset unset unset' -c 'f() { local v; printf "%s " ${v-unset}; v=x; }; f; f; echo ${v-unset}'
check 'b a' -c 'v=a; f() { local v; v=b; printf "%s " $v; }; f; echo $v'
check 'x unset x unset' -c 'f() { printf "%s " $v; }; v=x f; printf "%s " ${v-unset}; v=x f; echo ${v-unset}'
# IFS may be among the names read into: the one that was there splits the line
check 'a|b:c' -c 'IFS=:; echo a:b:c | { read IFS x; echo "$IFS|$x"; }'
# the parameters, moved and set from each other
check '2:b c:d
d:b c' -c 'set -- a "b c" d; shift; echo "$#:$1:$2"; set -- "$2" "$1"; echo "$1:$2"'
check 'a b val' -c 'getopts ab: o -a; printf "%s " $o; OPTIND=1; getopts ab: o -b val; echo $o $OPTARG'
check 'a b c' -c 'echo $(echo a $(echo b) c)'
check 'one
two' -c 'for i in one two; do x=$(echo $i); echo $x; done'

exit "$failed"
