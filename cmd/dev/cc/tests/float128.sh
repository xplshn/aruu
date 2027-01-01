#!/bin/sh
# float128.sh CC [flags]: __float128 at both widths of the x86
set -u
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "float128: $*"; exit 1; }
machine=$("$@" -dumpmachine) || fail "-dumpmachine"
case $machine in
x86_64-*) widths='-m64 -m32' ;;
i?86-*) widths=-m32 ;;
*) echo "float128: skipped, $machine is no x86"; exit 0 ;;
esac
for width in $widths; do
	if said=$("$@" "$width" -o "$work/float128" "$dir/float128/float128.c" 2>&1); then
		"$work/float128" || fail "$width: failed at line $? (mod 256)"
	else
		case $said in
		*'no i386 libc'*) ;;
		*) fail "$width: $said" ;;
		esac
	fi
done
echo "float128: ok"
