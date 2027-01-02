#!/bin/sh
# std.sh CC [flags]: what is outside the standard asked for is accepted, told only to who asks with -pedantic, and
# refused with -pedantic-errors
set -u
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
set -- "$cc" "$@"
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "std: $*"; exit 1; }

# a returned void call is in no standard, #embed and the array pointer came with c23. a const object in a static
# initializer is a constant expression the standard lets an implementation take, so it is never told
cat > p.c <<'EOT'
static const int one = 1;
static int       two = one;
static void      f(void) {}
static void      g(void) { return f(); }
static int       a[2];
static const int (*h(int (*p)[2]))[2] { return p; }
static const char e[] = {
#embed "p.c" limit(1)
};
int main(void) { g(); return two - 1 + (e[0] != 's') + !h(&a); }
EOT
# told STD COUNT: compiling with -pedantic tells COUNT things
told() {
	"$@" > /dev/null 2>&1
	std=$1 count=$2
	shift 2
	"$@" "-std=$std" -pedantic -c p.c -o p.o 2> log || fail "$std -pedantic: $(cat log)"
	[ "$(grep -c warning: log)" = "$count" ] || fail "$std -pedantic told: $(cat log)"
}
"$@" -std=c17 -c p.c -o p.o 2> log || fail "c17: $(cat log)"
[ ! -s log ] || fail "c17 says something unasked: $(cat log)"
told c17 3 "$@"
told gnu17 3 "$@"
told c23 1 "$@"
"$@" -std=c17 -pedantic-errors -c p.c -o p.o 2> log && fail "-pedantic-errors took an extension"
"$@" -ansi -dM -E p.c > macros 2> log || fail "-ansi: $(cat log)"
grep -q __STDC_VERSION__ macros && fail "-ansi is c90, which has no __STDC_VERSION__"
# what c23 adds to declarations
cat > q.c <<'EOT'
#include <stddef.h>
constexpr int k = 4;
int a[k * 2];
static constexpr unsigned long big = 1ull << 40;
constexpr char s[] = "hi";
constexpr struct { int x, y; } pt = {1, 2};
static auto sx = 7u;
auto fx = 2.5f;
enum e : unsigned char { A, B };
static int sw(int v) { switch (v) { case k: return 1; default: return 0; } }
int main(void) {
	constexpr int n = 3;
	int v[n];
	auto z = k + 1L;
	constexpr auto m = 10;
	nullptr_t none = nullptr;
	static_assert(sizeof a == 32 && sizeof v == 12 && m == 10 && big >> 40 == 1 && sizeof(enum e) == 1);
	static_assert(_Generic(z, long: 1, default: 0) && _Generic(sx, unsigned: 1, default: 0));
	static_assert(_Generic(fx, float: 1, default: 0));
	v[0] = 1;
	int *ptr = none, x = 1, *q = x ? none : &x;
	if (none != 0 || !(none == nullptr) || ptr || q || !(none == ptr))
		return 1;
	return !(v[0] == 1 && sw(4) && !none && s[1] == 'i' && pt.y == 2 && sx == 7 && B == 1);
}
EOT
"$@" -std=c23 -o q q.c 2> log && ./q || fail "c23 declarations: $(cat log)"
for bad in 'constexpr int x;' 'int f(void); constexpr int x = f();' 'constexpr int x = 1; void g(void) { x = 2; }' \
	'static auto int x = 1;'; do
	printf '%s\n' "$bad" > q.c
	"$@" -std=c23 -c q.c -o q.o 2> log && fail "passed: $bad"
done
echo "std: ok"
