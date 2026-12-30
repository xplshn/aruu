#!/bin/sh
# run.sh XELF CC: a program that is given records keeps its program header table where it was, in the first page as
# freebsd asks, runs, and says the records it was given last. CC is the compiler of static programs that run here
xelf=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
[ -x "$xelf" ] && [ $# -gt 0 ] || { echo "run.sh: XELF and the compiler are wanted" >&2; exit 2; }
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
cd "$work" || exit 2

fail() {
	echo "xelf test: $*" >&2
	exit 1
}

# the bytes of an ELF file that say where its program header table is, by its class: the fifth byte is 1 for 32 bits
table_at() {
	case $(od -An -tu1 -j4 -N1 "$1" | tr -d ' ') in
	1) od -An -tx1 -j28 -N4 "$1" ;;
	*) od -An -tx1 -j32 -N8 "$1" ;;
	esac
}

echo 'int main(void) { return 0; }' > p.c
"$@" -static -o p p.c || fail "no static program was made"
at=$(table_at p)
echo 'name = first' > one
echo 'name = second' > two

"$xelf" add p one || fail "add says no"
"$xelf" check p > /dev/null || fail "check says no to what add made"
[ "$(table_at p)" = "$at" ] || fail "add moved the program header table"
./p || fail "a program with a record does not run"
"$xelf" dump p | grep -qx 'name = first' || fail "the record is not said"

"$xelf" add p two || fail "a second add says no"
"$xelf" check p > /dev/null || fail "check says no after a second add"
[ "$(table_at p)" = "$at" ] || fail "a second add moved the program header table"
./p || fail "a program given records twice does not run"
"$xelf" dump p | grep -qx 'name = second' || fail "the second record is not said"
! "$xelf" dump p | grep -q first || fail "the first record is still said"

# an icon is the picture file as it is, and says its own size
printf 'QX 1 128 128 4 8 0\n' > icon.qx
printf '<svg xmlns="http://www.w3.org/2000/svg"/>\n' > icon.svg
echo nothing > junk
"$xelf" add p two icon.qx icon.svg || fail "add says no to icons"
"$xelf" check p > /dev/null || fail "check says no to icons"
"$xelf" dump p | grep -qx 'qx, 128 px, 19 bytes' || fail "the qx icon is not said"
"$xelf" dump p | grep -q '^svg, ' || fail "the svg icon is not said"
! "$xelf" add p two junk 2> /dev/null || fail "add takes what is no picture"

"$xelf" rm p || fail "rm says no"
./p || fail "a program whose records were taken out does not run"
[ -z "$("$xelf" dump p)" ] || fail "records are said after rm"

# a record the compiler puts in its note section is said too, so a program built with
# the section attribute carries records without xelf add
cat > rec.c <<'REC'
#include <stdint.h>

struct record {
  uint32_t namesz, descsz, type;
  char     name[8];
  char     desc[16];
};

__attribute__((section(".note.xelf"), used, aligned(4)))
const struct record rec = {5, 13, 1, "xELF", "name = built\n"};

int main(void) { return 0; }
REC
"$@" -static -o r rec.c || fail "no program with a note section was made"
./r || fail "a program with a compiled-in record does not run"
"$xelf" check r > /dev/null || fail "check says no to a compiled-in record"
"$xelf" dump r | grep -qx 'name = built' || fail "the compiled-in record is not said"
