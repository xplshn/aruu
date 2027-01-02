#!/bin/sh
# widths.sh CC [flags]: what is made differently for each width of the x86, at both: __float128, and the
# atomic accesses, whose eight bytes the 32 bit one moves otherwise
set -u
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "widths: $*"; exit 1; }
machine=$("$@" -dumpmachine) || fail "-dumpmachine"
case $machine in
x86_64-*) widths='-m64 -m32' ;;
i?86-*) widths=-m32 ;;
*) echo "widths: skipped, $machine is no x86"; exit 0 ;;
esac
for width in $widths; do
	for src in float128/float128.c atomic.c; do
		if said=$("$@" "$width" -o "$work/test" "$dir/$src" 2>&1); then
			"$work/test" || fail "$src $width: failed at line $? (mod 256)"
		else
			case $said in
			*'no i386 libc'*) ;;
			*) fail "$src $width: $said" ;;
			esac
		fi
	done
done
echo "widths: ok"
