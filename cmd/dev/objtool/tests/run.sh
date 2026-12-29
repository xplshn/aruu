#!/bin/sh
# run.sh OBJTOOL OBJCOPY READELF AS [-w]: what objtool makes of the sites of
# each architecture is compared with what is wanted of it. AS assembles x86-64.
# AS_AARCH64 and AS_RISCV64 are the assemblers of the others, llvm-mc unless
# said, and an architecture without one is skipped. -w writes what is got as
# what is wanted
set -u
[ $# -ge 4 ] || { echo "run.sh: objtool, objcopy, readelf and as are wanted" >&2; exit 2; }
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
objtool=$1 objcopy=$2 readelf=$3 as_x64=$4 write=${5:-}
as_aarch64=${AS_AARCH64-$(command -v llvm-mc >/dev/null && echo "llvm-mc -triple=aarch64 -filetype=obj")}
as_riscv64=${AS_RISCV64-$(command -v llvm-mc >/dev/null && echo "llvm-mc -triple=riscv64 -filetype=obj")}
status=0

# NAME ASSEMBLER OPTIONS...
try() {
	name=$1 as=$2
	shift 2
	if [ -z "$as" ]; then
		echo "objtool $name: skipped, no assembler"
		return
	fi
	o=$work/$name.o
	# the assembler is a command with its options
	$as -o "$o" "$dir/sites_$name.s" || { status=1; return; }
	"$objtool" "$@" "$o" 2>"$work/err" || { cat "$work/err" >&2; status=1; return; }
	for s in .text .noinstr.text __jump_table .static_call_sites .retpoline_sites .return_sites; do
		"$objcopy" -j "$s" -O binary "$o" "$work/bytes" || { status=1; return; }
		echo "$s $(od -An -v -tx1 "$work/bytes" | tr -d ' \n')"
	done >"$work/got"
	# the order of relocations is nothing to the linker, and only the offset, the
	# type, the symbol and the addend are what every readelf agrees on
	"$readelf" -r -W "$o" | awk '/^Relocation/ { s = $3; next } /^[0-9a-f]/ { print s, $1, $3 (NF > 6 && $5 != "<null>" ? " " $5 : ""), $(NF - 1) $NF }' |
		grep -v _NONE | LC_ALL=C sort >>"$work/got"
	if [ "$write" = -w ]; then
		cp "$work/got" "$dir/sites_$name.want"
	elif cmp -s "$work/got" "$dir/sites_$name.want"; then
		echo "objtool $name: ok"
	else
		diff "$dir/sites_$name.want" "$work/got" | head -20
		echo "objtool $name: differs"
		status=1
	fi
}

try x64 "$as_x64" --hacks=jump_label,noinstr --static-call --retpoline --rethunk --no-unreachable

# asked for a trial, the object stays as it was
if $as_x64 -o "$work/dry.o" "$dir/sites_x64.s" && cp "$work/dry.o" "$work/was.o" &&
	"$objtool" --hacks=jump_label,noinstr --retpoline --dry-run "$work/dry.o" &&
	cmp -s "$work/dry.o" "$work/was.o"; then
	echo "objtool dry-run: ok"
else
	echo "objtool dry-run: the object is not as it was"
	status=1
fi
for arch in aarch64 riscv64; do
	eval "as=\$as_$arch"
	try "$arch" "$as" --hacks=jump_label,noinstr --static-call
done
exit $status
