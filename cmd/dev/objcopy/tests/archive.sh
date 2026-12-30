#!/bin/sh
# usage: sh archive.sh OBJCOPY AR AS LD
# what objcopy does to an archive is what it does to each object of it, so the archive it writes is
# the one ar makes of the objects changed one by one, index and all
[ $# = 4 ] || { echo "usage: sh archive.sh objcopy ar as ld" >&2; exit 2; }
for p; do
	case $p in /*) set -- "$@" "$p" ;; *) set -- "$@" "$PWD/$p" ;; esac
	shift
done
objcopy=$1 ar=$2 as=$3 ld=$4
tmp=$(mktemp -d) || exit 2
trap 'rm -rf "${tmp:?}"' EXIT
cd "$tmp" || exit 2
status=0

fail() {
	echo "objcopy archive: $1" >&2
	status=1
}

# an object with debug information, which names what it describes
object() {
	printf '%s\n' "	.file \"$1.c\"" '	.data' "	.globl $1" "$1:" '	.quad 1' \
		'	.section .debug_info,"",@progbits' "	.quad $1" >"$1.s"
	"$as" -o "$2" "$1.s"
}

mkdir one each && object alpha alpha.o && object beta a_member_with_a_long_name.o &&
	echo 'not an object' >note.txt || exit 2
printf '%s\n' '	.data' '	.globl _start' '_start:' '	.quad alpha' '	.quad beta' >main.s
"$as" -o main.o main.s || exit 2
members='alpha.o note.txt a_member_with_a_long_name.o'
"$ar" rcs lib.a $members || exit 2

# what stripping each object alone and archiving them gives
for o in alpha.o a_member_with_a_long_name.o; do
	"$objcopy" --strip-debug $o each/$o || fail "cannot strip $o"
done
cp note.txt each/
(cd each && "$ar" rcs ../want.a $members) || exit 2

cp lib.a one/lib.a
"$objcopy" --strip-debug lib.a out.a || fail "cannot strip into another file"
cmp -s lib.a one/lib.a || fail "the input changed when an output was named"
cmp -s out.a want.a || fail "the archive written is not the one of the stripped objects"
"$objcopy" --strip-debug lib.a || fail "cannot strip in place"
cmp -s lib.a want.a || fail "the archive stripped in place is not the one of the stripped objects"
# a section that is there has its name in the object. grep reads lines of text
debugged() { tr '\000' '\n' <"$1" | grep -q debug_info; }
debugged alpha.o || fail "the objects were made without debug information"
debugged each/alpha.o && fail "debug sections are left"
"$ar" p lib.a note.txt | cmp -s - note.txt || fail "what is no object changed"
"$ld" -o linked main.o lib.a || fail "the index does not lead the linker to the members"

# a symbol renamed is renamed in the index
"$objcopy" --redefine-sym alpha=omega lib.a renamed.a || fail "cannot rename"
printf '%s\n' '	.data' '	.globl _start' '_start:' '	.quad omega' >other.s
"$as" -o other.o other.s && "$ld" -o renamed other.o renamed.a || fail "the index has the old name"

# what reads one object, or makes one file of it, says why it will not
cp lib.a kept.a
refused() {
	what=$1
	shift
	if "$objcopy" "$@" >/dev/null 2>err; then
		fail "$what is taken"
	elif ! grep -q 'archive' err; then
		fail "$what: $(cat err)"
	fi
}
refused '-O binary' -O binary lib.a bytes
refused '--dump-section' --dump-section .data=bytes lib.a
"$ar" rcsT thin.a alpha.o || exit 2
refused 'a thin archive' --strip-debug thin.a
cmp -s lib.a kept.a || fail "a refusal changed the archive"

[ $status = 0 ] && echo "objcopy archive: ok"
exit $status
