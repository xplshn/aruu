#!/bin/sh
# atomic-targets.sh CC: the atomic accesses of aarch64 and riscv64 are inline instructions, never
# calls to the runtime, and each takes the forms of its machine: the exclusive pairs and the acquire
# and release accesses of arm64, the lr and sc and the amos of rv64. the code of each target comes
# from cc1 and from the qbe beside cc, and is checked as text
set -u
[ $# -gt 0 ] || { echo "atomic-targets: a compiler is wanted" >&2; exit 2; }
# the script changes directory to its work dir, so a compiler given by a relative path is made absolute first
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
dir=$(dirname "$cc")
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "atomic-targets: $*"; exit 1; }

cat > t.c <<'EOF'
_Atomic char   c;
_Atomic short  h;
_Atomic int    i;
_Atomic long   l;
_Atomic(int *) p;
int f(void) {
	int e = 3;
	c = 1;
	i += 2;
	h -= 1;
	l |= 4;
	i++;
	return i + c + h + (int)l + (int)p + e;
}
int g(_Atomic int *x, int *expected, int desired) {
	return __atomic_compare_exchange_n(x, expected, desired, 0, 5, 5);
}
int k(_Atomic char *x) {
	return __atomic_exchange_n(x, 7, 5);
}
int ke(_Atomic int *x) {
	return __atomic_exchange_n(x, 7, 5);
}
int na(_Atomic char *x, _Atomic int *y) {
	return __atomic_fetch_nand(x, 3, 5) + __atomic_fetch_nand(y, 3, 5);
}
int cl(_Atomic long *x) {
	long e = 0;
	return __atomic_compare_exchange_n(x, &e, 1, 0, 5, 5);
}
EOF
"$dir/cpp" -o t.i t.c || fail "the preprocessor fails"

# target qbeTarget: compile t.i for the target and keep its assembly
target() {
	"$dir/cc1" -t "$1" -o t-"$1".ssa t.i || fail "cc1 -t $1 fails"
	"$dir/qbe" -t "$2" -o t-"$1".s t-"$1".ssa || fail "qbe -t $2 fails"
}

target aarch64 arm64
target riscv64 rv64

for t in aarch64 riscv64; do
	if grep -q "call.*__atomic" "t-$t.s"; then
		fail "$t calls the runtime for an atomic access"
	fi
done

has() {
	grep -q "$2" "t-$1.s" || fail "no $2 in the $1 code"
}

# arm64: the exclusive pairs, the acquire and release accesses for every width
has aarch64 'stlrb'
has aarch64 'ldaxrb'
has aarch64 'ldaxrh'
has aarch64 'ldaxr w'
has aarch64 'ldaxr x'
has aarch64 'stlxr w'
has aarch64 'ldar'
has aarch64 'clrex'
has aarch64 'mvn w'

# rv64: the lr and sc pair for words and doubles, the amos of the operations, and the fences of
# the plain accesses
has riscv64 'lr.w.aqrl'
has riscv64 'sc.w.aqrl'
has riscv64 'amoswap.w.aqrl'
has riscv64 'amoadd.w.aqrl'
has riscv64 'fence rw,rw'
has riscv64 'lr.d.aqrl'
has riscv64 'not t2'
has riscv64 'not s2'

echo "atomic-targets: ok"
