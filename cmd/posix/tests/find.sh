#!/bin/sh
# find.sh FIND: the path it takes when given none, and -printf as the initramfs script of the kernel uses it
f=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
[ -x "$f" ] || { echo "find.sh: $1 is not a program" >&2; exit 2; }
failed=0
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2

# want TEXT WHAT: the output of the last command is TEXT, WHAT says which check it is
want() {
	if [ "$(cat got)" != "$1" ]; then
		echo "find test $2: wanted [$1], got [$(cat got)]" >&2
		failed=1
	fi
}

mkdir -p d/sub
printf 'one\n' > d/m.c
printf 'two\n' > d/sub/n.h

(cd d && "$f") | LC_ALL=C sort > got; want ".
./m.c
./sub
./sub/n.h" "no argument searches ."

(cd d && "$f" -name n.h) > got; want "./sub/n.h" "an expression without a path searches ."

"$f" d -type f -printf '%f\n' | LC_ALL=C sort > got; want "m.c
n.h" "-printf writes the base name"

"$f" d -name m.c -printf '%p\n' > got; want "d/m.c" "-printf replaces the default -print"

# byte order, whatever the locale: "/" sorts before "|"
"$f" d -type f -printf '%h|%s|%m|%%\n' | LC_ALL=C sort > got; want "d/sub|4|644|%
d|4|644|%" "-printf writes the directory, size, mode and a percent sign"

"$f" d/m.c -printf '%T@\n' > got
case $(cat got) in
	[0-9]*.[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]) ;;
	*) echo "find test %T@: wanted seconds.nanoseconds, got [$(cat got)]" >&2; failed=1 ;;
esac

"$f" d/m.c -printf '%q' > got 2>&1 && { echo "find test: an unknown directive was accepted" >&2; failed=1; }
"$f" d/m.c -printf > got 2>&1 && { echo "find test: -printf without a format was accepted" >&2; failed=1; }

exit $failed
