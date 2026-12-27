#!/bin/sh
# usage: sh run.sh AR
# checks what each operation leaves in an archive, and where the reference ar is the
# hosts ar, that both write the same bytes
ar=${1:?usage: sh run.sh AR}
case $ar in /*) ;; *) ar=$PWD/$ar ;; esac
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
cd "$tmp" || exit 1
status=0
ref=
case $(ar --version 2>/dev/null) in *"GNU ar"*) ref=ar ;; esac

fail() {
	echo "$1: $2"
	status=1
}

# name, expected words, command
is() {
	got=$(shift 2; "$@" 2>&1 | tr '\n' ' ')
	[ "${got% }" = "$2" ] || fail "$1" "got '${got% }', want '$2'"
}

mkdir -p d/sub e
echo 'int alpha(void){return 1;}' >d/sub/a.c
echo 'int beta(void){return 2;} int shared; static int hidden(void){return 3;} int (*use)(void)=hidden;' >d/b.c
echo 'extern int alpha(void); int main(void){return alpha();}' >m.c
cc -c d/sub/a.c -o d/sub/a.o && cc -c d/b.c -o d/b.o && cc -c m.c -o m.o || {
	echo "ar tests: skipped, no compiler"
	exit 0
}
cp d/sub/a.o d/a_member_with_a_long_name.o
echo 'not an object' >note.txt

same() {
	name=$1
	shift
	[ -n "$ref" ] || return 0
	rm -f ours.a ref.a
	"$ar" "$@" && mv out.a ours.a || { fail "$name" "ours failed"; return; }
	$ref "$@" && mv out.a ref.a || { fail "$name" "the reference failed"; return; }
	cmp -s ours.a ref.a || fail "$name" "differs from the reference ar"
}

same plain rcsD out.a d/sub/a.o d/b.o
same long rcsD out.a d/a_member_with_a_long_name.o d/b.o m.o note.txt
same data rcsD out.a note.txt
same thin rcsDT out.a d/sub/a.o d/b.o
same empty rcsD out.a

is create "" "$ar" rc x.a d/b.o d/sub/a.o
is list "b.o a.o" "$ar" t x.a
is replace "b.o a.o" sh -c '"$0" r x.a d/b.o && "$0" t x.a' "$ar"
is append "b.o a.o b.o" sh -c '"$0" q x.a d/b.o && "$0" t x.a' "$ar"
is delete "a.o b.o" sh -c '"$0" d x.a b.o && "$0" t x.a' "$ar"
is move "b.o a.o" sh -c '"$0" mb a.o x.a b.o && "$0" t x.a' "$ar"
is after "b.o m.o a.o" sh -c '"$0" ra b.o x.a m.o && "$0" t x.a' "$ar"
"$ar" p x.a a.o | cmp -s - d/sub/a.o || fail print "not the file"
(cd e && "$ar" x ../x.a && cmp -s a.o ../d/sub/a.o && cmp -s b.o ../d/b.o) || fail extract "not the files"
is missing "$ar: no member z.o" "$ar" t x.a z.o

# the way the linux kernel makes and reorders its archives
(
	"$ar" cDPrST d/sub/built-in.a d/sub/a.o &&
		"$ar" cDPrST d/built-in.a d/sub/built-in.a d/b.o &&
		"$ar" cDPrST top.a d/built-in.a m.o
) || fail nested "cannot be made"
is nested "d/sub/a.o d/b.o m.o" "$ar" t top.a
"$ar" mPiT d/sub/a.o top.a m.o || fail reorder "cannot move"
is reorder "m.o d/sub/a.o d/b.o" "$ar" t top.a
is subdir "d/sub/a.o d/b.o" "$ar" t d/built-in.a
(cd e && "$ar" rcsT up.a ../d/b.o ../m.o) || fail above "cannot be made"
is above "e/../d/b.o e/../m.o" "$ar" t e/up.a
cc -o prog e/up.a d/sub/built-in.a 2>/dev/null || cc -o prog m.o d/sub/built-in.a ||
	fail link "the host cannot link with them"

"$ar" rcs lib.a d/b.o d/sub/a.o && cc -o linked m.o lib.a || fail index "the host linker cannot use it"
if command -v nm >/dev/null; then
	for s in alpha beta shared use; do
		nm --print-armap lib.a 2>/dev/null | grep -q "^$s in " || fail index "no $s in the index"
	done
	nm --print-armap lib.a 2>/dev/null | grep -q "^hidden in " && fail index "a local symbol is in the index"
fi

# two files of one base name in one command both go in, as in the object trees of qbe's architectures
is samename "a.o a.o" sh -c 'mkdir -p s1 s2 && cp d/sub/a.o s1/a.o && cp d/b.o s2/a.o && "$0" rcs same.a s1/a.o s2/a.o && "$0" t same.a' "$ar"
"$ar" rcu newer.a d/b.o && "$ar" rcu newer.a d/b.o || fail u "is refused"
is u "b.o" "$ar" t newer.a

[ $status = 0 ] && echo "ar: ok"
exit $status
