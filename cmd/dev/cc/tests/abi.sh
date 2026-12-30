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
clang -c -Wno-psabi -I "$src" -o clang-callee.o "$src/callee.c" || fail "clang fails on callee.c"
clang -c -Wno-psabi -I "$src" -o clang-caller.o "$src/caller.c" || fail "clang fails on caller.c"
"$cc" -c -I "$src" -o cc-callee.o "$src/callee.c" || fail "cc fails on callee.c"
"$cc" -c -I "$src" -o cc-caller.o "$src/caller.c" || fail "cc fails on caller.c"

clang cc-caller.o clang-callee.o -o cc-caller-clang-callee || fail "link: cc caller, clang callee"
./cc-caller-clang-callee || fail "cc caller and clang callee disagree (rc $?)"
clang clang-caller.o cc-callee.o -o clang-caller-cc-callee || fail "link: clang caller, cc callee"
./clang-caller-cc-callee || fail "clang caller and cc callee disagree (rc $?)"
echo "abi: ok"
