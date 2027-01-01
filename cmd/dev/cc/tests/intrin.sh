#!/bin/sh
# intrin.sh CC [flags]: every intrinsic of the x86 headers gives the bytes intrin/intrin.out holds,
# which clang printed for the same program
set -u
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "intrin: $*"; exit 1; }
machine=$("$@" -dumpmachine) || fail "-dumpmachine"
case $machine in
x86_64-*) ;;
*) echo "intrin: skipped, $machine is no x86_64"; exit 0 ;;
esac
for opt in -O0 -O2; do
	"$@" $opt -msse4.2 -maes -mpclmul -mpopcnt -o "$work/intrin" "$dir/intrin/intrin.c" || fail "$opt: compile"
	"$work/intrin" > "$work/got"
	st=$?
	[ $st = 77 ] && { echo "intrin: skipped, the processor lacks some of sse4.2, aes and rdtscp"; exit 0; }
	[ $st = 0 ] || fail "$opt: exited with $st"
	cmp -s "$work/got" "$dir/intrin/intrin.out" ||
		{ diff "$dir/intrin/intrin.out" "$work/got" | head -10; fail "$opt: other results than intrin.out"; }
done
echo "intrin: ok"
