#!/bin/sh
# qbe.sh SRC OUT CC [FLAGS...]: builds the qbe code generator of the source tree SRC into OUT.
# cc runs qbe for every C file, and its tests need it beside cc, so the build puts it there. qbe is built
# with the build's compiler and flags and not with cc, which needs qbe to compile C at all.
# the steps are the makefile of qbe: its operations are generated into qbeops.h, its target is picked from the
# compiler's machine, and every source is compiled and linked. the work is done on a copy, so SRC is never
# written, and without the headers a make in SRC may have left, which its sources would include first.
set -eu

src=$1
out=$2
cc=$3
shift 3

work=$(mktemp -d) || { echo "qbe.sh: cannot make a work directory" >&2; exit 1; }
trap 'rm -rf "${work:?}"' EXIT

# the target of qbe's makefile, for the machines it has one for; the rest fail here rather than build the
# wrong target
# with the flags, which may name another machine than the compiler's own
machine=$("$cc" "$@" -dumpmachine) || { echo "qbe.sh: $cc -dumpmachine failed" >&2; exit 1; }
case $machine in
*aarch64*|*arm64*) target=arm64 ;;
*riscv64*) target=rv64 ;;
i?86*) target=i386_sysv ;;
*mingw*|*windows*|*cygwin*|*apple*|*darwin*) echo "qbe.sh: no qbe target for $machine" >&2; exit 1 ;;
*) target=amd64_sysv ;;
esac
cp -R "$src"/. "$work/src" || { echo "qbe.sh: cannot copy $src" >&2; exit 1; }
rm -f "$work/src/config.h" "$work/src/qbeops.h"
src=$work/src
printf '#define Deftgt T_%s\n' "$target" > "$work/config.h"

${AWK:-awk} -f "$src/tools/genops.awk" "$src/ops.h" > "$work/qbeops.h" ||
	{ echo "qbe.sh: generating qbeops.h from $src/ops.h failed" >&2; exit 1; }

objs=
for f in "$src"/*.c "$src"/x86/*.c "$src"/i386/*.c "$src"/amd64/*.c "$src"/arm64/*.c "$src"/rv64/*.c; do
	[ -f "$f" ] || continue
	rel=${f#"$src"/}
	o="$work/$(printf '%s' "$rel" | tr / _).o"
	"$cc" -O2 "$@" -I"$work" -I"$src" -c -o "$o" "$f" ||
		{ echo "qbe.sh: compiling $rel failed" >&2; exit 1; }
	objs="$objs $o"
done

# shellcheck disable=SC2086
"$cc" "$@" -o "$work/qbe" $objs || { echo "qbe.sh: linking qbe failed" >&2; exit 1; }
mv "$work/qbe" "$out" || { echo "qbe.sh: cannot put qbe at $out" >&2; exit 1; }
