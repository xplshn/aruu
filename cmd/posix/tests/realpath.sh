#!/bin/sh
# realpath.sh REALPATH: links and dot dot resolved, and whether the last component has to exist
realpath=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$realpath" ] || { echo "realpath.sh: $1 is not a program" >&2; exit 2; }
t=$(mktemp -d) || exit 1
trap 'rm -rf "${t:?}"' EXIT
failed=0
cd "$t" && mkdir a && ln -s a l && d=$(pwd -P) || exit 1

# check WANTED ARG...: the output then rc=STATUS is compared
check() {
	want=$1
	shift
	got=$("$realpath" "$@" 2>/dev/null; echo "rc=$?")
	[ "$got" = "$want" ] || { echo "realpath test: [$*] wanted [$want], got [$got]" >&2; failed=1; }
}

check "$(printf '%s/a\nrc=0' "$d")" l/../a
check "$(printf '%s/a\n%s/a/new\nrc=0' "$d" "$d")" l l/new
check "$(printf '%s/a/new\nrc=0' "$d")" -E l/new/
check "rc=1" -e l/new
check "rc=1" none/new
check "$(printf '/new-of-the-root\nrc=0')" /new-of-the-root
exit "$failed"
