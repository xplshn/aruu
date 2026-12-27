#!/bin/sh
# atomic-qualifier.sh CC: what the compiler makes of _Atomic. a plain store is an exchange, an
# increment or a compound operator is a locked fetch, a plain load is a move, and a form it cannot
# make atomic is refused, never compiled as a plain access
set -u
[ $# -gt 0 ] || { echo "atomic-qualifier: a compiler is wanted" >&2; exit 2; }
# the script changes directory to its work dir, so a compiler given by a relative path is made absolute first
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "atomic-qualifier: $*"; exit 1; }

# asm SOURCE: the assembly of SOURCE, which must compile
asm() {
	printf '%s\n' "$1" > t.c
	"$cc" -S -o t.s t.c || fail "does not compile: $1"
	cat t.s
}

# refused SOURCE: SOURCE must not compile
refused() {
	printf '%s\n' "$1" > t.c
	if "$cc" -S -o t.s t.c > /dev/null 2>&1; then
		fail "compiled, must be refused: $1"
	fi
}

# has ASM WORD: the assembly has WORD
has() {
	printf '%s\n' "$1" | grep -q "$2" || fail "no $2 in the assembly of: $3"
}

store=$(asm '_Atomic int x; void f(void) { x = 1; }')
has "$store" xchg 'a plain store'
spec=$(asm '_Atomic(int) x; void f(void) { x = 1; }')
has "$spec" xchg 'a store to _Atomic(int)'
inc=$(asm '_Atomic int x; void f(void) { x++; }')
has "$inc" 'lock xadd' 'an increment'
sub=$(asm '_Atomic int x; void f(void) { x -= 2; }')
has "$sub" 'lock xadd' 'a compound subtraction'
ptr=$(asm '_Atomic(int *) p; void f(void) { p++; }')
has "$ptr" 'lock xadd' 'an increment of a pointer'
load=$(asm '_Atomic int x; int f(void) { return x; }')
if printf '%s\n' "$load" | grep -q lock; then
	fail "a plain load is locked"
fi

refused '_Atomic double d;'
refused 'struct T { int a; }; _Atomic struct T t;'
refused '_Atomic(const int) q;'
refused '_Atomic int x; void f(void) { x *= 2; }'
refused '_Atomic int x; void f(void) { x <<= 1; }'
refused 'struct B { _Atomic int a : 3; };'

echo "atomic-qualifier: ok"
