#!/bin/sh
# run.sh NM OBJCOPY READELF AS [-w]: what the tools make of tools.s is compared
# with tools.want, which the ones of llvm wrote (-w, with them as the tools)
set -u
[ $# -ge 4 ] || { echo "run.sh: nm, objcopy, readelf and as are wanted" >&2; exit 2; }
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d) || exit 2
trap 'rm -rf "${work:?}"' EXIT
nm=$1 objcopy=$2 readelf=$3 write=${5:-}
o=$work/tools.o
"$4" -o "$o" "$dir/tools.s" || exit 1

# one object made by the options given, and what nm says of it
objcopied() {
	echo "== objcopy $*"
	if ! "$objcopy" "$@" "$o" "$work/out.o"; then
		echo failed
		return
	fi
	"$nm" -a -p "$work/out.o"
	# where the tables of an object lie is up to who writes it
	"$readelf" -r -W "$work/out.o" | sed 's/ at offset 0x[0-9a-f]*//'
}

{
	for o_ in "" -S -n -g -u -U -p; do
		echo "== nm $o_"
		# an option of no letters is no word at all
		"$nm" $o_ "$o"
	done
	objcopied --prefix-symbols=p_
	objcopied --redefine-sym f=renamed
	objcopied --keep-global-symbol=f
	objcopied -w --strip-unneeded-symbol='local_*'
	objcopied -N wd
	objcopied -g
	objcopied -R .note.extra
	# the spaces between the bytes differ from one od to another
	for s in .data .rodata .note.extra; do
		echo "== objcopy -j $s -O binary"
		"$objcopy" -j "$s" -O binary "$o" "$work/bytes" && od -An -v -tx1 "$work/bytes" | tr -s ' '
	done
	echo "== objcopy --dump-section"
	"$objcopy" --dump-section .rodata="$work/bytes" "$o" "$work/out.o" &&
		od -An -v -tx1 "$work/bytes" | tr -s ' '
	echo "== objcopy --dump-section of a section that is not there"
	"$objcopy" --dump-section .nothing="$work/bytes" "$o" "$work/out.o" >/dev/null 2>&1 || echo failed
} >"$work/got" 2>&1

if [ "$write" = -w ]; then
	cp "$work/got" "$dir/tools.want"
elif cmp -s "$work/got" "$dir/tools.want"; then
	echo "nm, objcopy, readelf: ok"
else
	diff "$dir/tools.want" "$work/got" | head -20
	echo "nm, objcopy, readelf: differ"
	exit 1
fi
