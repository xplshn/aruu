#!/bin/sh
# run.sh CC [flags]: compile and run every test beside this script. a test
# is a program that exits with the low byte of the line of its first failure,
# or a script that is given the compiler
set -u
[ $# -gt 0 ] || { echo "run.sh: a compiler is wanted" >&2; exit 2; }
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
bad=0
for src in "$dir"/*.c; do
	name=$(basename "$src" .c)
	# libm is a library of its own where the libc is not musl
	if ! "$@" -I "$dir" -o "$work/$name" "$src" -lm > "$work/log" 2>&1; then
		echo "$name: does not compile"
		sed 's/^/	/' "$work/log" | head -5
		bad=$((bad+1))
		continue
	fi
	"$work/$name"
	st=$?
	if [ $st != 0 ]; then
		echo "$name: failed at line $st (mod 256)"
		bad=$((bad+1))
	else
		echo "$name: ok"
	fi
done
for script in "$dir"/*.sh; do
	[ "${script##*/}" = run.sh ] || sh "$script" "$@" || bad=$((bad+1))
done
[ $bad = 0 ]
