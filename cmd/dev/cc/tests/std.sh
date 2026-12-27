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
echo "std: ok"
