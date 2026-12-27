#!/bin/sh
# sed.sh SED: expressions sed has misread, each with what it must print
sed=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$sed" ] || { echo "sed.sh: $1 is not a program" >&2; exit 2; }
failed=0

# check INPUT WANTED ARGS...
check() {
	in=$1 want=$2
	shift 2
	got=$(printf '%s\n' "$in" | "$sed" "$@" 2>&1)
	[ "$got" = "$want" ] || { echo "sed test: $*: wanted $want, got $got" >&2; failed=1; }
}

check 'a^/b' 'x^xx' -e 's/[^^]/x/g'
check 'a^/b' '[a]^[/][b]' -E -e 's/([^^])/[\1]/g'
check 'a^]b' 'axxb' -e 's/[]^]/x/g'
check 'a^]b' 'x^]x' -e 's/[^]^]/x/g'
check 'a/b' 'axb' -e 's/[/]/x/'
tab=$(printf '\t')
check 'a b' "a${tab}b" -e 's/ /\t/'
check 'a b' "a${tab}b" -e 'y/ /\t/'
check "a${tab}b" 'a_b' -e 's/\t/_/'
check 'a b' 'a\tb' -e 's/ /\\t/'
# a t that is the delimiter stands for itself
check 'atb' 'a_b' -e 'st\tt_t'
check 'a b' 'atb' -e 'st t\tt'
exit $failed
