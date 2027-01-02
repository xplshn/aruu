#!/bin/sh
# cat.sh CAT: what its manual page says POSIX asks of it (## STANDARDS in cat.c)
cat=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$cat" ] || { echo "cat.sh: $1 is not a program" >&2; exit 2; }
dir=$(mktemp -d) || exit 2
trap 'rm -rf "${dir:?}"' EXIT
cd "$dir" || exit 2
failed=0

# same WHAT WANTED GOT: the files hold the same bytes
same() {
	cmp -s "$2" "$3" || { echo "cat test: $1" >&2; failed=1; }
}

printf 'A\000\377\n' > a
printf 'B' > b
printf 'A\000\377\nB' > ab
"$cat" a b > got
same "files in the order named, byte for byte" ab got

printf 'S' | "$cat" a - b - > got
printf 'A\000\377\nSB' > want
same "- where it is named, twice" want got

printf 'S' | "$cat" > got
printf 'S' > want
same "the standard input with no file" want got

"$cat" -u a > got
same "-u" a got
"$cat" -- a > got
same "-- ends the options" a got

"$cat" a nothere b > got 2> err
[ $? -gt 0 ] || { echo "cat test: a missing file exits 0" >&2; failed=1; }
same "the other files of a run with a missing one" ab got
[ -s err ] || { echo "cat test: a missing file is not said" >&2; failed=1; }

# what is read is written before the input ends
{ printf 'now'; sleep 2; } | "$cat" -u > got &
while [ ! -s got ] && kill -0 $! 2>/dev/null; do :; done
kill -0 $! 2>/dev/null || { echo "cat test: -u wrote only at the end of the input" >&2; failed=1; }
wait
exit $failed
