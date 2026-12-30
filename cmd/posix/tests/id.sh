#!/bin/sh
# id.sh ID: the numbers of a user the database has no entry for. needs user namespaces
id=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$id" ] || { echo "id.sh: $1 is not a program" >&2; exit 2; }
unshare -U true 2> /dev/null || { echo "id.sh: no user namespaces here, nothing to test"; exit 0; }
failed=0

# check WANTED ARG...: what id writes run as a user and group with no name
check() {
	want=$1
	shift
	got=$(unshare -U --map-user=54321 --map-group=54321 "$id" "$@" 2>&1; echo "rc=$?")
	[ "$got" = "$want" ] || { echo "id test: [$*] wanted [$want], got [$got]" >&2; failed=1; }
}

check "$(printf '54321\nrc=0')" -u
check "$(printf '54321\nrc=0')" -g
exit $failed
