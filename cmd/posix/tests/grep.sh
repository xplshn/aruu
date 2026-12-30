#!/bin/sh
# grep.sh GREP: the options the kernel's checks write after the pattern, the group separators and --include
g=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$g" ] || { echo "grep.sh: $1 is not a program" >&2; exit 2; }
failed=0
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2

# want TEXT WHAT: the output of the last command is TEXT, WHAT says which check it is
want() {
	if [ "$(cat got)" != "$1" ]; then
		echo "grep test $2: wanted [$1], got [$(cat got)]" >&2
		failed=1
	fi
}

printf 'k\nx\nk\n' > groups.txt
"$g" -C0 k groups.txt > got; want "k
--
k" "-C0 sets apart the groups"

"$g" -C0 --group-separator='!SEP!' k groups.txt > got; want "k
!SEP!
k" "--group-separator writes its text"

printf 'k\nk\nz\nk\n' > adjacent.txt
"$g" -C0 k adjacent.txt > got; want "k
k
--
k" "adjacent matches are one group"

printf 'a\nk\n' > opts.txt
"$g" k opts.txt -n > got; want "2:k" "an option after the pattern is read as an option"

mkdir -p tree/sub
printf 'EXPORT_SYMBOL\n' > tree/a.c
printf 'EXPORT_SYMBOL\n' > tree/sub/b.h
printf 'EXPORT_SYMBOL\n' > tree/c.txt
"$g" -rw --include='*.c' EXPORT_SYMBOL tree > got; want "tree/a.c:EXPORT_SYMBOL" "--include keeps the matching names in a tree"
"$g" -rw --include='*.c' --include='*.h' EXPORT_SYMBOL tree | sort > got
want "tree/a.c:EXPORT_SYMBOL
tree/sub/b.h:EXPORT_SYMBOL" "two --include globs keep a file that matches either"
"$g" --include='*.h' EXPORT_SYMBOL tree/a.c tree/sub/b.h > got; want "tree/sub/b.h:EXPORT_SYMBOL" "--include filters the files named on the command line"

printf 'hit\n' > -x
"$g" -- hit -x > got; want "hit" "-- ends the options, so -x is a file"

printf 'a\0vmlinux b\nc\n' > nul
"$g" -c vmlinux nul > got; want "1" "the text after a nul is searched"
"$g" -c -F vmlinux nul > got; want "1" "and by a fixed string"
"$g" -c -x vmlinux nul > got; want "0" "-x takes the whole line, nul and all"
"$g" -c '^vml' nul > got; want "0" "a nul starts no line"
"$g" -c 'a$' nul > got; want "0" "and ends none"
"$g" vml nul > got; printf 'a\0vmlinux b\n' | cmp -s - got || { echo "grep test: a line with a nul is not written whole" >&2; failed=1; }
"$g" -o 'vml.n' nul > got; want "vmlin" "-o finds a match after a nul"
"$g" -B1 c nul > got; printf 'a\0vmlinux b\nc\n' | cmp -s - got || { echo "grep test: context loses the text after a nul" >&2; failed=1; }

"$g" --frob k groups.txt > /dev/null 2>&1 && { echo "grep test: an unknown long option was accepted" >&2; failed=1; }
"$g" --include= k groups.txt > /dev/null 2>&1 && { echo "grep test: an empty --include was accepted" >&2; failed=1; }

exit $failed
