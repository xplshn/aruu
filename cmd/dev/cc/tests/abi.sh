#!/bin/sh
# abi.sh CC: the calling convention of cc against clang, in both directions. the callee of one
# and the caller of the other are compiled by each, and the program that links them must return 0,
# which it does only when every vector argument and result arrives intact. clang is the reference
# for the sysv abi on the host. a host without clang is not run, and it says so
set -u
[ $# -gt 0 ] || { echo "abi: a compiler is wanted" >&2; exit 2; }
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
src=$(cd "$(dirname "$0")/abi" && pwd) || exit 2
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
fail() { echo "abi: $*"; exit 1; }

command -v clang > /dev/null 2>&1 || { echo "abi: clang is not installed, not run"; exit 0; }
cd "$work" || exit 2
machine=$("$cc" "$@" -dumpmachine) || fail "-dumpmachine"
case $machine in
x86_64-*) widths='-m64 -m32' ;;
*) widths= ;;
esac

# both directions at one width, which is the flag given or none
both() {
	for side in callee caller; do
		clang $1 -c -Wno-psabi -o clang-$side.o "$src/$side.c" || fail "$1 clang fails on $side.c"
		"$cc" $1 -c -I "$src" -o cc-$side.o "$src/$side.c" || fail "$1 cc fails on $side.c"
	done
	clang $1 -no-pie cc-caller.o clang-callee.o -o cc-caller-clang-callee || fail "$1 link: cc caller, clang callee"
	./cc-caller-clang-callee || fail "$1 cc caller and clang callee disagree (rc $?)"
	clang $1 -no-pie clang-caller.o cc-callee.o -o clang-caller-cc-callee || fail "$1 link: clang caller, cc callee"
	./clang-caller-cc-callee || fail "$1 clang caller and cc callee disagree (rc $?)"
}

if [ -z "$widths" ]; then
	both ""
fi
for width in $widths; do
	# a clang with no libc of the i386 cant say what it passes there
	if [ "$width" = -m32 ] && ! echo 'int main(void) { return 0; }' | clang -m32 -x c -o probe - 2> /dev/null; then
		continue
	fi
	both "$width"
done
echo "abi: ok"
