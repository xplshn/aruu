#!/bin/sh
# sections.sh CC [flags]: a section for each definition, which --gc-sections leaves out unless it is retained, and
# data placed by what it holds
set -u
cc=$1
shift
case $cc in
/*) ;;
*) cc=$(pwd)/$cc ;;
esac
set -- "$cc" "$@"
# the nm of this tree, beside the compiler it was built with
nm=${NM:-$(cd "$(dirname "$0")/../../nm" && pwd)/nm}
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2
fail() { echo "sections: $*"; exit 1; }

cat > s.c <<'EOT'
int        live(void) { return 0; }
int        dead(void) { return 2; }
int        deaddata = 5;
const int  fixed    = 7;
int        zeroed[4096] = {0};
__attribute__((retain)) static int  kept = 3;
__attribute__((retain)) static void keptfunc(void) {}
int main(void) { return live() + zeroed[fixed]; }
EOT
"$@" -c s.c -o s.o || fail "compile"
[ "$(wc -c < s.o)" -lt 8192 ] || fail "zeros take room in the object: $(wc -c < s.o) bytes"
"$nm" s.o | grep -q ' [Rr] fixed$' || fail "a const object is writable: $("$nm" s.o)"
"$@" -static -o plain s.c && ./plain || fail "link"
"$nm" plain | grep -qw dead || fail "nothing to leave out"
"$@" -static -ffunction-sections -fdata-sections -Wl,--gc-sections -o small s.c && ./small || fail "link with sections"
"$nm" small > names || fail "nm"
for n in live main kept keptfunc zeroed; do
	grep -qw "$n" names || fail "$n is gone: $(cat names)"
done
for n in dead deaddata; do
	grep -qw "$n" names && fail "$n is kept"
done
echo "sections: ok"
